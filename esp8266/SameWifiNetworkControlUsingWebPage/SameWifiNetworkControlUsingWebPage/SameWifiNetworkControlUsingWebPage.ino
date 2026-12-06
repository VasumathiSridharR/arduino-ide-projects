#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <EEPROM.h>

const int RELAY_PIN = 0;            // GPIO0 on ESP-01S relay module (active-LOW)
const int STATUS_LED = LED_BUILTIN; // GPIO2 built-in LED (active-LOW)
const int EEPROM_SIZE = 128;
const int SSID_ADDR = 0;
const int PASS_ADDR = 40;
const int MAX_LEN = 39;

ESP8266WebServer server(80);
bool relayIsOn = false;
bool ledIsOn = false;
bool serverStarted = false;

String savedSsid = "";
String savedPass = "";
String serialBuffer = "";

void setLedState(bool turnOn) {
  ledIsOn = turnOn;
  digitalWrite(STATUS_LED, ledIsOn ? LOW : HIGH); // Active-LOW LED
}

void setRelayOnlyState(bool turnOn) {
  relayIsOn = turnOn;
  digitalWrite(RELAY_PIN, relayIsOn ? LOW : HIGH); // Active-LOW relay
}

void setRelayState(bool turnOn) {
  setRelayOnlyState(turnOn);
  setLedState(turnOn);
}

void writeStringToEEPROM(int addr, const String& data) {
  int len = min((int)data.length(), MAX_LEN);
  for (int i = 0; i < len; i++) {
    EEPROM.write(addr + i, data[i]);
  }
  EEPROM.write(addr + len, '\0');
}

String readStringFromEEPROM(int addr) {
  char buf[MAX_LEN + 1];
  for (int i = 0; i < MAX_LEN; i++) {
    char c = EEPROM.read(addr + i);
    buf[i] = c;
    if (c == '\0') break;
  }
  buf[MAX_LEN] = '\0';
  return String(buf);
}

void saveCredentialsAndRestart(const String& ssid, const String& pass) {
  writeStringToEEPROM(SSID_ADDR, ssid);
  writeStringToEEPROM(PASS_ADDR, pass);
  EEPROM.commit();
  Serial.println("Wi-Fi saved. Restarting...");
  Serial.flush();
  delay(300);
  ESP.restart();
}

String statusJson() {
  return String("{\"relay\":\"") + (relayIsOn ? "ON" : "OFF") +
         "\",\"led\":\"" + (ledIsOn ? "ON" : "OFF") + "\"}";
}

void startWebServer() {
  if (serverStarted) return;

  server.on("/", []() {
    String html = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>ESP8266 Relay & LED Dashboard</title>
  <style>
    * { box-sizing: border-box; }
    body {
      font-family: system-ui, -apple-system, Arial, sans-serif;
      margin: 0;
      padding: 24px 16px;
      background: #0f172a;
      color: #f8fafc;
      display: flex;
      justify-content: center;
      align-items: center;
      min-height: 100vh;
    }
    .panel {
      width: 100%;
      max-width: 440px;
      background: #1e293b;
      border: 1px solid #334155;
      border-radius: 16px;
      padding: 24px;
      box-shadow: 0 12px 32px rgba(0, 0, 0, 0.35);
    }
    .header {
      display: flex;
      justify-content: space-between;
      align-items: center;
      margin-bottom: 20px;
    }
    .header h1 {
      font-size: 1.25rem;
      margin: 0;
    }
    .sync-pill {
      font-size: 0.75rem;
      padding: 4px 10px;
      border-radius: 999px;
      background: #064e3b;
      color: #6ee7b7;
      border: 1px solid #10b981;
    }
    .sync-pill.err {
      background: #450a0a;
      color: #fca5a5;
      border-color: #ef4444;
    }
    .device-box {
      background: #0f172a;
      border: 1px solid #334155;
      border-radius: 12px;
      padding: 16px;
      margin-bottom: 14px;
    }
    .device-top {
      display: flex;
      justify-content: space-between;
      align-items: center;
      margin-bottom: 12px;
    }
    .device-name {
      display: flex;
      align-items: center;
      gap: 10px;
      font-weight: 600;
      font-size: 1.05rem;
    }
    .dot {
      width: 12px;
      height: 12px;
      border-radius: 50%;
      background: #64748b;
      transition: background 0.2s, box-shadow 0.2s;
    }
    .dot.on {
      background: #22c55e;
      box-shadow: 0 0 10px #22c55e;
    }
    .dot.off {
      background: #ef4444;
    }
    .badge {
      padding: 4px 12px;
      border-radius: 999px;
      font-size: 0.8rem;
      font-weight: 700;
      letter-spacing: 0.5px;
    }
    .badge.on {
      background: rgba(34, 197, 94, 0.2);
      color: #4ade80;
      border: 1px solid #22c55e;
    }
    .badge.off {
      background: rgba(239, 68, 68, 0.2);
      color: #f87171;
      border: 1px solid #ef4444;
    }
    .btn-row {
      display: grid;
      grid-template-columns: 1fr 1fr;
      gap: 10px;
    }
    button {
      border: none;
      border-radius: 10px;
      padding: 11px 14px;
      font-size: 0.95rem;
      font-weight: 600;
      cursor: pointer;
      color: #fff;
      transition: transform 0.08s, opacity 0.15s;
    }
    button:active {
      transform: scale(0.98);
    }
    button:disabled {
      opacity: 0.55;
      cursor: not-allowed;
    }
    .btn-on { background: #16a34a; }
    .btn-on:hover { background: #15803d; }
    .btn-off { background: #dc2626; }
    .btn-off:hover { background: #b91c1c; }
    .footer-note {
      margin-top: 12px;
      font-size: 0.78rem;
      color: #94a3b8;
      text-align: center;
    }
  </style>
</head>
<body>
  <div class="panel">
    <div class="header">
      <h1>ESP8266 Control</h1>
      <span id="syncBadge" class="sync-pill">Auto: 1s</span>
    </div>

    <div class="device-box">
      <div class="device-top">
        <div class="device-name">
          <span id="relayDot" class="dot"></span>
          <span>Relay (GPIO0)</span>
        </div>
        <span id="relayBadge" class="badge off">OFF</span>
      </div>
      <div class="btn-row">
        <button id="btnRelayOn" class="btn-on" onclick="sendCmd('/relay/on')">Relay ON</button>
        <button id="btnRelayOff" class="btn-off" onclick="sendCmd('/relay/off')">Relay OFF</button>
      </div>
    </div>

    <div class="device-box">
      <div class="device-top">
        <div class="device-name">
          <span id="ledDot" class="dot"></span>
          <span>Status LED (GPIO2)</span>
        </div>
        <span id="ledBadge" class="badge off">OFF</span>
      </div>
      <div class="btn-row">
        <button id="btnLedOn" class="btn-on" onclick="sendCmd('/led/on')">LED ON</button>
        <button id="btnLedOff" class="btn-off" onclick="sendCmd('/led/off')">LED OFF</button>
      </div>
    </div>

    <div class="device-box">
      <div class="device-top" style="margin-bottom: 10px;">
        <div class="device-name"><span>Both Devices</span></div>
      </div>
      <div class="btn-row">
        <button id="btnBothOn" class="btn-on" onclick="sendCmd('/on')">Both ON</button>
        <button id="btnBothOff" class="btn-off" onclick="sendCmd('/off')">Both OFF</button>
      </div>
    </div>

    <div class="footer-note" id="lastUpdate">Syncing every 1 second...</div>
  </div>

  <script>
    let busy = false;

    function applyState(data) {
      const relayOn = data.relay === 'ON';
      const ledOn = data.led === 'ON';

      const relayDot = document.getElementById('relayDot');
      const relayBadge = document.getElementById('relayBadge');
      relayDot.className = 'dot ' + (relayOn ? 'on' : 'off');
      relayBadge.className = 'badge ' + (relayOn ? 'on' : 'off');
      relayBadge.textContent = relayOn ? 'ON' : 'OFF';

      const ledDot = document.getElementById('ledDot');
      const ledBadge = document.getElementById('ledBadge');
      ledDot.className = 'dot ' + (ledOn ? 'on' : 'off');
      ledBadge.className = 'badge ' + (ledOn ? 'on' : 'off');
      ledBadge.textContent = ledOn ? 'ON' : 'OFF';

      const now = new Date().toLocaleTimeString();
      document.getElementById('lastUpdate').textContent = 'Updated at ' + now + ' (1s poll)';
    }

    function setSyncError(isErr) {
      const pill = document.getElementById('syncBadge');
      if (isErr) {
        pill.className = 'sync-pill err';
        pill.textContent = 'Offline';
      } else {
        pill.className = 'sync-pill';
        pill.textContent = 'Auto: 1s';
      }
    }

    async function fetchStatus() {
      if (busy) return;
      try {
        const res = await fetch('/status', { cache: 'no-store' });
        if (!res.ok) throw new Error('HTTP ' + res.status);
        const data = await res.json();
        applyState(data);
        setSyncError(false);
      } catch (e) {
        setSyncError(true);
      }
    }

    async function sendCmd(path) {
      busy = true;
      try {
        const res = await fetch(path, { cache: 'no-store' });
        if (!res.ok) throw new Error('HTTP ' + res.status);
        await fetchStatus();
        setSyncError(false);
      } catch (e) {
        setSyncError(true);
      } finally {
        busy = false;
      }
    }

    fetchStatus();
    setInterval(fetchStatus, 1000);
  </script>
</body>
</html>
)rawliteral";
    server.send(200, "text/html", html);
  });

  server.on("/on", []() {
    setRelayState(true);
    server.send(200, "application/json", statusJson());
  });

  server.on("/off", []() {
    setRelayState(false);
    server.send(200, "application/json", statusJson());
  });

  server.on("/relay/on", []() {
    setRelayOnlyState(true);
    server.send(200, "application/json", statusJson());
  });

  server.on("/relay/off", []() {
    setRelayOnlyState(false);
    server.send(200, "application/json", statusJson());
  });

  server.on("/led/on", []() {
    setLedState(true);
    server.send(200, "application/json", statusJson());
  });

  server.on("/led/off", []() {
    setLedState(false);
    server.send(200, "application/json", statusJson());
  });

  server.on("/status", []() {
    server.send(200, "application/json", statusJson());
  });

  server.begin();
  serverStarted = true;
  Serial.println("HTTP server ready (/, /on, /off, /relay/on, /relay/off, /led/on, /led/off, /status).");
}

void connectSavedWiFi() {
  WiFi.disconnect();
  WiFi.mode(WIFI_STA);
  WiFi.begin(savedSsid.c_str(), savedPass.c_str());
  Serial.print("Connecting to ");
  Serial.println(savedSsid);

  unsigned long startAttempt = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 15000) {
    digitalWrite(STATUS_LED, !digitalRead(STATUS_LED));
    delay(250);
    Serial.print(".");
  }
  Serial.println();

  // Restore actual configured states after boot blink animation
  setRelayOnlyState(relayIsOn);
  setLedState(ledIsOn);

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Connected! IP address: ");
    Serial.println(WiFi.localIP());
    startWebServer();
  } else {
    Serial.println("Could not connect to saved Wi-Fi. Send WIFI:SSID,PASSWORD to reconfigure.");
  }
}

void processCommand(String line) {
  line.trim();
  if (line.length() == 0) return;

  String upper = line;
  upper.toUpperCase();

  if (upper.startsWith("WIFI:")) {
    String payload = line.substring(5);
    int commaIdx = payload.indexOf(',');
    if (commaIdx <= 0) {
      Serial.println("Invalid format. Use: WIFI:YourSSID,YourPassword");
      return;
    }
    String newSsid = payload.substring(0, commaIdx);
    String newPass = payload.substring(commaIdx + 1);
    newSsid.trim();
    newPass.trim();

    if (newSsid.length() == 0) {
      Serial.println("Invalid format. Use: WIFI:YourSSID,YourPassword");
      return;
    }
    saveCredentialsAndRestart(newSsid, newPass);
  } else if (upper == "ON") {
    setRelayState(true);
    Serial.println("Relay ON | LED ON");
  } else if (upper == "OFF") {
    setRelayState(false);
    Serial.println("Relay OFF | LED OFF");
  } else if (upper == "IP") {
    if (WiFi.status() == WL_CONNECTED) {
      Serial.print("IP address: ");
      Serial.println(WiFi.localIP());
    } else {
      Serial.println("Not connected to Wi-Fi.");
    }
  } else {
    Serial.println("Commands: WIFI:SSID,PASSWORD | ON | OFF | IP");
  }
}

void handleSerialInput() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n') {
      String line = serialBuffer;
      serialBuffer = "";
      processCommand(line);
    } else if (c != '\r') {
      if (serialBuffer.length() < 120) {
        serialBuffer += c;
      }
    }
  }
}

void setup() {
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(STATUS_LED, OUTPUT);
  setRelayState(false);

  WiFi.setAutoReconnect(true);
  WiFi.persistent(false);

  EEPROM.begin(EEPROM_SIZE);
  uint8_t firstByte = EEPROM.read(SSID_ADDR);
  savedSsid = (firstByte == 0x00 || firstByte == 0xFF) ? "" : readStringFromEEPROM(SSID_ADDR);
  savedPass = readStringFromEEPROM(PASS_ADDR);

  Serial.begin(115200);
  delay(200);

  if (savedSsid.length() == 0) {
    Serial.println("No Wi-Fi saved.");
  } else {
    connectSavedWiFi();
  }
}

void loop() {
  handleSerialInput();
  if (serverStarted && WiFi.status() == WL_CONNECTED) {
    server.handleClient();
  }
}