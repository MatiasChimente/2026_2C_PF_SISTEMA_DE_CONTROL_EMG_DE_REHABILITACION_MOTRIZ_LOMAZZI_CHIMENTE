#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_system.h>
#include <esp_attr.h>
#include <Preferences.h>

/* ══════════════════════════════════════════════════════════
   ROBRAIN KIDS — SENSOR EMG · BRAZO IZQUIERDO
   ESP32-C3 Super Mini  ·  MyoWare 2.0 (salida ENV)
   v5.0 — arquitectura con ESP32 central

   El brazo ya NO usa Bluetooth: manda su señal solo por ESP-NOW
   al ESP32 central, que es el único que habla con el celular.
   Así el celular tiene una sola conexión BLE y los dos brazos
   dejan de competir entre sí (fin del efecto "subibaja").

   Funcionamiento:
     - Al encender busca el beacon del central (1 por segundo),
       guarda su dirección en memoria y desde ahí le manda los
       datos directamente (con confirmación de entrega).
     - Envía ~35 veces por segundo + al instante en cada cambio
       contraído/relajado.
     - Recibe del central: umbral (SET_TH) y recalibración (CALIB).
     - Ya no hay "modo juegos / modo auto" en el brazo: siempre
       manda al central; el central decide si reenvía al auto.

   LED azul de la placa (GPIO8):
     fijo            = el central está recibiendo
     parpadeo rápido = conoce al central pero no confirma la entrega
     parpadeo lento  = buscando al central

   Señal (sin cambios): media recortada → baseline → ganancia →
          filtro asimétrico → Schmitt trigger con histéresis
══════════════════════════════════════════════════════════ */

// ── Identidad ──────────────────────────────────────────
#define ARM_ID       'L'
#define ARM_NAME     "Brazo-L"

// ── Hardware ───────────────────────────────────────────
#define PIN_EMG       3          // GPIO3 — ENV del MyoWare 2.0
#define PIN_LED       8          // LED azul de la SuperMini (activo en BAJO)
#define LED_ON        LOW
#define LED_OFF       HIGH
#define WIFI_CHANNEL  1

// Batería (opcional): divisor resistivo LiPo → PIN_VBAT.
//   Ej.: 2 × 100 kΩ a GPIO4 → PIN_VBAT 4, VBAT_DIV 2.0 · -1 = desactivado
#define PIN_VBAT        -1
#define VBAT_DIV        2.0f
#define VBAT_PERIOD_MS  5000

// ── Procesamiento de señal (sin cambios) ───────────────
#define DEFAULT_THRESHOLD  800
#define RELEASE_HOLD_MS     80
#define ENV_GAIN          2.2f
#define ALPHA_ATTACK     0.60f
#define ALPHA_DECAY      0.35f
#define HYST_RATIO       0.12f
#define HYST_MIN            30
#define HYST_MAX           120
#define NUM_SAMPLES         20
#define SAMPLE_US          250

// ── Transmisión ────────────────────────────────────────
#define SEND_MS         28       // ~35 Hz
#define ACK_OK_MS      500       // LED fijo si hubo entrega confirmada hace menos

// ═══════════════════════════════════════════════════════
// Protocolo ESP-NOW (idéntico en central, brazos y auto)
// ═══════════════════════════════════════════════════════

#define RK_M0 'R'
#define RK_M1 'K'
enum : uint8_t { PKT_BEACON = 1, PKT_ARM_EMG = 2, PKT_ARM_CMD = 3, PKT_CAR_CMD = 4, PKT_CAR_TXT = 5 };
enum : uint8_t { ARMCMD_SET_TH = 1, ARMCMD_CALIB = 2 };

typedef struct __attribute__((packed)) {
  char m0, m1; uint8_t type; uint8_t mode; uint8_t ver;
} pkt_beacon_t;

typedef struct __attribute__((packed)) {
  char m0, m1; uint8_t type;
  char arm; uint8_t active; uint16_t raw; uint16_t th;
  uint32_t seq; uint8_t boot; uint8_t resets; uint16_t vbat;
} pkt_arm_emg_t;

typedef struct __attribute__((packed)) {
  char m0, m1; uint8_t type;
  char arm; uint8_t cmd; uint16_t value; uint8_t pad;
} pkt_arm_cmd_t;

// ═══════════════════════════════════════════════════════
// Estado
// ═══════════════════════════════════════════════════════

// Diagnóstico de reinicios (sobrevive a reinicios, no a apagados)
RTC_NOINIT_ATTR uint32_t rtcMagic;
RTC_NOINIT_ATTR uint32_t rtcResets;
#define RTC_MAGIC 0x524B4944UL
esp_reset_reason_t motivoReinicio = ESP_RST_UNKNOWN;

Preferences prefs;

// Central
uint8_t       hubMac[6] = {0};
bool          hubConocido = false;     // hay peer registrado
uint8_t       hubMacNueva[6] = {0};
volatile bool hubNuevo = false;        // llegó beacon de un central distinto

// Pedidos del central (escritos en el callback, ejecutados en loop)
volatile int  threshold   = DEFAULT_THRESHOLD;
volatile bool calibPedida = false;

// Entrega
volatile unsigned long lastAckOk = 0;
volatile uint32_t ackOk = 0, ackFail = 0;

// Señal
int   baselineOffset = 0;
float filteredValue  = 0.0f;
bool  isContracted   = false;
bool  prevContracted = false;
unsigned long belowSince = 0;

// Timing
uint32_t      seq        = 0;
unsigned long lastSend   = 0;
unsigned long lastVbat   = 0;
unsigned long lastDebug  = 0;
uint16_t      vbatMv     = 0;

// ═══════════════════════════════════════════════════════
// Calibración de línea base
// ═══════════════════════════════════════════════════════

void calibrarBaseline() {
  long sum = 0;
  for (int i = 0; i < 100; i++) {
    sum += analogRead(PIN_EMG);
    delay(3);
  }
  baselineOffset = sum / 100;
  filteredValue  = 0.0f;
  Serial.printf("[CALIB] Baseline: %d\n", baselineOffset);
}

// ═══════════════════════════════════════════════════════
// Lectura EMG (sin cambios)
// ═══════════════════════════════════════════════════════

uint16_t leerEMG() {
  int  minVal = 4095, maxVal = 0;
  long sum = 0;
  for (int i = 0; i < NUM_SAMPLES; i++) {
    int s = analogRead(PIN_EMG);
    sum += s;
    if (s < minVal) minVal = s;
    if (s > maxVal) maxVal = s;
    delayMicroseconds(SAMPLE_US);
  }
  int promedio    = (sum - minVal - maxVal) / (NUM_SAMPLES - 2);
  int neto        = max(0, promedio - baselineOffset);
  int amplificado = (int)(neto * ENV_GAIN);

  float alpha = (amplificado > filteredValue) ? ALPHA_ATTACK : ALPHA_DECAY;
  filteredValue = alpha * amplificado + (1.0f - alpha) * filteredValue;
  return (uint16_t)constrain((int)filteredValue, 0, 4095);
}

// ═══════════════════════════════════════════════════════
// Detección de contracción (Schmitt trigger, sin cambios)
// ═══════════════════════════════════════════════════════

bool detectarContraccion(uint16_t valor) {
  int th      = threshold;
  int hyst    = constrain((int)(th * HYST_RATIO), HYST_MIN, HYST_MAX);
  int upperTh = th + hyst;
  int lowerTh = max(20, th - hyst);

  prevContracted = isContracted;
  unsigned long now = millis();

  if (!isContracted) {
    if (valor >= upperTh) { isContracted = true; belowSince = 0; }
  } else {
    if (valor <= lowerTh) {
      if (belowSince == 0)                          belowSince = now;
      else if (now - belowSince >= RELEASE_HOLD_MS) { isContracted = false; belowSince = 0; }
    } else {
      belowSince = 0;
    }
  }
  return (isContracted != prevContracted);
}

// ═══════════════════════════════════════════════════════
// ESP-NOW
// ═══════════════════════════════════════════════════════

void onEspNowRecv(const uint8_t* mac, const uint8_t* data, int len) {
  if (len < 3 || data[0] != RK_M0 || data[1] != RK_M1) return;
  uint8_t type = data[2];

  if (type == PKT_BEACON && len == sizeof(pkt_beacon_t)) {
    if (!hubConocido || memcmp(mac, hubMac, 6) != 0) {
      memcpy(hubMacNueva, mac, 6);
      hubNuevo = true;                    // se registra en loop
    }
  }
  else if (type == PKT_ARM_CMD && len == sizeof(pkt_arm_cmd_t)) {
    if (hubConocido && memcmp(mac, hubMac, 6) != 0) return;   // solo del central propio
    pkt_arm_cmd_t c;
    memcpy(&c, data, sizeof(c));
    if (c.arm != ARM_ID) return;
    if (c.cmd == ARMCMD_SET_TH && c.value >= 50 && c.value <= 4095) threshold = c.value;
    else if (c.cmd == ARMCMD_CALIB) calibPedida = true;
  }
}

void onEspNowSent(const uint8_t* mac, esp_now_send_status_t status) {
  if (status == ESP_NOW_SEND_SUCCESS) { lastAckOk = millis(); ackOk++; }
  else ackFail++;
}

void registrarCentral(const uint8_t* mac, bool guardar) {
  if (hubConocido && esp_now_is_peer_exist(hubMac)) esp_now_del_peer(hubMac);
  memcpy(hubMac, mac, 6);
  esp_now_peer_info_t p = {};
  memcpy(p.peer_addr, hubMac, 6);
  p.channel = WIFI_CHANNEL;
  p.encrypt = false;
  hubConocido = (esp_now_add_peer(&p) == ESP_OK);
  if (hubConocido && guardar) prefs.putBytes("hub", hubMac, 6);
  Serial.printf("[ESP-NOW] Central %02X:%02X:%02X:%02X:%02X:%02X %s\n",
                hubMac[0], hubMac[1], hubMac[2], hubMac[3], hubMac[4], hubMac[5],
                hubConocido ? (guardar ? "(nuevo, guardado)" : "(memoria)") : "(ERROR)");
}

// ═══════════════════════════════════════════════════════
// Setup
// ═══════════════════════════════════════════════════════

void setup() {
  Serial.begin(115200);

  motivoReinicio = esp_reset_reason();
  if (rtcMagic != RTC_MAGIC || motivoReinicio == ESP_RST_POWERON) {
    rtcMagic = RTC_MAGIC; rtcResets = 0;
  } else {
    rtcResets++;
  }
  Serial.printf("[BOOT] %s · motivo %d · reinicios %lu\n", ARM_NAME,
                (int)motivoReinicio, (unsigned long)rtcResets);

  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LED_OFF);

  analogReadResolution(12);
  analogSetPinAttenuation(PIN_EMG, ADC_11db);
  pinMode(PIN_EMG, INPUT);
#if PIN_VBAT >= 0
  analogSetPinAttenuation(PIN_VBAT, ADC_11db);
  pinMode(PIN_VBAT, INPUT);
#endif
  calibrarBaseline();

  // ESP-NOW en canal fijo
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  WiFi.setTxPower(WIFI_POWER_8_5dBm);   // fix antena SuperMini
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);

  if (esp_now_init() != ESP_OK) {
    Serial.println("[ESP-NOW] Error al iniciar — reiniciando");
    delay(1000);
    ESP.restart();
  }
  esp_now_register_recv_cb(onEspNowRecv);
  esp_now_register_send_cb(onEspNowSent);

  // Central guardado de una sesión anterior → empezar a mandar ya
  prefs.begin("rk", false);
  uint8_t guardado[6];
  if (prefs.getBytes("hub", guardado, 6) == 6) registrarCentral(guardado, false);

  Serial.printf("[STATUS] %s v5.0 listo · MAC %s\n", ARM_NAME, WiFi.macAddress().c_str());
}

// ═══════════════════════════════════════════════════════
// Loop
// ═══════════════════════════════════════════════════════

void loop() {
  // 0. Pedidos
  if (hubNuevo) {
    hubNuevo = false;
    uint8_t mac[6];
    memcpy(mac, hubMacNueva, 6);
    registrarCentral(mac, true);
  }
  if (calibPedida) {
    calibPedida = false;
    calibrarBaseline();
  }

  unsigned long now = millis();

#if PIN_VBAT >= 0
  if (now - lastVbat >= VBAT_PERIOD_MS || lastVbat == 0) {
    lastVbat = now;
    uint32_t mv = 0;
    for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_VBAT);
    vbatMv = (uint16_t)((mv / 8) * VBAT_DIV);
  }
#endif

  // 1. Leer y procesar
  uint16_t emg = leerEMG();
  bool cambio = detectarContraccion(emg);

  // 2. Enviar al central
  now = millis();
  if (hubConocido && (cambio || now - lastSend >= SEND_MS)) {
    lastSend = now;
    pkt_arm_emg_t p;
    p.m0 = RK_M0; p.m1 = RK_M1; p.type = PKT_ARM_EMG;
    p.arm    = ARM_ID;
    p.active = isContracted ? 1 : 0;
    p.raw    = emg;
    p.th     = (uint16_t)threshold;
    p.seq    = seq++;
    p.boot   = (uint8_t)motivoReinicio;
    p.resets = (uint8_t)(rtcResets > 255 ? 255 : rtcResets);
    p.vbat   = vbatMv;
    esp_now_send(hubMac, (uint8_t*)&p, sizeof(p));
  }

  // 3. LED de enlace
  bool recibe = lastAckOk && (long)(now - lastAckOk) < (long)ACK_OK_MS;
  bool led;
  if (recibe)           led = true;
  else if (hubConocido) led = (now / 125) % 2;
  else                  led = (now / 500) % 2;
  digitalWrite(PIN_LED, led ? LED_ON : LED_OFF);

  // 4. Debug cada 2 s
  if (now - lastDebug >= 2000) {
    lastDebug = now;
    Serial.printf("[STATUS] emg=%u act=%d th=%d | entregas ok=%lu fallidas=%lu | central=%s\n",
                  emg, isContracted, (int)threshold,
                  (unsigned long)ackOk, (unsigned long)ackFail,
                  hubConocido ? (recibe ? "OK" : "sin respuesta") : "buscando");
    ackOk = ackFail = 0;
  }

  delay(2);
}
