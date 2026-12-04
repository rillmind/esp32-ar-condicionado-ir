/* Teste so com a placa ESP32, sem nada ligado.
 * Serial 115200. Comandos: info | wifi | toque | led | ir
 */
#include <Arduino.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <WiFi.h>

constexpr uint8_t BOOT_BUTTON = 0; // botao BOOT da placa
constexpr uint8_t LED_PIN = 2;     // LED azul em muitas placas (a DevKitC V4 nao tem)
constexpr uint8_t TOUCH_PIN = 32;  // encostar o dedo no pino 32
constexpr uint8_t IR_TX_PIN = 4;   // mesmo pino do circuito com S9014

IRsend irSend(IR_TX_PIN);
unsigned long lastBeat = 0;
bool lastButton = HIGH;

void printInfo() {
  Serial.printf("[INFO] %s rev %u, %u nucleos, %u MHz\n", ESP.getChipModel(),
                ESP.getChipRevision(), ESP.getChipCores(),
                ESP.getCpuFreqMHz());
  Serial.printf("[INFO] flash %u MB | RAM livre %u KB | MAC %s\n",
                ESP.getFlashChipSize() / (1024 * 1024),
                ESP.getFreeHeap() / 1024, WiFi.macAddress().c_str());
}

void scanWifi() {
  Serial.println("[WIFI] procurando redes...");
  const int n = WiFi.scanNetworks();
  for (int i = 0; i < n; i++)
    Serial.printf("[WIFI] %2d) %-32s %4d dBm\n", i + 1, WiFi.SSID(i).c_str(),
                  WiFi.RSSI(i));
  Serial.printf("[WIFI] %d redes\n", n);
  WiFi.scanDelete();
}

void readTouch() {
  Serial.println("[TOQUE] 5 s: encoste e solte o dedo no pino 32");
  const uint16_t untouched = touchRead(TOUCH_PIN); // valor sem o dedo
  for (uint8_t i = 0; i < 10; i++) {
    const uint16_t value = touchRead(TOUCH_PIN);
    // o dedo derruba o valor; abaixo de 70% do inicial conta como toque
    Serial.printf("[TOQUE] %3u %s\n", value,
                  value < untouched * 7 / 10 ? "<- tocando" : "");
    delay(500);
  }
}

void blinkLed() {
  Serial.println("[LED] piscando o GPIO 2");
  for (uint8_t i = 0; i < 6; i++) {
    digitalWrite(LED_PIN, !digitalRead(LED_PIN));
    delay(250);
  }
  digitalWrite(LED_PIN, LOW);
}

// Mesmo quadro "ligar" do teste_hardware (ZH/LT-01, frio, 24 C).
// Sem LED IR ligado nada sai, mas mostra que o envio roda e quanto demora.
void sendIr() {
  uint8_t msg[12] = {0};
  msg[7] = 0x02 | 0x18;
  msg[9] = 0x20 | (24 - 16);
  msg[11] = 0xD5;
  for (uint8_t i = 0; i < sizeof(msg); i += 2)
    msg[i] = ~msg[i + 1];

  const unsigned long start = micros();
  irSend.sendGeneric(6100, 7400, 500, 1800, 500, 600, 500, 20000, msg,
                     sizeof(msg), 38, false, 0, 50);
  Serial.printf("[IR] quadro enviado no GPIO %u em %lu ms\n", IR_TX_PIN,
                (micros() - start) / 1000);
}

void handleCommand() {
  if (!Serial.available())
    return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  if (cmd == "info")
    printInfo();
  else if (cmd == "wifi")
    scanWifi();
  else if (cmd == "toque")
    readTouch();
  else if (cmd == "led")
    blinkLed();
  else if (cmd == "ir")
    sendIr();
  else
    Serial.println("Comandos: info | wifi | toque | led | ir  (e aperte BOOT)");
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(100);
  pinMode(BOOT_BUTTON, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  irSend.begin();
  WiFi.mode(WIFI_STA);

  Serial.println("\n=== Teste da placa (sem nada ligado) ===");
  printInfo();
  Serial.println("Comandos: info | wifi | toque | led | ir  (e aperte BOOT)");
}

void loop() {
  handleCommand();

  const bool button = digitalRead(BOOT_BUTTON);
  if (button != lastButton) {
    Serial.println(button == LOW ? "[BOTAO] BOOT apertado" : "[BOTAO] BOOT solto");
    lastButton = button;
    delay(30);
  }

  if (millis() - lastBeat >= 5000) {
    lastBeat = millis();
    Serial.printf("[VIVO] %lu s ligado\n", millis() / 1000);
  }
}
