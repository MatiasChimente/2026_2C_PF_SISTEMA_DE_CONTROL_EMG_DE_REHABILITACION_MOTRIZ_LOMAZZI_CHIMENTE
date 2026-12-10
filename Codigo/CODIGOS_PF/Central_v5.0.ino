#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_gap_ble_api.h>
#include <esp_system.h>

/* ══════════════════════════════════════════════════════════
   ROBRAIN KIDS — ESP32 CENTRAL (HUB)
   ESP32-C3 Super Mini · alimentado por USB junto al celular/PC
   v5.0

   Arquitectura v5.0:
     Brazo Izq ──ESP-NOW──┐
                          ├──► CENTRAL ◄──BLE (única conexión)──► Web
     Brazo Der ──ESP-NOW──┘       │
                                  └──ESP-NOW──► Auto (solo en modo AUTO)

   Por qué: el celular tiene una sola radio Bluetooth y repartía
   turnos entre las conexiones de los dos brazos; con intervalos
   distintos se pisaban (efecto "subibaja" y desconexiones). Con
   el central hay UNA sola conexión BLE: no hay con quién competir.

   Protocolo BLE  central → web (notificaciones de texto):
     "E:<valL>,<valR>,<okL>,<okR>,<seq>"   EMG de ambos brazos
         ok = 1 si llegó un paquete de ese brazo hace < 500 ms
         (si ok = 0 el valor va en 0: nunca un dato viejo)
     "A:<L|R>,<ok>,<paq/s>,<perdidos>,<reinicio>,<n>,<mV>,<umbral>"
                                           estado de cada brazo (1/s)
     "K:<ok>,<paq/s>"                      estado del auto (1/s)
     "U:…" "T:…" "D:…"                     mensajes del auto (reenvío)
     "P:<n>"                               respuesta a PING
     "S:boot,<motivo>,0" / "S:int,<ms>"    diagnóstico del central

   Protocolo BLE  web → central:
     "MODE:AUTO" | "MODE:GAMES"
     "SET_TH:L:<n>" | "SET_TH:R:<n>"
     "CALIB" | "CALIB:L" | "CALIB:R"
     "PING:<n>"
     "CAR:<comando>"   (TRIML:d, TRIMR:d, TRIMRESET, TRIMQUERY,
                        SPEED:n, DIST, TESTOBS, CLEAROBS, ESTOP…)

   LED azul de la placa (GPIO8):
     fijo = llegan los dos brazos · parpadeo rápido = llega uno
     parpadeo lento = no llega ninguno
══════════════════════════════════════════════════════════ */

// ── Identidad / BLE ────────────────────────────────────
#define DEVICE_NAME   "Robrain-Hub"
#define SERVICE_UUID  "7a1c0001-5b2e-4d8a-9c1e-2f6b9a7c0d10"
#define CHAR_RX_UUID  "7a1c0002-5b2e-4d8a-9c1e-2f6b9a7c0d10"   // web → central
#define CHAR_TX_UUID  "7a1c0003-5b2e-4d8a-9c1e-2f6b9a7c0d10"   // central → web
#define BLE_TX_POWER  ESP_PWR_LVL_P3

// Intervalo BLE fijo (unidades de 1,25 ms)
#define CONN_INT           24     // 30 ms
#define CONN_INT_MS        30
#define CONN_TIMEOUT      600     // 6 s
#define CONN_REQ_DELAY_MS 1500
#define CONN_REQ_RETRY_MS 5000

// Envío a la web: 1,5 × intervalo real, mínimo 40 ms (≤ 1 dato por turno)
#define WEB_SEND_MIN_MS      40
#define WEB_SEND_MAX_MS     100
#define WEB_SEND_DEFAULT_MS  40

// ── ESP-NOW ────────────────────────────────────────────
#define WIFI_CHANNEL     1
#define ARM_FRESH_MS   500        // brazo "presente" si mandó hace menos
#define CAR_FRESH_MS  1500
#define BEACON_MS     1000
#define TH_RESEND_MS   500

// ── LEDs ───────────────────────────────────────────────
#define PIN_LED        8          // LED azul de la SuperMini (activo en BAJO)
#define LED_ON         LOW
#define LED_OFF        HIGH
#define PIN_LED_L     -1          // LEDs externos opcionales (activo en ALTO)
#define PIN_LED_R     -1

// ═══════════════════════════════════════════════════════
// Protocolo ESP-NOW (idéntico en central, brazos y auto)
// ═══════════════════════════════════════════════════════

#define RK_M0 'R'
#define RK_M1 'K'
enum : uint8_t { PKT_BEACON = 1, PKT_ARM_EMG = 2, PKT_ARM_CMD = 3, PKT_CAR_CMD = 4, PKT_CAR_TXT = 5 };
enum : uint8_t { ARMCMD_SET_TH = 1, ARMCMD_CALIB = 2 };

typedef struct __attribute__((packed)) {      // central → todos (broadcast)
  char m0, m1; uint8_t type; uint8_t mode; uint8_t ver;
} pkt_beacon_t;

typedef struct __attribute__((packed)) {      // brazo → central
  char m0, m1; uint8_t type;
  char arm; uint8_t active; uint16_t raw; uint16_t th;
  uint32_t seq; uint8_t boot; uint8_t resets; uint16_t vbat;
} pkt_arm_emg_t;

typedef struct __attribute__((packed)) {      // central → brazo
  char m0, m1; uint8_t type;
  char arm; uint8_t cmd; uint16_t value; uint8_t pad;
} pkt_arm_cmd_t;

typedef struct __attribute__((packed)) {      // central → auto
  char m0, m1; uint8_t type; uint16_t seq; char text[25];
} pkt_car_cmd_t;

typedef struct __attribute__((packed)) {      // auto → central
  char m0, m1; uint8_t type; char text[60];
} pkt_car_txt_t;

// Formato que el auto ya entendía (8 bytes) — se reenvía tal cual
typedef struct __attribute__((packed)) {
  char arm; uint8_t active; uint16_t raw; uint32_t seq;
} emg_packet_t;

// ═══════════════════════════════════════════════════════
// Estado
// ═══════════════════════════════════════════════════════

struct ArmState {
  volatile uint16_t raw     = 0;
  volatile bool     active  = false;
  volatile unsigned long lastAt = 0;
  volatile uint32_t cnt     = 0;      // paquetes en el último segundo
  volatile uint32_t lost    = 0;      // perdidos acumulados
  volatile uint16_t th      = 0;      // umbral que informa el brazo
  volatile uint8_t  boot    = 0;
  volatile uint8_t  resets  = 0;
  volatile uint16_t vbat    = 0;
  volatile bool     fwdPend = false;  // hay dato nuevo para el auto
  volatile bool     macNueva = false;
  uint32_t lastSeq  = 0;
  bool     haveSeq  = false;
  uint8_t  mac[6]   = {0};
  bool     peer     = false;
  uint16_t thWanted = 0;              // umbral pedido por la web (0 = ninguno)
  bool     calibPend = false;
  unsigned long lastThSend = 0;
  uint32_t fwdSeq   = 0;
  uint32_t pps      = 0;              // paquetes/s (último segundo)
};
ArmState arms[2];                     // 0 = L, 1 = R
inline int idxArm(char a) { return a == 'L' ? 0 : (a == 'R' ? 1 : -1); }
const char ARM_CH[2] = {'L', 'R'};

// Auto
volatile unsigned long carLastAt = 0;
volatile uint32_t carCnt = 0;
uint32_t carPps = 0;
uint8_t  carMac[6] = {0};
volatile bool carMacNueva = false;
bool     carPeer = false;
uint16_t carCmdSeq = 0;
uint8_t  bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// Cola de textos del auto → web (la llena el callback ESP-NOW)
#define TXT_Q 8
char     carTxtQ[TXT_Q][61];
volatile uint8_t carTxtHead = 0, carTxtTail = 0;

// Cola de comandos web → central (la llena el callback BLE)
#define CMD_Q 12
char     webCmdQ[CMD_Q][40];
volatile uint8_t webCmdHead = 0, webCmdTail = 0;

// Modo
bool modoAuto = false;

// BLE
BLEServer*         pServer = nullptr;
BLECharacteristic* pTx = nullptr;
BLECharacteristic* pRx = nullptr;
volatile bool bleConnected = false;
bool blePrev = false;
esp_bd_addr_t remoteBda;
volatile uint16_t connIntervalMs = 0;
volatile bool intervaloNuevo = false;
unsigned long conectadoDesde = 0;
bool pedidoHecho = false, reintentoHecho = false, bootInformado = false;
esp_reset_reason_t motivoReinicio = ESP_RST_UNKNOWN;

// Último "U:" del auto (se reenvía a la web como máximo cada CAR_U_MS:
// la web solo lo usa para distancia/obstáculo/pantalla, y así no se
// satura la conexión BLE en modo AUTO)
#define CAR_U_MS 200
char          lastU[61] = {0};
bool          lastUPend = false;
unsigned long lastUSend = 0;

// Timing
unsigned long lastWebSend = 0, lastBeacon = 0, lastStatus = 0;
uint32_t webSeq = 0;

// ═══════════════════════════════════════════════════════
// Utilidades
// ═══════════════════════════════════════════════════════

const char* nombreReinicio(uint8_t r) {
  switch ((esp_reset_reason_t)r) {
    case ESP_RST_POWERON:   return "POWERON";
    case ESP_RST_BROWNOUT:  return "BROWNOUT";
    case ESP_RST_PANIC:     return "PANIC";
    case ESP_RST_INT_WDT:   return "INT_WDT";
    case ESP_RST_TASK_WDT:  return "TASK_WDT";
    case ESP_RST_WDT:       return "WDT";
    case ESP_RST_SW:        return "SW";
    case ESP_RST_EXT:       return "EXT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    default:                return "UNKNOWN";
  }
}

bool fresco(unsigned long t, unsigned long now, unsigned long ventana) {
  return t != 0 && (long)(now - t) < (long)ventana;
}

uint16_t periodoWeb() {
  uint16_t ci = connIntervalMs;
  if (ci == 0) return WEB_SEND_DEFAULT_MS;
  uint16_t p = (uint16_t)(ci * 3 / 2);
  if (p < WEB_SEND_MIN_MS) p = WEB_SEND_MIN_MS;
  if (p > WEB_SEND_MAX_MS) p = WEB_SEND_MAX_MS;
  return p;
}

void notificar(const char* txt) {
  if (!bleConnected || !pTx) return;
  pTx->setValue((uint8_t*)txt, strlen(txt));
  pTx->notify();
}

void agregarPeer(const uint8_t* mac) {
  if (esp_now_is_peer_exist(mac)) return;
  esp_now_peer_info_t p = {};
  memcpy(p.peer_addr, mac, 6);
  p.channel = WIFI_CHANNEL;
  p.encrypt = false;
  esp_now_add_peer(&p);
}

// ═══════════════════════════════════════════════════════
// ESP-NOW: recepción (tarea WiFi — solo copia datos)
// ═══════════════════════════════════════════════════════

void onEspNowRecv(const uint8_t* mac, const uint8_t* data, int len) {
  if (len < 3 || data[0] != RK_M0 || data[1] != RK_M1) return;
  uint8_t type = data[2];

  if (type == PKT_ARM_EMG && len == sizeof(pkt_arm_emg_t)) {
    pkt_arm_emg_t p;
    memcpy(&p, data, sizeof(p));
    int i = idxArm(p.arm);
    if (i < 0) return;
    ArmState& a = arms[i];
    if (a.haveSeq) {
      uint32_t d = p.seq - a.lastSeq;          // reinicio del brazo → enorme → se ignora
      if (d > 1 && d < 1000) a.lost += d - 1;
    }
    a.lastSeq = p.seq; a.haveSeq = true;
    a.raw     = p.raw;
    a.active  = (p.active == 1);
    a.th      = p.th;
    a.boot    = p.boot;
    a.resets  = p.resets;
    a.vbat    = p.vbat;
    a.lastAt  = millis();
    a.cnt++;
    a.fwdPend = true;
    if (memcmp(a.mac, mac, 6) != 0) { memcpy(a.mac, mac, 6); a.macNueva = true; }
  }
  else if (type == PKT_CAR_TXT && len == sizeof(pkt_car_txt_t)) {
    carLastAt = millis();
    carCnt++;
    if (memcmp(carMac, mac, 6) != 0) { memcpy(carMac, mac, 6); carMacNueva = true; }
    uint8_t next = (carTxtHead + 1) % TXT_Q;
    if (next != carTxtTail) {                     // si la cola está llena, se descarta
      memcpy(carTxtQ[carTxtHead], data + 3, 60);
      carTxtQ[carTxtHead][60] = 0;
      carTxtHead = next;
    }
  }
}

// ═══════════════════════════════════════════════════════
// ESP-NOW: envíos (solo desde loop)
// ═══════════════════════════════════════════════════════

void enviarBeacon() {
  pkt_beacon_t b = {RK_M0, RK_M1, PKT_BEACON, (uint8_t)(modoAuto ? 1 : 0), 50};
  esp_now_send(bcast, (uint8_t*)&b, sizeof(b));
}

void enviarCmdBrazo(int i, uint8_t cmd, uint16_t value) {
  ArmState& a = arms[i];
  if (!a.peer) return;
  pkt_arm_cmd_t c = {RK_M0, RK_M1, PKT_ARM_CMD, ARM_CH[i], cmd, value, 0};
  esp_now_send(a.mac, (uint8_t*)&c, sizeof(c));
}

void enviarCmdAuto(const char* txt) {
  pkt_car_cmd_t c = {};
  c.m0 = RK_M0; c.m1 = RK_M1; c.type = PKT_CAR_CMD;
  c.seq = ++carCmdSeq;
  strncpy(c.text, txt, sizeof(c.text) - 1);
  if (carPeer) {
    esp_now_send(carMac, (uint8_t*)&c, sizeof(c));       // con confirmación y reintentos
  } else {
    // Auto todavía no identificado: broadcast 2 veces (el auto descarta repetidos por seq)
    esp_now_send(bcast, (uint8_t*)&c, sizeof(c));
    delay(3);
    esp_now_send(bcast, (uint8_t*)&c, sizeof(c));
  }
}

void reenviarAlAuto(int i) {
  ArmState& a = arms[i];
  emg_packet_t p;
  p.arm    = ARM_CH[i];
  p.active = a.active ? 1 : 0;
  p.raw    = a.raw;
  p.seq    = a.fwdSeq++;
  esp_now_send(carPeer ? carMac : bcast, (uint8_t*)&p, sizeof(p));
}

// ═══════════════════════════════════════════════════════
// Comandos de la web (se procesan en loop)
// ═══════════════════════════════════════════════════════

void procesarComandoWeb(const String& cmd) {
  if (cmd == "MODE:AUTO")       { modoAuto = true;  Serial.println("[MODO] AUTO — reenviando al auto"); return; }
  if (cmd == "MODE:GAMES")      { modoAuto = false; Serial.println("[MODO] JUEGOS"); return; }

  if (cmd.startsWith("SET_TH:")) {                 // SET_TH:L:800
    int i = idxArm(cmd.charAt(7));
    int th = cmd.substring(9).toInt();
    if (i >= 0 && th >= 50 && th <= 4095) {
      arms[i].thWanted   = th;
      arms[i].lastThSend = 0;                      // enviar ya
    }
    return;
  }
  if (cmd == "CALIB")           { arms[0].calibPend = arms[1].calibPend = true; return; }
  if (cmd.startsWith("CALIB:")) { int i = idxArm(cmd.charAt(6)); if (i >= 0) arms[i].calibPend = true; return; }

  if (cmd.startsWith("PING:")) {
    char buf[20];
    snprintf(buf, sizeof(buf), "P:%s", cmd.substring(5).c_str());
    notificar(buf);
    return;
  }
  if (cmd.startsWith("CAR:")) {
    String c = cmd.substring(4);
    enviarCmdAuto(c.c_str());
    return;
  }
}

// ═══════════════════════════════════════════════════════
// BLE
// ═══════════════════════════════════════════════════════

void pedirIntervaloBle() {
  if (!bleConnected) return;
  esp_ble_conn_update_params_t cp = {};
  memcpy(cp.bda, remoteBda, sizeof(esp_bd_addr_t));
  cp.min_int = CONN_INT;
  cp.max_int = CONN_INT;
  cp.latency = 0;
  cp.timeout = CONN_TIMEOUT;
  esp_ble_gap_update_conn_params(&cp);
}

void gapHandler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t* param) {
  if (event == ESP_GAP_BLE_UPDATE_CONN_PARAMS_EVT &&
      param->update_conn_params.status == ESP_BT_STATUS_SUCCESS) {
    connIntervalMs = (uint16_t)((param->update_conn_params.conn_int * 5) / 4);
    intervaloNuevo = true;
  }
}

class ServerCB : public BLEServerCallbacks {
  void onConnect(BLEServer* s, esp_ble_gatts_cb_param_t* p) override {
    memcpy(remoteBda, p->connect.remote_bda, sizeof(esp_bd_addr_t));
    connIntervalMs = 0;
    bleConnected = true;
    Serial.println("[BLE] Web conectada");
  }
  void onDisconnect(BLEServer* s) override {
    bleConnected = false;
    connIntervalMs = 0;
    Serial.println("[BLE] Web desconectada");
  }
};

class RxCB : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) override {
    std::string v = c->getValue();
    uint8_t next = (webCmdHead + 1) % CMD_Q;
    if (v.empty() || next == webCmdTail) return;   // cola llena → se descarta
    size_t n = v.size() < 39 ? v.size() : 39;
    memcpy(webCmdQ[webCmdHead], v.data(), n);
    webCmdQ[webCmdHead][n] = 0;
    webCmdHead = next;
  }
};

// ═══════════════════════════════════════════════════════
// Setup
// ═══════════════════════════════════════════════════════

void setup() {
  Serial.begin(115200);
  motivoReinicio = esp_reset_reason();

  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LED_OFF);
#if PIN_LED_L >= 0
  pinMode(PIN_LED_L, OUTPUT);
#endif
#if PIN_LED_R >= 0
  pinMode(PIN_LED_R, OUTPUT);
#endif

  // ESP-NOW (canal fijo)
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  WiFi.setTxPower(WIFI_POWER_8_5dBm);      // fix antena SuperMini
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);
  if (esp_now_init() != ESP_OK) {
    Serial.println("[ESP-NOW] Error al iniciar — reiniciando");
    delay(1000);
    ESP.restart();
  }
  esp_now_register_recv_cb(onEspNowRecv);
  agregarPeer(bcast);

  // BLE
  BLEDevice::init(DEVICE_NAME);
  BLEDevice::setCustomGapHandler(gapHandler);
  esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_DEFAULT, BLE_TX_POWER);
  esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV,     BLE_TX_POWER);

  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new ServerCB());
  BLEService* svc = pServer->createService(SERVICE_UUID);
  pTx = svc->createCharacteristic(CHAR_TX_UUID,
          BLECharacteristic::PROPERTY_NOTIFY | BLECharacteristic::PROPERTY_READ);
  pTx->addDescriptor(new BLE2902());
  pRx = svc->createCharacteristic(CHAR_RX_UUID,
          BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  pRx->setCallbacks(new RxCB());
  svc->start();

  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(SERVICE_UUID);
  adv->setScanResponse(true);
  adv->setMinPreferred(0x06);
  BLEDevice::startAdvertising();

  Serial.printf("[STATUS] Robrain-Hub v5.0 listo · MAC %s · reinicio %s\n",
                WiFi.macAddress().c_str(), nombreReinicio(motivoReinicio));
}

// ═══════════════════════════════════════════════════════
// Loop
// ═══════════════════════════════════════════════════════

void loop() {
  unsigned long now = millis();

  // ── 1. Comandos de la web ──
  while (webCmdTail != webCmdHead) {
    String cmd = String(webCmdQ[webCmdTail]);
    webCmdTail = (webCmdTail + 1) % CMD_Q;
    cmd.trim();
    if (cmd.length()) procesarComandoWeb(cmd);
  }

  // ── 2. Dispositivos nuevos → registrar como peers (envío con confirmación) ──
  for (int i = 0; i < 2; i++) {
    if (arms[i].macNueva) {
      arms[i].macNueva = false;
      agregarPeer(arms[i].mac);
      arms[i].peer = true;
      Serial.printf("[ESP-NOW] Brazo %c: %02X:%02X:%02X:%02X:%02X:%02X\n", ARM_CH[i],
                    arms[i].mac[0], arms[i].mac[1], arms[i].mac[2],
                    arms[i].mac[3], arms[i].mac[4], arms[i].mac[5]);
    }
  }
  if (carMacNueva) {
    carMacNueva = false;
    agregarPeer(carMac);
    carPeer = true;
    Serial.println("[ESP-NOW] Auto identificado");
  }

  // ── 3. Umbral y calibración hacia los brazos (se autocorrige si un brazo se reinicia) ──
  for (int i = 0; i < 2; i++) {
    ArmState& a = arms[i];
    bool presente = fresco(a.lastAt, now, ARM_FRESH_MS);
    if (!presente || !a.peer) continue;
    if (a.thWanted && a.th != a.thWanted && now - a.lastThSend >= TH_RESEND_MS) {
      a.lastThSend = now;
      enviarCmdBrazo(i, ARMCMD_SET_TH, a.thWanted);
    }
    if (a.calibPend) {
      a.calibPend = false;
      enviarCmdBrazo(i, ARMCMD_CALIB, 0);
    }
  }

  // ── 4. Modo AUTO: reenviar al auto el último dato de cada brazo ──
  if (modoAuto) {
    for (int i = 0; i < 2; i++) {
      if (arms[i].fwdPend) {
        arms[i].fwdPend = false;
        reenviarAlAuto(i);
      }
    }
  } else {
    arms[0].fwdPend = arms[1].fwdPend = false;
  }

  // ── 5. Beacon (los brazos y el auto encuentran al central con esto) ──
  if (now - lastBeacon >= BEACON_MS) {
    lastBeacon = now;
    enviarBeacon();
  }

  // ── 6. BLE: conexión, intervalo, estado ──
  bool conectado = bleConnected;
  if (conectado && !blePrev) {
    conectadoDesde = now;
    pedidoHecho = reintentoHecho = bootInformado = false;
  }
  if (!conectado && blePrev) {
    delay(100);
    pServer->startAdvertising();
  }
  blePrev = conectado;

  if (conectado) {
    if (!pedidoHecho && now - conectadoDesde >= CONN_REQ_DELAY_MS) {
      pedidoHecho = true;
      if (connIntervalMs != CONN_INT_MS) pedirIntervaloBle();
    }
    if (!reintentoHecho && now - conectadoDesde >= CONN_REQ_RETRY_MS) {
      reintentoHecho = true;
      if (connIntervalMs != CONN_INT_MS) pedirIntervaloBle();
    }
    if (!bootInformado && now - conectadoDesde >= 2000) {
      bootInformado = true;
      char buf[40];
      snprintf(buf, sizeof(buf), "S:boot,%s,0", nombreReinicio(motivoReinicio));
      notificar(buf);
      if (connIntervalMs) intervaloNuevo = true;
    }
    if (intervaloNuevo && bootInformado) {
      intervaloNuevo = false;
      char buf[20];
      snprintf(buf, sizeof(buf), "S:int,%u", (unsigned)connIntervalMs);
      notificar(buf);
      Serial.printf("[BLE] Intervalo %u ms → envío cada %u ms\n",
                    (unsigned)connIntervalMs, (unsigned)periodoWeb());
    }

    // Mensajes del auto: "T:"/"D:" (respuestas) al instante, "U:" solo el último cada 200 ms
    for (int k = 0; k < 4 && carTxtTail != carTxtHead; k++) {
      const char* m = carTxtQ[carTxtTail];
      if (m[0] == 'U' && m[1] == ':') {
        strncpy(lastU, m, sizeof(lastU) - 1);
        lastUPend = true;
      } else {
        notificar(m);
      }
      carTxtTail = (carTxtTail + 1) % TXT_Q;
    }
    if (lastUPend && now - lastUSend >= CAR_U_MS) {
      lastUSend = now;
      lastUPend = false;
      notificar(lastU);
    }

    // EMG de ambos brazos
    if (now - lastWebSend >= periodoWeb()) {
      lastWebSend = now;
      bool okL = fresco(arms[0].lastAt, now, ARM_FRESH_MS);
      bool okR = fresco(arms[1].lastAt, now, ARM_FRESH_MS);
      char buf[48];
      snprintf(buf, sizeof(buf), "E:%u,%u,%u,%u,%lu",
               okL ? (unsigned)arms[0].raw : 0u,
               okR ? (unsigned)arms[1].raw : 0u,
               okL ? 1u : 0u, okR ? 1u : 0u,
               (unsigned long)webSeq++);
      notificar(buf);
    }
  } else {
    carTxtTail = carTxtHead;   // sin web, los mensajes del auto se descartan
  }

  // ── 7. Estado por segundo (web + monitor serie) ──
  if (now - lastStatus >= 1000) {
    lastStatus = now;
    for (int i = 0; i < 2; i++) {
      arms[i].pps = arms[i].cnt;
      arms[i].cnt = 0;
    }
    carPps = carCnt; carCnt = 0;
    bool carOk = fresco(carLastAt, now, CAR_FRESH_MS);

    if (conectado && bootInformado) {
      for (int i = 0; i < 2; i++) {
        ArmState& a = arms[i];
        char buf[64];
        snprintf(buf, sizeof(buf), "A:%c,%u,%lu,%lu,%s,%u,%u,%u",
                 ARM_CH[i],
                 fresco(a.lastAt, now, ARM_FRESH_MS) ? 1u : 0u,
                 (unsigned long)a.pps, (unsigned long)a.lost,
                 a.lastAt ? nombreReinicio(a.boot) : "-",
                 (unsigned)a.resets, (unsigned)a.vbat, (unsigned)a.th);
        notificar(buf);
      }
      char buf[24];
      snprintf(buf, sizeof(buf), "K:%u,%lu", carOk ? 1u : 0u, (unsigned long)carPps);
      notificar(buf);
    }

    Serial.printf("[STATUS] web=%d modo=%s | L: %lu paq/s perd=%lu th=%u | R: %lu paq/s perd=%lu th=%u | auto=%d (%lu/s)\n",
                  conectado, modoAuto ? "AUTO" : "JUEGOS",
                  (unsigned long)arms[0].pps, (unsigned long)arms[0].lost, (unsigned)arms[0].th,
                  (unsigned long)arms[1].pps, (unsigned long)arms[1].lost, (unsigned)arms[1].th,
                  carOk, (unsigned long)carPps);
  }

  // ── 8. LEDs ──
  bool okL = fresco(arms[0].lastAt, now, ARM_FRESH_MS);
  bool okR = fresco(arms[1].lastAt, now, ARM_FRESH_MS);
  bool led;
  if (okL && okR)      led = true;                         // fijo
  else if (okL || okR) led = (now / 125) % 2;              // rápido
  else                 led = (now / 500) % 2;              // lento
  digitalWrite(PIN_LED, led ? LED_ON : LED_OFF);
#if PIN_LED_L >= 0
  digitalWrite(PIN_LED_L, okL ? HIGH : LOW);
#endif
#if PIN_LED_R >= 0
  digitalWrite(PIN_LED_R, okR ? HIGH : LOW);
#endif

  delay(1);
}
