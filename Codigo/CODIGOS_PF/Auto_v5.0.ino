#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_gap_ble_api.h>

/* ══════════════════════════════════════════════════════════
   ROBRAIN KIDS — CONTROLADOR DEL AUTO
   ESP32 · 38 pines  ·  L298N  ·  HC-SR04
   v5.0

   Hub central:
     1. Recibe EMG de ambos brazos por ESP-NOW
     2. Controla motores según contracción
     3. Reenvía paquete unificado a la web app por BLE

   BLE (NUS — Nordic UART Service):
     TX  6e400003  →  notifica paquete unificado a la web
     RX  6e400002  ←  recibe comandos de la web

   Paquete unificado (string):
     "U:emgL,actL,emgR,actR,dist,obst"
     Ej: "U:850,1,720,0,45,0"

   Respuestas a queries:
     "T:trimL,trimR,speed"
     "D:distancia"

   Cambios v5.0 — arquitectura con ESP32 central:
     - Los brazos ya no le mandan al auto: le mandan al ESP32 central,
       y el central reenvía al auto (en el MISMO formato de 8 bytes de
       siempre) solo cuando la web está en modo AUTO. La lógica de
       manejo, deadman, obstáculo, retroceso y emergencia no cambia.
     - Los comandos de la web (trim, velocidad, ESTOP, etc.) llegan
       por ESP-NOW desde el central (con número de secuencia para
       descartar repetidos) y se procesan igual que por BLE.
     - Lo que el auto le mandaba a la web ("U:", "T:", "D:") ahora
       también va al central, que lo reenvía a la web.
     - El BLE propio del auto se mantiene como respaldo (conexión
       directa para pruebas), pero la web v5.0 no lo usa.

   Cambios v4.4:
     - Pide el MISMO intervalo BLE fijo que los brazos (30 ms), así
       el celular reparte turnos sin superposición entre las tres
       conexiones.
     - Paquete "U:" cada 45 ms con brazos en AUTO (antes 25 ms: más
       rápido que el intervalo, se formaba cola en el auto).

   Cambios v4.3 (latencia y diagnóstico):
     - El paquete unificado "U:" se notifica a 40 Hz SOLO cuando hay
       brazos transmitiendo por ESP-NOW (modo AUTO). En modo JUEGOS
       baja a 2 Hz: antes ocupaba el Bluetooth del celular a 40 Hz
       con datos que la web descarta, y le quitaba capacidad a los
       brazos (más retraso en los juegos).
     - Cuenta los paquetes ESP-NOW perdidos de cada brazo usando el
       campo seq (se ve en el monitor serie: "perdidos/s").

   Cambios v4.2:
     - Al detectar un obstáculo frena, espera 150 ms y retrocede
       hasta quedar a DIST_FREE_CM (28 cm) o como máximo 600 ms.
       Después el chico puede doblar para esquivarlo. Durante el
       retroceso se ignoran los brazos; la emergencia (ESTOP)
       lo cancela. Sin sensor trasero: retrocede "a ciegas" unos cm.

   Cambios v4.1:
     - Comandos como enum (sin String compartido entre tareas)
     - Callbacks BLE solo guardan pedidos; motores, notify y
       estado de obstáculo se manejan únicamente en loop()
     - Deadman sin error de resta (paquete que llega entre
       millis() y la comparación ya no "suelta" el brazo)
     - "ESTOP" de la web = parada de emergencia real: frena aunque
       los brazos estén activos, y se libera recién cuando el
       chico relaja ambos brazos ("STOP" sigue siendo un stop
       manual normal)
     - El loop ya no pisa activeL/activeR (solo los escribe el
       callback ESP-NOW); el relay manda 0 si un brazo no responde
     - Contador de paquetes ESP-NOW por segundo (Serial)
══════════════════════════════════════════════════════════ */

// ── BLE ────────────────────────────────────────────────
#define DEVICE_NAME   "Robrain-Car"
#define SERVICE_UUID  "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define CHAR_TX_UUID  "6e400003-b5a3-f393-e0a9-e50e24dcca9e"   // auto → web
#define CHAR_RX_UUID  "6e400002-b5a3-f393-e0a9-e50e24dcca9e"   // web → auto

// ── Motores (L298N) ────────────────────────────────────
#define PIN_IN1   12
#define PIN_IN2   13
#define PIN_IN3   14
#define PIN_IN4   27

#define PWM_FREQ     1000
#define PWM_RES      8        // 0-255
#define CH_IN1       0
#define CH_IN2       1
#define CH_IN3       2
#define CH_IN4       3

// ── HC-SR04 ────────────────────────────────────────────
#define PIN_TRIG          25
#define PIN_ECHO          26
#define DIST_STOP_CM      20   // frenar
#define DIST_FREE_CM      28   // liberar
#define DIST_MEASURE_MS   60
#define CLEAR_READINGS     5   // lecturas claras para liberar

// ── Retroceso automático ante obstáculo ────────────────
#define RETRO_PAUSA_MS   150   // frenado antes de invertir el giro
#define RETRO_MAX_MS     600   // tiempo máximo retrocediendo (~unos cm)
#define RETRO_HASTA_CM   DIST_FREE_CM

// ── ESP-NOW ────────────────────────────────────────────
#define WIFI_CHANNEL      1
#define ARM_TIMEOUT_MS  500    // deadman switch

// ── Parada de emergencia ───────────────────────────────
#define EMERG_MIN_MS   1000    // mínimo frenado antes de poder liberar

// ── Velocidad ──────────────────────────────────────────
#define DEFAULT_SPEED   200

// ═══════════════════════════════════════════════════════
// Tipos
// ═══════════════════════════════════════════════════════

// Debe coincidir con los senders
typedef struct __attribute__((packed)) {
  char     arm;
  uint8_t  active;
  uint16_t raw;
  uint32_t seq;
} emg_packet_t;

// ── Protocolo ESP-NOW con el central (idéntico en central y brazos) ──
#define RK_M0 'R'
#define RK_M1 'K'
enum : uint8_t { PKT_BEACON = 1, PKT_ARM_EMG = 2, PKT_ARM_CMD = 3, PKT_CAR_CMD = 4, PKT_CAR_TXT = 5 };

typedef struct __attribute__((packed)) {      // central → todos (broadcast)
  char m0, m1; uint8_t type; uint8_t mode; uint8_t ver;
} pkt_beacon_t;

typedef struct __attribute__((packed)) {      // central → auto
  char m0, m1; uint8_t type; uint16_t seq; char text[25];
} pkt_car_cmd_t;

typedef struct __attribute__((packed)) {      // auto → central
  char m0, m1; uint8_t type; char text[60];
} pkt_car_txt_t;

// Central (se aprende del beacon)
uint8_t          hubMac[6]      = {0};
uint8_t          hubMacNueva[6] = {0};
volatile bool    hubNuevo       = false;
bool             hubPeer        = false;
uint16_t         lastCmdSeq     = 0;
bool             haveCmdSeq     = false;

// Cola de comandos que llegan del central (callback ESP-NOW → loop)
#define HUB_CMD_Q 8
char             hubCmdQ[HUB_CMD_Q][26];
volatile uint8_t hubCmdHead = 0, hubCmdTail = 0;

void procesarComando(String cmd);   // definida más abajo (la usan BLE y ESP-NOW)

enum Cmd : uint8_t {
  CMD_NONE = 0,     // "sin comando aplicado" → fuerza reescribir PWM
  CMD_STOP,
  CMD_FORWARD,
  CMD_BACK,
  CMD_LEFT,
  CMD_RIGHT
};

const char* cmdNombre(uint8_t c) {
  switch (c) {
    case CMD_STOP:    return "STOP";
    case CMD_FORWARD: return "FORWARD";
    case CMD_BACK:    return "BACK";
    case CMD_LEFT:    return "LEFT";
    case CMD_RIGHT:   return "RIGHT";
    default:          return "-";
  }
}

// ═══════════════════════════════════════════════════════
// Estado
// ═══════════════════════════════════════════════════════

// — Velocidad y trim (escritos por BLE, leídos en loop) —
volatile int baseSpeed = DEFAULT_SPEED;
volatile int trimL = 0;
volatile int trimR = 0;

// Copia local: evita leer varias veces un volatile que el BLE puede cambiar
int speedL() { int v = baseSpeed + trimL; return constrain(v, 0, 255); }
int speedR() { int v = baseSpeed + trimR; return constrain(v, 0, 255); }

// — EMG de ambos brazos (escrito por ESP-NOW callback) —
volatile uint16_t      emgL      = 0;
volatile uint16_t      emgR      = 0;
volatile bool          activeL   = false;
volatile bool          activeR   = false;
volatile unsigned long lastPktL  = 0;
volatile unsigned long lastPktR  = 0;
volatile uint32_t      cntL      = 0;   // paquetes recibidos (debug)
volatile uint32_t      lostL     = 0;   // paquetes perdidos (por seq)
volatile uint32_t      lostR     = 0;
uint32_t               lastSeqL  = 0;   // solo los usa el callback ESP-NOW
uint32_t               lastSeqR  = 0;
bool                   haveSeqL  = false;
bool                   haveSeqR  = false;
volatile uint32_t      cntR      = 0;

// — BLE —
BLEServer*         pServer = nullptr;
BLECharacteristic* pCharTx = nullptr;
BLECharacteristic* pCharRx = nullptr;
volatile bool bleConnected = false;
bool blePrevConnected      = false;

// — Intervalo BLE fijo, igual al de los brazos —
#define CONN_INT          24     // 30 ms
#define CONN_TIMEOUT     600     // 6 s
#define CONN_REQ_DELAY_MS 1500
esp_bd_addr_t remoteBda;
unsigned long conectadoDesde = 0;
bool          intervaloPedido = true;

// — BLE manual (comandos directos de motor) —
volatile uint8_t       lastBleCmd  = CMD_STOP;
volatile unsigned long lastBleTime = 0;

// — Pedidos del callback BLE (se atienden en loop) —
volatile bool pedidoReaplicar  = false;
volatile bool pedidoTrimQuery  = false;
volatile bool pedidoDist       = false;
volatile bool pedidoTestObs    = false;
volatile bool pedidoClearObs   = false;
volatile bool pedidoEmergencia = false;

// — Parada de emergencia (solo loop) —
bool          emergencia      = false;
unsigned long emergenciaDesde = 0;

// — BLE relay —
unsigned long lastRelay = 0;
#define RELAY_MS       45      // ~22 Hz con brazos en modo AUTO (≥ intervalo BLE)
#define RELAY_IDLE_MS 500      // 2 Hz sin ESP-NOW (solo distancia/obstáculo)

// — Motores (solo loop) —
uint8_t currentCmd = CMD_NONE;

// — HC-SR04 (solo loop) —
unsigned long lastDistMeasure = 0;
float lastDistCm       = 999.0f;
float distAtBrake      = 999.0f;
bool  obstacleDetected = false;
bool  retrocediendo    = false;   // retroceso automático en curso
unsigned long retroDesde = 0;
int   clearCount       = 0;
int   timeouts         = 0;

// ═══════════════════════════════════════════════════════
// Utilidades de tiempo
//   (long)(now - t) es negativo si t es posterior a now
//   (paquete que llegó después de leer millis) → cuenta
//   como reciente en vez de desbordar a un número enorme.
// ═══════════════════════════════════════════════════════

bool reciente(unsigned long t, unsigned long now, unsigned long ventana) {
  return (long)(now - t) < (long)ventana;
}

// ═══════════════════════════════════════════════════════
// HC-SR04
// ═══════════════════════════════════════════════════════

float medirUnaVez() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);

  long dur = pulseIn(PIN_ECHO, HIGH, 8000);
  if (dur == 0) return 999.0f;
  return (dur * 0.0343f) / 2.0f;
}

float medirDistancia() {
  float d1 = medirUnaVez();
  if (d1 > 50.0f) return d1;        // lejos → una lectura basta
  delayMicroseconds(300);
  float d2 = medirUnaVez();
  return min(d1, d2);                // cerca → la menor
}

// ═══════════════════════════════════════════════════════
// Motores (llamar SOLO desde loop)
// ═══════════════════════════════════════════════════════

void pararMotores() {
  ledcWrite(CH_IN1, 0);
  ledcWrite(CH_IN2, 0);
  ledcWrite(CH_IN3, 0);
  ledcWrite(CH_IN4, 0);
}

void ejecutarMotores(uint8_t cmd) {
  // — Bloqueo por obstáculo —
  if (obstacleDetected) {
    if (cmd == CMD_FORWARD) {
      if (currentCmd != CMD_STOP) { currentCmd = CMD_STOP; pararMotores(); }
      return;
    }
    if ((cmd == CMD_LEFT || cmd == CMD_RIGHT) && lastDistCm < distAtBrake - 2.0f) {
      if (currentCmd != CMD_STOP) { currentCmd = CMD_STOP; pararMotores(); }
      return;
    }
  }

  // — Sin cambio → no reescribir PWM —
  if (cmd == currentCmd) return;
  currentCmd = cmd;

  int vL = speedL();
  int vR = speedR();

  switch (cmd) {
    case CMD_FORWARD:
      ledcWrite(CH_IN1, vL); ledcWrite(CH_IN2, 0);
      ledcWrite(CH_IN3, vR); ledcWrite(CH_IN4, 0);
      break;
    case CMD_BACK:
      ledcWrite(CH_IN1, 0); ledcWrite(CH_IN2, vL);
      ledcWrite(CH_IN3, 0); ledcWrite(CH_IN4, vR);
      break;
    case CMD_LEFT:
      ledcWrite(CH_IN1, 0);  ledcWrite(CH_IN2, 0);
      ledcWrite(CH_IN3, vR); ledcWrite(CH_IN4, 0);
      break;
    case CMD_RIGHT:
      ledcWrite(CH_IN1, vL); ledcWrite(CH_IN2, 0);
      ledcWrite(CH_IN3, 0);  ledcWrite(CH_IN4, 0);
      break;
    default:
      currentCmd = CMD_STOP;
      pararMotores();
      break;
  }
}

// ═══════════════════════════════════════════════════════
// Distancia: actualizar estado de obstáculo (solo loop)
// ═══════════════════════════════════════════════════════

void actualizarDistancia() {
  float dist = medirDistancia();

  if (dist < 900.0f) {
    lastDistCm = dist;
    timeouts   = 0;
  } else {
    timeouts++;
    if (timeouts >= 3) lastDistCm = 150.0f;   // 3 timeouts → vía libre
  }

  bool era = obstacleDetected;

  if (!obstacleDetected && lastDistCm < DIST_STOP_CM) {
    obstacleDetected = true;
    distAtBrake      = lastDistCm;
    clearCount       = 0;
  }
  else if (obstacleDetected) {
    if (lastDistCm >= DIST_FREE_CM) {
      clearCount++;
      if (clearCount >= CLEAR_READINGS) { obstacleDetected = false; clearCount = 0; }
    } else {
      clearCount = 0;
    }
  }

  // Frenado inmediato al detectar
  if (obstacleDetected && !era) {
    currentCmd = CMD_STOP;
    pararMotores();
    retrocediendo = true;              // v4.2: iniciar retroceso automático
    retroDesde    = millis();
    Serial.printf("[HC-SR04] Obstaculo a %.0f cm — FRENADO, retrocediendo\n", lastDistCm);
  }
  // Liberar
  if (!obstacleDetected && era) {
    currentCmd = CMD_NONE;
    Serial.printf("[HC-SR04] Via libre (%.0f cm)\n", lastDistCm);
  }
}

// ═══════════════════════════════════════════════════════
// ESP-NOW callback (tarea WiFi — solo copia datos)
// ═══════════════════════════════════════════════════════

void onEspNowRecv(const uint8_t* mac, const uint8_t* data, int len) {
  // — Mensajes del central (beacon y comandos) —
  if (len >= 3 && data[0] == RK_M0 && data[1] == RK_M1) {
    uint8_t type = data[2];
    if (type == PKT_BEACON && len == sizeof(pkt_beacon_t)) {
      if (!hubPeer || memcmp(mac, hubMac, 6) != 0) {
        memcpy(hubMacNueva, mac, 6);
        hubNuevo = true;                          // se registra en loop
      }
    } else if (type == PKT_CAR_CMD && len == sizeof(pkt_car_cmd_t)) {
      pkt_car_cmd_t c;
      memcpy(&c, data, sizeof(c));
      if (haveCmdSeq && c.seq == lastCmdSeq) return;   // repetido (broadcast doble)
      lastCmdSeq = c.seq; haveCmdSeq = true;
      uint8_t next = (hubCmdHead + 1) % HUB_CMD_Q;
      if (next == hubCmdTail) return;                  // cola llena
      memcpy(hubCmdQ[hubCmdHead], c.text, 25);
      hubCmdQ[hubCmdHead][25] = 0;
      hubCmdHead = next;
    }
    return;
  }

  // — Datos de los brazos reenviados por el central (formato de siempre) —
  if (len != sizeof(emg_packet_t)) return;

  emg_packet_t pkt;
  memcpy(&pkt, data, sizeof(pkt));

  if (pkt.arm == 'L') {
    emgL     = pkt.raw;
    activeL  = (pkt.active == 1);
    lastPktL = millis();
    cntL++;
    if (haveSeqL) {
      uint32_t d = pkt.seq - lastSeqL;          // con desborde: reinicio del brazo → enorme → se ignora
      if (d > 1 && d < 1000) lostL += d - 1;
    }
    lastSeqL = pkt.seq; haveSeqL = true;
  }
  else if (pkt.arm == 'R') {
    emgR     = pkt.raw;
    activeR  = (pkt.active == 1);
    lastPktR = millis();
    cntR++;
    if (haveSeqR) {
      uint32_t d = pkt.seq - lastSeqR;
      if (d > 1 && d < 1000) lostR += d - 1;
    }
    lastSeqR = pkt.seq; haveSeqR = true;
  }
}

// ═══════════════════════════════════════════════════════
// BLE: notificar (solo loop)
// ═══════════════════════════════════════════════════════

void notificar(const char* txt) {
  // A la web por el central (v5.0)
  if (hubPeer) {
    pkt_car_txt_t t = {};
    t.m0 = RK_M0; t.m1 = RK_M1; t.type = PKT_CAR_TXT;
    strncpy(t.text, txt, sizeof(t.text) - 1);
    esp_now_send(hubMac, (uint8_t*)&t, sizeof(t));
  }
  // Conexión BLE directa (respaldo)
  if (bleConnected && pCharTx) {
    pCharTx->setValue((uint8_t*)txt, strlen(txt));
    pCharTx->notify();
  }
}

// Recibe los valores ya filtrados por el deadman (0 si el brazo no responde)
// Con brazos en ESP-NOW: 40 Hz. Sin ESP-NOW: 2 Hz (no ocupar el BLE del celular)
void reenviarBle(unsigned vL, bool aL, unsigned vR, bool aR, bool espNowActivo) {
  if (!bleConnected && !hubPeer) return;

  unsigned long now = millis();
  unsigned long periodo = espNowActivo ? RELAY_MS : RELAY_IDLE_MS;
  if (now - lastRelay < periodo) return;
  lastRelay = now;

  // "U:emgL,activeL,emgR,activeR,dist,obstacle"
  int dist = (int)lastDistCm;
  char buf[48];
  snprintf(buf, sizeof(buf), "U:%u,%u,%u,%u,%d,%u",
           vL, aL ? 1u : 0u,
           vR, aR ? 1u : 0u,
           constrain(dist, 0, 999),
           obstacleDetected ? 1u : 0u);
  notificar(buf);
}

// ═══════════════════════════════════════════════════════
// BLE Callbacks (solo guardan pedidos)
// ═══════════════════════════════════════════════════════

uint8_t parseCmd(const String& s) {
  if (s == "FORWARD") return CMD_FORWARD;
  if (s == "BACK")    return CMD_BACK;
  if (s == "LEFT")    return CMD_LEFT;
  if (s == "RIGHT")   return CMD_RIGHT;
  if (s == "STOP")    return CMD_STOP;
  return CMD_NONE;
}

class ServerCB : public BLEServerCallbacks {
  void onConnect(BLEServer* s, esp_ble_gatts_cb_param_t* p) override {
    memcpy(remoteBda, p->connect.remote_bda, sizeof(esp_bd_addr_t));
    bleConnected = true;
    Serial.println("[BLE] Web conectada");
  }
  void onDisconnect(BLEServer* s) override {
    bleConnected = false;
    lastBleCmd   = CMD_STOP;     // modo manual: frenar
    lastBleTime  = millis();
    Serial.println("[BLE] Web desconectada");
  }
};

// Comandos de la web: llegan por BLE directo (callback) o por el central
// (cola procesada en loop). Solo modifican variables y pedidos.
void procesarComando(String cmd) {
    cmd.trim();
    if (cmd.length() == 0) return;

    // — Trim —
    if (cmd.startsWith("TRIML:")) {
      trimL = constrain(trimL + cmd.substring(6).toInt(), -50, 50);
      pedidoReaplicar = true;
      return;
    }
    if (cmd.startsWith("TRIMR:")) {
      trimR = constrain(trimR + cmd.substring(6).toInt(), -50, 50);
      pedidoReaplicar = true;
      return;
    }
    if (cmd == "TRIMRESET") {
      trimL = 0; trimR = 0;
      pedidoReaplicar = true;
      return;
    }

    // — Velocidad —
    if (cmd.startsWith("SPEED:")) {
      baseSpeed = constrain(cmd.substring(6).toInt(), 50, 255);
      pedidoReaplicar = true;
      return;
    }

    // — Consultas (respuesta por TX desde loop) —
    if (cmd == "TRIMQUERY") { pedidoTrimQuery = true; return; }
    if (cmd == "DIST")      { pedidoDist      = true; return; }

    // — Test de obstáculo —
    if (cmd == "TESTOBS")  { pedidoTestObs  = true; return; }
    if (cmd == "CLEAROBS") { pedidoClearObs = true; return; }

    // — Parada de emergencia (siempre, haya o no ESP-NOW) —
    if (cmd == "ESTOP") {
      pedidoEmergencia = true;
      lastBleCmd  = CMD_STOP;
      lastBleTime = millis();
      return;
    }

    uint8_t m = parseCmd(cmd);
    if (m == CMD_NONE) return;          // comando desconocido

    // — Comando directo de motor (solo si no hay ESP-NOW activo) —
    unsigned long now = millis();
    bool espNowActivo = reciente(lastPktL, now, ARM_TIMEOUT_MS) ||
                        reciente(lastPktR, now, ARM_TIMEOUT_MS);
    if (!espNowActivo) {
      lastBleCmd  = m;
      lastBleTime = now;
    }
}

class RxCB : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) override {
    procesarComando(String(c->getValue().c_str()));
  }
};

// ═══════════════════════════════════════════════════════
// Atender pedidos del BLE (solo loop)
// ═══════════════════════════════════════════════════════

void atenderPedidos(unsigned long now) {
  // v5.0: central nuevo → registrarlo como peer (envíos con confirmación)
  if (hubNuevo) {
    hubNuevo = false;
    if (hubPeer && esp_now_is_peer_exist(hubMac)) esp_now_del_peer(hubMac);
    memcpy(hubMac, hubMacNueva, 6);
    esp_now_peer_info_t p = {};
    memcpy(p.peer_addr, hubMac, 6);
    p.channel = WIFI_CHANNEL;
    p.encrypt = false;
    hubPeer = (esp_now_add_peer(&p) == ESP_OK);
    Serial.printf("[ESP-NOW] Central %02X:%02X:%02X:%02X:%02X:%02X %s\n",
                  hubMac[0], hubMac[1], hubMac[2], hubMac[3], hubMac[4], hubMac[5],
                  hubPeer ? "registrado" : "ERROR");
  }
  // v5.0: comandos que llegaron del central
  while (hubCmdTail != hubCmdHead) {
    String c = String(hubCmdQ[hubCmdTail]);
    hubCmdTail = (hubCmdTail + 1) % HUB_CMD_Q;
    procesarComando(c);
  }

  if (pedidoReaplicar) {
    pedidoReaplicar = false;
    currentCmd = CMD_NONE;                    // forzar reescritura PWM
    Serial.printf("[TRIM] L=%+d R=%+d base=%d (vel L=%d R=%d)\n",
                  (int)trimL, (int)trimR, (int)baseSpeed, speedL(), speedR());
  }
  if (pedidoTrimQuery) {
    pedidoTrimQuery = false;
    char buf[32];
    snprintf(buf, sizeof(buf), "T:%d,%d,%d", (int)trimL, (int)trimR, (int)baseSpeed);
    notificar(buf);
  }
  if (pedidoDist) {
    pedidoDist = false;
    char buf[16];
    snprintf(buf, sizeof(buf), "D:%.0f", lastDistCm);
    notificar(buf);
  }
  if (pedidoTestObs) {
    pedidoTestObs    = false;
    obstacleDetected = true;
    distAtBrake      = lastDistCm;
    clearCount       = 0;
    currentCmd       = CMD_STOP;
    pararMotores();
    Serial.println("[TEST] Obstaculo forzado");
  }
  if (pedidoClearObs) {
    pedidoClearObs   = false;
    obstacleDetected = false;
    retrocediendo    = false;
    clearCount       = 0;
    currentCmd       = CMD_NONE;
    Serial.println("[TEST] Obstaculo liberado");
  }
  if (pedidoEmergencia) {
    pedidoEmergencia = false;
    emergencia       = true;
    retrocediendo    = false;              // la emergencia cancela el retroceso
    emergenciaDesde  = now;
    currentCmd       = CMD_STOP;
    pararMotores();
    Serial.println("[EMERG] Parada de emergencia");
  }
}

// ═══════════════════════════════════════════════════════
// Setup
// ═══════════════════════════════════════════════════════

void setup() {
  Serial.begin(115200);

  // HC-SR04
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);

  // PWM motores
  ledcSetup(CH_IN1, PWM_FREQ, PWM_RES);
  ledcSetup(CH_IN2, PWM_FREQ, PWM_RES);
  ledcSetup(CH_IN3, PWM_FREQ, PWM_RES);
  ledcSetup(CH_IN4, PWM_FREQ, PWM_RES);
  ledcAttachPin(PIN_IN1, CH_IN1);
  ledcAttachPin(PIN_IN2, CH_IN2);
  ledcAttachPin(PIN_IN3, CH_IN3);
  ledcAttachPin(PIN_IN4, CH_IN4);
  pararMotores();
  currentCmd = CMD_STOP;

  // ESP-NOW (receptor)
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);

  if (esp_now_init() == ESP_OK) {
    esp_now_register_recv_cb(onEspNowRecv);
    Serial.println("[ESP-NOW] Receptor listo");
  } else {
    Serial.println("[ESP-NOW] Error al iniciar");
  }

  // BLE
  BLEDevice::init(DEVICE_NAME);
  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new ServerCB());

  BLEService* svc = pServer->createService(SERVICE_UUID);

  // TX: auto → web (notificaciones)
  pCharTx = svc->createCharacteristic(
    CHAR_TX_UUID,
    BLECharacteristic::PROPERTY_NOTIFY |
    BLECharacteristic::PROPERTY_READ
  );
  pCharTx->addDescriptor(new BLE2902());

  // RX: web → auto (comandos)
  pCharRx = svc->createCharacteristic(
    CHAR_RX_UUID,
    BLECharacteristic::PROPERTY_WRITE |
    BLECharacteristic::PROPERTY_WRITE_NR
  );
  pCharRx->setCallbacks(new RxCB());

  svc->start();

  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(SERVICE_UUID);
  adv->setScanResponse(true);
  adv->setMinPreferred(0x06);
  BLEDevice::startAdvertising();

  Serial.println("[STATUS] Robrain-Car v5.0 listo");
}

// ═══════════════════════════════════════════════════════
// Loop
// ═══════════════════════════════════════════════════════

void loop() {
  // Reconexión BLE
  bool conectado = bleConnected;
  if (conectado && !blePrevConnected) {
    conectadoDesde  = millis();
    intervaloPedido = false;
  }
  // Pedir el intervalo fijo de 30 ms una vez, 1,5 s después de conectar
  if (conectado && !intervaloPedido && millis() - conectadoDesde >= CONN_REQ_DELAY_MS) {
    intervaloPedido = true;
    esp_ble_conn_update_params_t cp = {};
    memcpy(cp.bda, remoteBda, sizeof(esp_bd_addr_t));
    cp.min_int = CONN_INT;
    cp.max_int = CONN_INT;
    cp.latency = 0;
    cp.timeout = CONN_TIMEOUT;
    esp_ble_gap_update_conn_params(&cp);
  }
  if (!conectado && blePrevConnected) {
    delay(200);
    pServer->startAdvertising();
  }
  blePrevConnected = conectado;

  unsigned long now = millis();

  // 0. Pedidos que llegaron por BLE
  atenderPedidos(now);

  // 1. HC-SR04
  if (now - lastDistMeasure >= DIST_MEASURE_MS) {
    lastDistMeasure = now;
    actualizarDistancia();
  }

  // 2. Deadman switch (sin underflow si llega un paquete justo ahora)
  //    El loop NO escribe activeL/activeR (los escribe solo el callback):
  //    un brazo que dejó de responder cuenta como inactivo.
  bool armL = reciente(lastPktL, now, ARM_TIMEOUT_MS);
  bool armR = reciente(lastPktR, now, ARM_TIMEOUT_MS);

  bool espNowActivo = armL || armR;
  bool aL = armL && activeL;
  bool aR = armR && activeR;
  unsigned vL = armL ? (unsigned)emgL : 0u;
  unsigned vR = armR ? (unsigned)emgR : 0u;

  // 3. Parada de emergencia: se libera cuando pasó el mínimo
  //    y el chico relajó ambos brazos
  if (emergencia) {
    if (now - emergenciaDesde >= EMERG_MIN_MS && !aL && !aR) {
      emergencia = false;
      currentCmd = CMD_NONE;
      Serial.println("[EMERG] Liberada (brazos relajados)");
    } else {
      ejecutarMotores(CMD_STOP);
    }
  }

  // 4. Retroceso automático tras un obstáculo (v4.2)
  if (retrocediendo && !emergencia) {
    // retroDesde se toma después de 'now' (la medición del HC-SR04 tarda
    // unos ms): sin el cast la resta desbordaría y cortaría el retroceso
    long t = (long)(now - retroDesde);
    if (t < 0) t = 0;
    if (t < RETRO_PAUSA_MS) {
      ejecutarMotores(CMD_STOP);                       // pausa: no invertir de golpe
    } else if (lastDistCm >= RETRO_HASTA_CM || t >= RETRO_PAUSA_MS + RETRO_MAX_MS) {
      retrocediendo = false;
      ejecutarMotores(CMD_STOP);
      Serial.printf("[RETRO] Fin — distancia %.0f cm\n", lastDistCm);
    } else {
      ejecutarMotores(CMD_BACK);
    }
  }

  // 5. Control de motores (brazos / BLE manual)
  if (!emergencia && !retrocediendo) {
    if (espNowActivo) {
      // Modo AUTO: motores según contracción
      if (aL && aR)  ejecutarMotores(CMD_FORWARD);
      else if (aL)   ejecutarMotores(CMD_LEFT);
      else if (aR)   ejecutarMotores(CMD_RIGHT);
      else           ejecutarMotores(CMD_STOP);
    }
    else if (reciente(lastBleTime, now, ARM_TIMEOUT_MS)) {
      // BLE manual (sin ESP-NOW activo)
      ejecutarMotores(lastBleCmd);
    }
    else {
      ejecutarMotores(CMD_STOP);
    }
  }

  // 6. Reenviar datos a la web por BLE
  reenviarBle(vL, aL, vR, aR, espNowActivo);

  // 7. Debug periódico (incluye paquetes ESP-NOW por segundo)
  static unsigned long lastDebug = 0;
  if (now - lastDebug >= 1000) {
    lastDebug = now;
    uint32_t pL = cntL; cntL = 0;
    uint32_t pR = cntR; cntR = 0;
    uint32_t xL = lostL; lostL = 0;
    uint32_t xR = lostR; lostR = 0;
    Serial.printf("[STATUS] L=%u/%d R=%u/%d | pkts/s L=%u R=%u | perdidos/s L=%u R=%u | dist=%.0f obst=%d | cmd=%s%s%s\n",
                  vL, aL,
                  vR, aR,
                  (unsigned)pL, (unsigned)pR,
                  (unsigned)xL, (unsigned)xR,
                  lastDistCm, obstacleDetected,
                  cmdNombre(currentCmd),
                  emergencia ? " [EMERG]" : "",
                  retrocediendo ? " [RETRO]" : "");
  }

  delay(10);
}
