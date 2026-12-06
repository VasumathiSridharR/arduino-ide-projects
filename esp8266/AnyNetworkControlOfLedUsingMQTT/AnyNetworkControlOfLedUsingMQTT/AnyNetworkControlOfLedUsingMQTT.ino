#include <EEPROM.h>
#include <ESP8266WiFi.h>
#include <PubSubClient.h>

#define EEPROM_SIZE 256
#define MAGIC_BYTE  0xC1

struct Config {
  uint8_t magic;
  char ssid[64];
  char pass[64];
  char prefix[48];
};

Config cfg;
const int LED_PIN = 2; // ESP8266-01S LED: LOW = ON, HIGH = OFF
const char* BROKER = "broker.emqx.io";
const int PORT = 1883;

WiFiClient espClient;
PubSubClient mqtt(espClient);

String line = "";
unsigned long lastTry = 0;

String cmdTopic()   { return String(cfg.prefix) + "/gpio2/set"; }
String stateTopic() { return String(cfg.prefix) + "/gpio2/state"; }
String clientId()   { return "esp01s-" + String(ESP.getChipId(), HEX); }

void saveCfg() {
  cfg.magic = MAGIC_BYTE;
  EEPROM.put(0, cfg);
  EEPROM.commit();
  Serial.println("[OK] Saved.");
}

void loadCfg() {
  EEPROM.get(0, cfg);
  if (cfg.magic != MAGIC_BYTE) {
    memset(&cfg, 0, sizeof(cfg));
    snprintf(cfg.prefix, sizeof(cfg.prefix), "sri-%06X", ESP.getChipId());
    saveCfg();
  }
}

void setLed(bool on) {
  digitalWrite(LED_PIN, on ? LOW : HIGH);
  if (mqtt.connected()) {
    mqtt.publish(stateTopic().c_str(), on ? "ON" : "OFF", true);
  }
}

void onMessage(char* topic, byte* payload, unsigned int len) {
  String msg;
  for (unsigned int i = 0; i < len; i++) msg += (char)payload[i];
  msg.trim();
  msg.toUpperCase();

  Serial.print("[MSG] ");
  Serial.println(msg);

  if (msg == "ON" || msg == "1") setLed(true);
  else if (msg == "OFF" || msg == "0") setLed(false);
}

void showInfo() {
  Serial.println("\n--- Info ---");
  Serial.println("SSID:   " + String(cfg.ssid));
  Serial.println("PASS:   " + String(cfg.pass[0] ? "********" : "(not set)"));
  Serial.println("PREFIX: " + String(cfg.prefix));
  Serial.println("CMD:    " + cmdTopic());
  Serial.println("STATE:  " + stateTopic());
  Serial.println("WiFi:   " + String(WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : "Disconnected"));
  Serial.println("MQTT:   " + String(mqtt.connected() ? "Connected" : "Disconnected"));
  Serial.println("------------\n");
}

void runCmd(String raw) {
  raw.trim();
  if (!raw.length()) return;
  String up = raw;
  up.toUpperCase();

  if (up == "SHOW") { showInfo(); return; }
  if (up == "LED ON") { setLed(true); return; }
  if (up == "LED OFF") { setLed(false); return; }
  if (up == "RESET") { cfg.magic = 0; saveCfg(); ESP.restart(); }

  if (up.startsWith("SET SSID ")) {
    raw.substring(9).toCharArray(cfg.ssid, sizeof(cfg.ssid));
    saveCfg();
    WiFi.begin(cfg.ssid, cfg.pass);
  } else if (up.startsWith("SET PASS ")) {
    raw.substring(9).toCharArray(cfg.pass, sizeof(cfg.pass));
    saveCfg();
    WiFi.begin(cfg.ssid, cfg.pass);
  } else if (up.startsWith("SET PREFIX ")) {
    raw.substring(11).toCharArray(cfg.prefix, sizeof(cfg.prefix));
    saveCfg();
  } else {
    Serial.println("Use: SET SSID <x>, SET PASS <x>, SET PREFIX <x>, LED ON, LED OFF, SHOW, RESET");
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH); // Start OFF

  EEPROM.begin(EEPROM_SIZE);
  loadCfg();

  WiFi.mode(WIFI_STA);
  if (cfg.ssid[0]) WiFi.begin(cfg.ssid, cfg.pass);

  mqtt.setServer(BROKER, PORT);
  mqtt.setCallback(onMessage);
  showInfo();
}

void loop() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') { runCmd(line); line = ""; }
    else if (c != '\r') line += c;
  }

  if (WiFi.status() == WL_CONNECTED && !mqtt.connected() && millis() - lastTry > 3000) {
    lastTry = millis();
    if (mqtt.connect(clientId().c_str())) {
      Serial.println("[MQTT] Connected");
      mqtt.subscribe(cmdTopic().c_str());
      mqtt.publish(stateTopic().c_str(), digitalRead(LED_PIN) == LOW ? "ON" : "OFF", true);
    }
  }
  if (mqtt.connected()) mqtt.loop();
}