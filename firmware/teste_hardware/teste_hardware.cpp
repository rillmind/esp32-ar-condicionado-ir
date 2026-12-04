/* Teste de bancada do hardware real (ver docs/hardware-real.md).
 * Independente do sketch.ino da R6. Serial: 115200 baud, fim de linha "Nova linha".
 *
 * Nada e enviado ao ar sozinho: todo envio IR depende de um comando.
 */
#include <Arduino.h>
#include <IRac.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <IRutils.h>
#include <Wire.h>

constexpr uint8_t SDA_PIN = 21;
constexpr uint8_t SCL_PIN = 22;
constexpr uint8_t IR_TX_PIN = 4;
constexpr uint8_t STATUS_LED_PIN = 18;

constexpr uint8_t MAX_ADDR = 0x57;
constexpr uint8_t TEST_TEMP = 24;
constexpr unsigned long SCAN_INTERVAL = 5000; // tempo para ver/ouvir o ar reagir

IRsend irSend(IR_TX_PIN);
IRac ac(IR_TX_PIN);

uint8_t mpuAddr = 0x68; // vira 0x69 se AD0 estiver em nivel alto

// ---------- I2C ----------
bool i2cPresent(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

bool i2cWrite(uint8_t addr, uint8_t reg, uint8_t value) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool i2cRead(uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t len) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0)
    return false;
  if (Wire.requestFrom(addr, len) != len)
    return false;
  for (uint8_t i = 0; i < len; i++)
    buf[i] = Wire.read();
  return true;
}

void scanI2c() {
  uint8_t found = 0;
  for (uint8_t addr = 1; addr < 127; addr++) {
    if (!i2cPresent(addr))
      continue;
    found++;
    Serial.printf("[I2C] dispositivo em 0x%02X\n", addr);
  }
  Serial.printf("[I2C] total: %u\n", found);

  mpuAddr = (!i2cPresent(0x68) && i2cPresent(0x69)) ? 0x69 : 0x68;
  uint8_t id;
  if (i2cRead(mpuAddr, 0x75, &id, 1))
    Serial.printf("[MPU] WHO_AM_I = 0x%02X (MPU-6050 = 0x68)\n", id);
  if (i2cRead(MAX_ADDR, 0xFF, &id, 1))
    Serial.printf("[MAX] PART_ID = 0x%02X (MAX30102 = 0x15)\n", id);
}

bool startMpu() {
  // Acorda; acelerometro em +-2g; filtro de 94 Hz; taxa de 200 Hz
  return i2cWrite(mpuAddr, 0x6B, 0x00) && i2cWrite(mpuAddr, 0x1C, 0x00) &&
         i2cWrite(mpuAddr, 0x1A, 0x02) && i2cWrite(mpuAddr, 0x19, 4);
}

int16_t toInt16(const uint8_t *p) { return (int16_t)((p[0] << 8) | p[1]); }

// Desvio padrao da aceleracao (mg), somando os tres eixos
void measureVibration() {
  if (!startMpu()) {
    Serial.println("[MPU] nao respondeu");
    return;
  }
  delay(100);

  constexpr uint16_t SAMPLES = 400; // cerca de 2 s
  double mean[3] = {0, 0, 0}, m2[3] = {0, 0, 0};
  float chipTemp = NAN;
  for (uint16_t n = 1; n <= SAMPLES; n++) {
    uint8_t raw[8];
    if (!i2cRead(mpuAddr, 0x3B, raw, sizeof(raw))) {
      Serial.println("[MPU] falha de leitura");
      return;
    }
    for (uint8_t axis = 0; axis < 3; axis++) {
      const double value = toInt16(raw + 2 * axis) / 16.384;
      const double delta = value - mean[axis];
      mean[axis] += delta / n;
      m2[axis] += delta * (value - mean[axis]);
    }
    chipTemp = toInt16(raw + 6) / 340.0f + 36.53f;
    delay(5);
  }
  const double variance = (m2[0] + m2[1] + m2[2]) / SAMPLES;
  Serial.printf("[MPU] vibracao = %.2f mg | posicao XYZ = %.0f %.0f %.0f mg | "
                "temp do chip = %.1f C\n",
                sqrt(variance), mean[0], mean[1], mean[2], chipTemp);
}

void readMax() {
  uint8_t id;
  if (!i2cRead(MAX_ADDR, 0xFF, &id, 1) || id != 0x15) {
    Serial.println("[MAX] MAX30102 nao confirmado em 0x57");
    return;
  }
  i2cWrite(MAX_ADDR, 0x21, 0x01); // pede uma medida de temperatura do chip
  delay(100);
  uint8_t t[2];
  if (i2cRead(MAX_ADDR, 0x1F, t, 2))
    Serial.printf("[MAX] temp do chip = %.2f C\n",
                  (int8_t)t[0] + (t[1] & 0x0F) * 0.0625f);
}

// ---------- IR ----------
// ZH/LT-01: cada byte impar leva um dado; o par anterior e o complemento dele.
// Descricao do protocolo: arduino-heatpumpir (ToniA) e ESPHome.
void sendZhlt01(bool power) {
  uint8_t msg[12] = {0};
  msg[7] = (power ? 0x02 : 0x00) | 0x18; // ventilador auto, aletas fixas
  msg[9] = 0x20 | (TEST_TEMP - 16);      // modo frio
  msg[11] = 0xD5;                        // identificador do controle
  for (uint8_t i = 0; i < sizeof(msg); i += 2)
    msg[i] = ~msg[i + 1];

  irSend.sendGeneric(6100, 7400, 500, 1800, 500, 600, 500, 20000, msg,
                     sizeof(msg), 38, false, 0, 50);
}

constexpr int FIRST_PROTOCOL = 1;

void sendProtocol(int protocol, bool power, int model = -1) {
  stdAc::state_t st;
  IRac::initState(&st);
  st.protocol = (decode_type_t)protocol;
  st.model = model;
  st.power = power;
  st.mode = stdAc::opmode_t::kCool;
  st.celsius = true;
  st.degrees = TEST_TEMP;
  st.fanspeed = stdAc::fanspeed_t::kAuto;
  Serial.printf("[IR] %d = %s -> %s\n", protocol,
                typeToString(st.protocol).c_str(), power ? "ON" : "OFF");
  ac.sendAc(st, nullptr);
}

int scanNext = -1; // -1 = varredura parada
unsigned long lastScan = 0;

void listProtocols() {
  for (int p = FIRST_PROTOCOL; p <= kLastDecodeType; p++)
    if (IRac::isProtocolSupported((decode_type_t)p))
      Serial.printf("%d = %s\n", p, typeToString((decode_type_t)p).c_str());
}

void updateScan() {
  if (scanNext < 0 || millis() - lastScan < SCAN_INTERVAL)
    return;
  while (scanNext <= kLastDecodeType &&
         !IRac::isProtocolSupported((decode_type_t)scanNext))
    scanNext++;
  if (scanNext > kLastDecodeType) {
    scanNext = -1;
    Serial.println("[VARRER] fim da lista");
    return;
  }
  sendProtocol(scanNext++, true);
  lastScan = millis();
}

// ---------- Serial ----------
void printHelp() {
  Serial.println("i2c | vib | max | led | irled | elgin on/off | lista | "
                 "p <n> on/off [modelo] | varrer [n] | parar");
}

void handleCommand() {
  if (!Serial.available())
    return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();

  int number = 0, model = -1;
  char onOff[4] = "";
  if (cmd == "i2c") {
    scanI2c();
  } else if (cmd == "vib") {
    measureVibration();
  } else if (cmd == "max") {
    readMax();
  } else if (cmd == "led") {
    digitalWrite(STATUS_LED_PIN, !digitalRead(STATUS_LED_PIN));
  } else if (cmd == "irled") {
    Serial.println("[IR] piscando por 5 s: olhe o LED pela camera do celular");
    for (uint8_t i = 0; i < 10; i++) {
      digitalWrite(IR_TX_PIN, HIGH);
      delay(250);
      digitalWrite(IR_TX_PIN, LOW);
      delay(250);
    }
  } else if (cmd == "elgin on" || cmd == "elgin off") {
    sendZhlt01(cmd.endsWith("on"));
    Serial.println("[IR] ZH/LT-01 enviado");
  } else if (cmd == "lista") {
    listProtocols();
  } else if (cmd == "parar") {
    scanNext = -1;
    Serial.println("[VARRER] parado");
  } else if (cmd == "varrer" || cmd.startsWith("varrer ")) {
    scanNext = max(FIRST_PROTOCOL, (int)cmd.substring(6).toInt());
    lastScan = millis() - SCAN_INTERVAL;
  } else if (sscanf(cmd.c_str(), "p %d %3s %d", &number, onOff, &model) >= 2 &&
             number >= FIRST_PROTOCOL && number <= kLastDecodeType &&
             IRac::isProtocolSupported((decode_type_t)number) &&
             (!strcmp(onOff, "on") || !strcmp(onOff, "off"))) {
    sendProtocol(number, !strcmp(onOff, "on"), model);
  } else {
    printHelp();
  }
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(100);
  pinMode(STATUS_LED_PIN, OUTPUT);
  digitalWrite(STATUS_LED_PIN, LOW);
  Wire.begin(SDA_PIN, SCL_PIN);
  irSend.begin();

  Serial.println("\nTeste de hardware");
  scanI2c();
  printHelp();
}

void loop() {
  handleCommand();
  updateScan();
}
