/* Controle do ar-condicionado por IR com interface web.
 *
 * - Pela serial: "wifi <rede> <senha>" coloca o ESP na rede de casa. A pagina
 *   abre no IP mostrado na serial ou em http://arcondicionado.local
 * - Sem rede salva, ou se ela nao conectar em 20 s, o ESP cria a rede
 *   "ArCondicionado-XXXX" (senha "arcondicionado") -> http://192.168.4.1
 *   Ela some 60 s depois de conectar na rede de casa.
 * - O pino do LED IR e detectado sozinho ao ligar (pino com o resistor de
 *   1 kOhm e o transistor le nivel baixo com o pull-up interno).
 *
 * Serial 115200: mostra o pino, os enderecos e cada comando enviado.
 */
#include <Arduino.h>
#include <ESPmDNS.h>
#include <IRac.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <IRutils.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>

#include "pagina.h"

constexpr char AP_PASSWORD[] = "arcondicionado";
constexpr char HOSTNAME[] = "arcondicionado";
constexpr uint8_t DEFAULT_IR_PIN = 4;
constexpr int PROTOCOL_ZHLT01 = -1; // ZH/LT-01 (Elgin e outras), fora da IRremoteESP8266
constexpr uint8_t MIN_TEMP = 16;
constexpr uint8_t MAX_TEMP = 30;
constexpr uint32_t AP_FALLBACK_MS = 20000; // sem rede de casa por esse tempo -> liga a rede propria
constexpr uint32_t AP_OFF_MS = 60000;      // conectado por esse tempo -> desliga a rede propria
constexpr uint32_t STA_RETRY_MS = 120000;  // com a rede propria ligada, tenta a de casa a cada 2 min

// Pinos que podem ter o transistor; ficam de fora os de boot, flash, serial e so-entrada
constexpr uint8_t CANDIDATE_PINS[] = {4,  5,  13, 14, 16, 17, 18, 19,
                                      21, 22, 23, 25, 26, 27, 32, 33};

struct Settings {
  int protocol = PROTOCOL_ZHLT01;
  int irPin = -1; // -1 = detectar
  uint8_t temperature = 24;
  String wifiSsid;
  String wifiPassword;
};

Settings settings;
bool power = false; // o ESP nao sabe o estado real do ar; comeca desligado
uint8_t irPin = DEFAULT_IR_PIN;
String detectedPins;
String lastCommand = "nenhum";

Preferences prefs;
WebServer server(80);
IRsend *irSend = nullptr;
IRac *irAc = nullptr;

// ---------- configuracao salva ----------
void loadSettings() {
  prefs.begin("ar", false); // leitura/escrita: cria o espaco na primeira vez

  settings.protocol = prefs.getInt("proto", PROTOCOL_ZHLT01);
  settings.irPin = prefs.getInt("pin", -1);
  settings.temperature = prefs.getUChar("temp", 24);
  if (prefs.isKey("ssid")) { // evita aviso no log quando ainda nao ha rede salva
    settings.wifiSsid = prefs.getString("ssid");
    settings.wifiPassword = prefs.getString("pass");
  }
  prefs.end();
}

void saveSettings() {
  prefs.begin("ar", false);
  prefs.putInt("proto", settings.protocol);
  prefs.putInt("pin", settings.irPin);
  prefs.putUChar("temp", settings.temperature);
  prefs.putString("ssid", settings.wifiSsid);
  prefs.putString("pass", settings.wifiPassword);
  prefs.end();
}

// ---------- pino IR ----------
uint8_t detectIrPin() {
  int found = -1;
  detectedPins = "";
  for (uint8_t pin : CANDIDATE_PINS) {
    pinMode(pin, INPUT_PULLUP);
    delay(2);
    if (digitalRead(pin) == LOW) {
      detectedPins += (detectedPins.isEmpty() ? "" : ", ") + String(pin);
      if (found < 0)
        found = pin;
    }
    pinMode(pin, INPUT);
  }
  if (found < 0) {
    Serial.printf("[IR] nenhum pino detectado, usando GPIO %u\n", DEFAULT_IR_PIN);
    return DEFAULT_IR_PIN;
  }
  Serial.printf("[IR] pinos com algo ligado: %s -> usando GPIO %d\n",
                detectedPins.c_str(), found);
  return found;
}

// Diagnostico: le cada pino com pull-up e com pull-down.
// Solto: pull-up=1 e pull-down=0. Ligado na base do transistor: pull-up=0.
void listPins() {
  constexpr uint8_t PINS[] = {0,  2,  4,  5,  12, 13, 14, 15, 16, 17, 18, 19,
                              21, 22, 23, 25, 26, 27, 32, 33, 34, 35, 36, 39};
  for (uint8_t pin : PINS) {
    int up = -1;
    if (pin < 34) { // 34-39 nao tem pull-up/pull-down interno
      pinMode(pin, INPUT_PULLUP);
      delay(2);
      up = digitalRead(pin);
    }
    pinMode(pin, INPUT_PULLDOWN);
    delay(2);
    const int down = digitalRead(pin);
    pinMode(pin, INPUT);
    const bool loaded = up == 0 || down == 1;
    Serial.printf("[PINO] GPIO %2u  pull-up=%2d  pull-down=%d %s%s\n", pin, up,
                  down, loaded ? "<- algo ligado" : "",
                  pin == irPin ? " (pino do IR)" : "");
  }
  if (irSend)
    irSend->begin(); // o pino do IR volta a ser saida
  Serial.println("[PINO] GPIO 0 sempre aparece ligado: e o resistor do botao BOOT");
}

void setupIr() {
  irPin = settings.irPin >= 0 ? settings.irPin : detectIrPin();
  delete irSend;
  delete irAc;
  irSend = new IRsend(irPin);
  irAc = new IRac(irPin);
  irSend->begin();
  Serial.printf("[IR] transmitindo no GPIO %u\n", irPin);
}

// ---------- envio IR ----------
void sendZhlt01() {
  uint8_t msg[12] = {0};
  msg[7] = (power ? 0x02 : 0x00) | 0x18;                // ventilador auto, aletas fixas
  msg[9] = 0x20 | (settings.temperature - MIN_TEMP);   // modo frio
  msg[11] = 0xD5;                                       // identificador do controle
  for (uint8_t i = 0; i < sizeof(msg); i += 2)
    msg[i] = ~msg[i + 1];
  irSend->sendGeneric(6100, 7400, 500, 1800, 500, 600, 500, 20000, msg,
                      sizeof(msg), 38, false, 0, 50);
}

// Pisca o LED IR por 5 s (38 kHz, 10 vezes/s) para ver pela camera do celular.
// So a portadora, sem comando: o ar nao reage.
void blinkIr() {
  Serial.printf("[IR] piscando o GPIO %u por 5 s\n", irPin);
  irSend->enableIROut(38);
  for (uint8_t i = 0; i < 50; i++) {
    irSend->mark(50000);
    irSend->space(50000);
  }
}

String protocolName(int protocol) {
  if (protocol == PROTOCOL_ZHLT01)
    return "ZH/LT-01 (Elgin)";
  return typeToString((decode_type_t)protocol);
}

void sendAcState() {
  if (settings.protocol == PROTOCOL_ZHLT01) {
    sendZhlt01();
  } else {
    stdAc::state_t st;
    IRac::initState(&st);
    st.protocol = (decode_type_t)settings.protocol;
    st.power = power;
    st.mode = stdAc::opmode_t::kCool;
    st.celsius = true;
    st.degrees = settings.temperature;
    st.fanspeed = stdAc::fanspeed_t::kAuto;
    irAc->sendAc(st, nullptr);
  }
  lastCommand = String(power ? "ligar" : "desligar") + ", " +
                settings.temperature + " C, " + protocolName(settings.protocol);
  Serial.printf("[IR] enviado: %s (GPIO %u)\n", lastCommand.c_str(), irPin);
}

bool isValidProtocol(int protocol) {
  return protocol == PROTOCOL_ZHLT01 ||
         (protocol > 0 && protocol <= kLastDecodeType &&
          IRac::isProtocolSupported((decode_type_t)protocol));
}

// ---------- JSON ----------
String jsonEscape(const String &text) {
  String out;
  for (char c : text) {
    if (c == '"' || c == '\\')
      out += '\\';
    if ((uint8_t)c >= 0x20)
      out += c;
  }
  return out;
}

String stateJson() {
  String json = "{";
  json += "\"power\":" + String(power ? "true" : "false");
  json += ",\"temperature\":" + String(settings.temperature);
  json += ",\"minTemp\":" + String(MIN_TEMP) + ",\"maxTemp\":" + String(MAX_TEMP);
  json += ",\"protocol\":" + String(settings.protocol);
  json += ",\"protocolName\":\"" + jsonEscape(protocolName(settings.protocol)) + "\"";
  json += ",\"irPin\":" + String(irPin);
  json += ",\"irPinSetting\":" + String(settings.irPin);
  json += ",\"detectedPins\":\"" + detectedPins + "\"";
  json += ",\"lastCommand\":\"" + jsonEscape(lastCommand) + "\"";
  json += ",\"wifiSsid\":\"" + jsonEscape(settings.wifiSsid) + "\"";
  json += ",\"wifiConnected\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false");
  json += ",\"stationIp\":\"" + WiFi.localIP().toString() + "\"";
  json += ",\"apSsid\":\"" + jsonEscape(WiFi.softAPSSID()) + "\"";
  json += "}";
  return json;
}

String protocolsJson() {
  String json = "[{\"id\":-1,\"name\":\"ZH/LT-01 (Elgin)\"}";
  for (int p = 1; p <= kLastDecodeType; p++) {
    if (!IRac::isProtocolSupported((decode_type_t)p))
      continue;
    json += ",{\"id\":" + String(p) + ",\"name\":\"" +
            typeToString((decode_type_t)p) + "\"}";
  }
  return json + "]";
}

// ---------- rotas ----------
void replyState() { server.send(200, "application/json", stateJson()); }

void replyError(const char *message) {
  server.send(400, "application/json",
              String("{\"error\":\"") + message + "\"}");
}

// POST /api/ar  power=1|0 & temperature=16..30 (qualquer um dos dois)
void handleAc() {
  if (server.hasArg("temperature")) {
    const int temp = server.arg("temperature").toInt();
    if (temp < MIN_TEMP || temp > MAX_TEMP)
      return replyError("temperatura fora de 16-30");
    settings.temperature = temp;
    saveSettings();
  }
  if (server.hasArg("power"))
    power = server.arg("power") == "1";

  // Com o ar desligado, so guarda a temperatura (enviar poderia ligar o ar)
  if (server.hasArg("power") || power)
    sendAcState();
  replyState();
}

// POST /api/config  protocol=<id> & irPin=-1|<gpio>
void handleConfig() {
  if (server.hasArg("protocol")) {
    const int protocol = server.arg("protocol").toInt();
    if (!isValidProtocol(protocol))
      return replyError("protocolo invalido");
    settings.protocol = protocol;
  }
  if (server.hasArg("irPin")) {
    const int pin = server.arg("irPin").toInt();
    bool valid = pin == -1;
    for (uint8_t candidate : CANDIDATE_PINS)
      valid |= pin == candidate;
    if (!valid)
      return replyError("pino invalido");
    settings.irPin = pin;
    setupIr();
  }
  saveSettings();
  replyState();
}

uint32_t wifiChangedAt = 0; // inicio da tentativa, ou ultima vez que conectou/caiu
// Procurar a rede de casa faz o radio trocar de canal e derruba quem esta na
// rede propria. Por isso, com a rede propria ligada, a busca fica pausada.
bool stationPaused = false;

void connectStation() {
  wifiChangedAt = millis();
  stationPaused = false;
  if (settings.wifiSsid.isEmpty())
    return;
  Serial.printf("[WIFI] conectando em \"%s\"...\n", settings.wifiSsid.c_str());
  WiFi.begin(settings.wifiSsid.c_str(), settings.wifiPassword.c_str());
}

void setWifi(const String &ssid, const String &password) {
  settings.wifiSsid = ssid;
  settings.wifiPassword = password;
  saveSettings();
  WiFi.disconnect();
  connectStation();
}

// POST /api/wifi  ssid=... & password=...  (ssid vazio = esquecer a rede)
void handleWifi() {
  const String ssid = server.arg("ssid"), password = server.arg("password");
  replyState();
  delay(100);
  setWifi(ssid, password);
}

void setupServer() {
  server.on("/", HTTP_GET, [] { server.send_P(200, "text/html", PAGE); });
  server.on("/api/estado", HTTP_GET, replyState);
  server.on("/api/protocolos", HTTP_GET,
            [] { server.send(200, "application/json", protocolsJson()); });
  server.on("/api/ar", HTTP_POST, handleAc);
  server.on("/api/config", HTTP_POST, handleConfig);
  server.on("/api/wifi", HTTP_POST, handleWifi);
  server.on("/api/piscar", HTTP_POST, [] {
    replyState();
    blinkIr();
  });
  server.onNotFound([] { server.send(404, "text/plain", "nao encontrado"); });
  server.begin();
}

// ---------- Wi-Fi ----------
void printStationUrl() {
  Serial.printf("[WIFI] conectado em \"%s\": http://%s  ou  http://%s.local\n",
                settings.wifiSsid.c_str(), WiFi.localIP().toString().c_str(),
                HOSTNAME);
}

uint8_t lastDisconnectReason = 0; // codigo do ESP-IDF; 0 = nenhum

void onWifiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP)
    printStationUrl();
  else if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED &&
           info.wifi_sta_disconnected.reason != WIFI_REASON_ASSOC_LEAVE)
    lastDisconnectReason = info.wifi_sta_disconnected.reason; // ignora a pausa feita pelo proprio ESP
}

const char *disconnectReasonText(uint8_t reason) {
  switch (reason) {
  case WIFI_REASON_NO_AP_FOUND:
    return "rede nao encontrada (longe, desligada ou so 5 GHz)";
  case WIFI_REASON_AUTH_FAIL:
  case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
  case WIFI_REASON_HANDSHAKE_TIMEOUT:
    return "senha errada";
  case WIFI_REASON_AUTH_EXPIRE:
  case WIFI_REASON_ASSOC_FAIL:
    return "o roteador recusou a conexao";
  default:
    return "outro";
  }
}

// Redes que o ESP enxerga (so 2.4 GHz)
void listNetworks() {
  Serial.println("[WIFI] procurando redes...");
  const bool retrying =
      WiFi.status() != WL_CONNECTED && !settings.wifiSsid.isEmpty() && !stationPaused;
  if (retrying)
    WiFi.disconnect(); // a busca falha enquanto o ESP tenta conectar
  const int count = WiFi.scanNetworks();
  for (int i = 0; i < count; i++)
    Serial.printf("[WIFI] %-32s sinal %4d dBm  canal %2d%s\n", WiFi.SSID(i).c_str(),
                  WiFi.RSSI(i), WiFi.channel(i),
                  WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "  aberta" : "");
  if (count <= 0)
    Serial.printf("[WIFI] nenhuma rede encontrada (%d)\n", count);
  WiFi.scanDelete();
  if (retrying)
    connectStation();
}

bool apOn() { return WiFi.getMode() & WIFI_AP; }

void startAp() {
  char apSsid[32];
  const uint64_t mac = ESP.getEfuseMac();
  snprintf(apSsid, sizeof(apSsid), "ArCondicionado-%02X%02X",
           (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(apSsid, AP_PASSWORD);
  Serial.printf("[WIFI] rede propria: \"%s\" senha \"%s\" -> http://%s\n",
                apSsid, AP_PASSWORD, WiFi.softAPIP().toString().c_str());
}

// A rede propria so fica ligada enquanto a rede de casa nao funciona
void updateAp() {
  static bool wasConnected = false;
  const bool connected = WiFi.status() == WL_CONNECTED;
  if (connected != wasConnected) {
    wasConnected = connected;
    wifiChangedAt = millis();
  }
  if (!connected && !apOn() &&
      (settings.wifiSsid.isEmpty() || millis() - wifiChangedAt > AP_FALLBACK_MS)) {
    Serial.println("[WIFI] sem rede de casa, ligando a rede propria");
    startAp();
  } else if (connected && apOn() && millis() - wifiChangedAt > AP_OFF_MS) {
    Serial.println("[WIFI] desligando a rede propria (use o endereco da rede de casa)");
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
  }

  if (connected || !apOn() || settings.wifiSsid.isEmpty())
    return;
  if (!stationPaused && millis() - wifiChangedAt > AP_FALLBACK_MS) {
    Serial.printf("[WIFI] pausando a busca por \"%s\" para a rede propria ficar estavel\n",
                  settings.wifiSsid.c_str());
    WiFi.disconnect();
    stationPaused = true;
    wifiChangedAt = millis();
  } else if (stationPaused && millis() - wifiChangedAt > STA_RETRY_MS &&
             WiFi.softAPgetStationNum() == 0) { // so tenta de novo sem ninguem conectado
    connectStation();
  }
}

void setupWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.onEvent(onWifiEvent);

  connectStation();
  updateAp(); // sem rede salva, ja cria a rede propria
  if (MDNS.begin(HOSTNAME))
    MDNS.addService("http", "tcp", 80);
}

// ---------- serial (para teste sem celular) ----------
constexpr char HELP[] = "Comandos: on | off | t <16-30> | estado | pinos | "
                        "wifi [<rede> <senha> | esquecer] | redes | piscar";

void handleSerial() {
  if (!Serial.available())
    return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  if (cmd == "on" || cmd == "off") {
    power = cmd == "on";
    sendAcState();
  } else if (cmd.startsWith("t ")) {
    settings.temperature = constrain(cmd.substring(2).toInt(), MIN_TEMP, MAX_TEMP);
    saveSettings();
    if (power)
      sendAcState();
    else
      Serial.printf("[AR] temperatura %u C (envia ao ligar)\n", settings.temperature);
  } else if (cmd == "estado") {
    Serial.println(stateJson());
  } else if (cmd == "pinos") {
    listPins();
  } else if (cmd == "wifi") {
    if (WiFi.status() == WL_CONNECTED)
      printStationUrl();
    else
      Serial.printf("[WIFI] sem conexao (rede salva: \"%s\", ultimo erro %u: %s)\n",
                    settings.wifiSsid.c_str(), lastDisconnectReason,
                    disconnectReasonText(lastDisconnectReason));
  } else if (cmd == "redes") {
    listNetworks();
  } else if (cmd == "piscar") {
    blinkIr();
  } else if (cmd == "wifi esquecer") {
    setWifi("", "");
    Serial.println("[WIFI] rede esquecida");
  } else if (cmd.startsWith("wifi ")) {
    // O nome da rede pode ter espacos: a senha e o que vem depois do ultimo espaco
    const String args = cmd.substring(5);
    const int split = args.lastIndexOf(' ');
    if (split < 0)
      setWifi(args, ""); // rede aberta
    else
      setWifi(args.substring(0, split), args.substring(split + 1));
  } else {
    Serial.println(HELP);
  }
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(100);
  Serial.println("\n=== Ar-condicionado IR + Web ===");

  loadSettings();
  setupIr();
  setupWifi();
  setupServer();

  Serial.printf("[AR] protocolo %s, %u C\n",
                protocolName(settings.protocol).c_str(), settings.temperature);
  Serial.println(HELP);
}

void loop() {
  server.handleClient();
  handleSerial();
  updateAp();
}
