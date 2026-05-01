#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>

const char* SSID = "Ihor's_board";
const char* PASSWORD = "87654321";

ESP8266WebServer webServer(80);

#define LED1_PIN 0
#define LED2_PIN 2
#define LED3_PIN 12

#define BTN_LOCAL_PIN 14
#define BTN_PARTNER_PIN 15

#define LED_INTERVAL_MS 600UL
#define DEBOUNCE_MS 50UL
#define HOLD_MS 600UL
#define DOUBLE_CLICK_MS 400UL

const int UART_SEND_DEC = 72;
const int UART_EXPECTED_DEC = 73;

int currentLed = 0;
bool stopped = false;
unsigned long lastLedSwitch = 0;

bool localLastRaw = LOW;
bool localStable = LOW;
bool localLastStable = LOW;
unsigned long localLastDebounceMs = 0;

unsigned long localHoldStartMs = 0;
bool localHoldStarted = false;
bool localHoldSent = false;

bool partnerLastRaw = LOW;
bool partnerStable = LOW;
bool partnerLastStable = LOW;
unsigned long partnerLastDebounceMs = 0;

unsigned long partnerLastClickMs = 0;
bool partnerWaitingForDoubleClick = false;

String uartBuffer = "";

bool isStopped() {
  return stopped;
}

void toggleStopped() {
  stopped = !stopped;
}

String ledName(int idx) {
  if (idx == 0) return "YELLOW";
  if (idx == 1) return "BLUE";
  if (idx == 2) return "RED";
  return "UNKNOWN";
}

void ledsOff() {
  digitalWrite(LED1_PIN, LOW);
  digitalWrite(LED2_PIN, HIGH);
  digitalWrite(LED3_PIN, LOW);
}

void showLed(int idx) {
  ledsOff();

  if (idx == 0) {
    digitalWrite(LED1_PIN, HIGH);
  }

  if (idx == 1) {
    digitalWrite(LED2_PIN, LOW);
  }

  if (idx == 2) {
    digitalWrite(LED3_PIN, HIGH);
  }
}

void sendToPartner() {
  Serial.print("TX ");
  Serial.println(UART_SEND_DEC);
  Serial.println(UART_SEND_DEC);
}

void processReceivedLine(String line) {
  line.trim();

  if (line == String(UART_EXPECTED_DEC)) {
    toggleStopped();
    Serial.print("RX ");
    Serial.println(UART_EXPECTED_DEC);
  }
}

void processUART() {
  while (Serial.available()) {
    char c = Serial.read();

    if (c == '\n' || c == '\r') {
      if (uartBuffer.length() > 0) {
        processReceivedLine(uartBuffer);
        uartBuffer = "";
      }
    } else {
      if (uartBuffer.length() < 32) {
        uartBuffer += c;
      } else {
        uartBuffer = "";
      }
    }

    yield();
    ESP.wdtFeed();
  }
}

void readDebouncedButton(int pin, bool &lastRaw, bool &stable, unsigned long &lastDebounceMs, unsigned long now) {
  bool raw = digitalRead(pin);

  if (raw != lastRaw) {
    lastDebounceMs = now;
  }

  lastRaw = raw;

  if (now - lastDebounceMs > DEBOUNCE_MS) {
    stable = raw;
  }
}

void readButtons(unsigned long now) {
  readDebouncedButton(BTN_LOCAL_PIN, localLastRaw, localStable, localLastDebounceMs, now);
  readDebouncedButton(BTN_PARTNER_PIN, partnerLastRaw, partnerStable, partnerLastDebounceMs, now);
}

void processLocalButton(unsigned long now) {
  if (localStable == HIGH && localLastStable == LOW) {
    localHoldStarted = true;
    localHoldStartMs = now;
    localHoldSent = false;
  }

  if (localStable == HIGH && localHoldStarted && !localHoldSent) {
    if (now - localHoldStartMs >= HOLD_MS) {
      toggleStopped();
      localHoldSent = true;
    }
  }

  if (localStable == LOW && localLastStable == HIGH) {
    localHoldStarted = false;
    localHoldSent = false;
  }

  localLastStable = localStable;
}

void processPartnerButton(unsigned long now) {
  if (partnerStable == HIGH && partnerLastStable == LOW) {
    if (partnerWaitingForDoubleClick && now - partnerLastClickMs <= DOUBLE_CLICK_MS) {
      sendToPartner();
      partnerWaitingForDoubleClick = false;
    } else {
      partnerWaitingForDoubleClick = true;
      partnerLastClickMs = now;
    }
  }

  if (partnerWaitingForDoubleClick && now - partnerLastClickMs > DOUBLE_CLICK_MS) {
    partnerWaitingForDoubleClick = false;
  }

  partnerLastStable = partnerStable;
}

void processButtons(unsigned long now) {
  processLocalButton(now);
  processPartnerButton(now);
}

void updateLed(unsigned long now) {
  if (!isStopped() && now - lastLedSwitch >= LED_INTERVAL_MS) {
    currentLed = (currentLed + 1) % 3;
    showLed(currentLed);
    lastLedSwitch = now;
  }
}

void handleRoot() {
  String html =
    "<!DOCTYPE html>"
    "<html>"
    "<head>"
    "<meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width, initial-scale=1'>"
    "<title>Ihor</title>"
    "<style>"
    "body{text-align:center;font-family:Arial}"
    ".led{display:inline-block;width:40px;height:40px;border:1px solid #000;border-radius:50%;margin:5px}"
    "</style>"
    "</head>"
    "<body>"
    "<h2>Ihor board</h2>"
    "<button onclick='localAction()'>Local action</button>"
    "<button onclick='sendAction()'>Send H DEC 72</button>"
    "<p>Status: <b id='status'>-</b></p>"
    "<div>"
    "<div id='red' class='led'></div>"
    "<div id='yellow' class='led'></div>"
    "<div id='blue' class='led'></div>"
    "</div>"
    "<script>"
    "let pending=false;"
    "function updateStatus(){"
    "if(pending)return;"
    "pending=true;"
    "fetch('/status')"
    ".then(r=>r.json())"
    ".then(d=>{"
    "pending=false;"
    "document.getElementById('status').innerText=d.stopped?'Stopped':'Running';"
    "document.getElementById('red').style.background=d.led=='RED'?'red':'white';"
    "document.getElementById('yellow').style.background=d.led=='YELLOW'?'yellow':'white';"
    "document.getElementById('blue').style.background=d.led=='BLUE'?'blue':'white';"
    "})"
    ".catch(()=>{pending=false;});"
    "}"
    "function localAction(){fetch('/local').then(()=>updateStatus());}"
    "function sendAction(){fetch('/send').then(()=>updateStatus());}"
    "setInterval(updateStatus,100);"
    "updateStatus();"
    "</script>"
    "</body>"
    "</html>";

  webServer.send(200, "text/html; charset=utf-8", html);
}

void handleLocal() {
  toggleStopped();
  webServer.send(200, "text/plain", "OK");
}

void handleSend() {
  sendToPartner();
  webServer.send(200, "text/plain", "TX 72");
}

void handleStatus() {
  String json = "{";
  json += "\"stopped\": " + String(isStopped() ? "true" : "false") + ",";
  json += "\"led\": \"" + ledName(currentLed) + "\"";
  json += "}";
  webServer.send(200, "application/json; charset=utf-8", json);
}

void setupPins() {
  pinMode(LED1_PIN, OUTPUT);
  pinMode(LED2_PIN, OUTPUT);
  pinMode(LED3_PIN, OUTPUT);
  pinMode(BTN_LOCAL_PIN, INPUT);
  pinMode(BTN_PARTNER_PIN, INPUT);
}

void setupWiFi() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(SSID, PASSWORD);
}

void setupWebServer() {
  webServer.on("/", handleRoot);
  webServer.on("/local", handleLocal);
  webServer.on("/send", handleSend);
  webServer.on("/status", handleStatus);
  webServer.begin();
}

void setup() {
  Serial.begin(28800, SERIAL_8E2);

  setupPins();
  showLed(currentLed);
  lastLedSwitch = millis();

  setupWiFi();
  setupWebServer();

  Serial.print("IP: ");
  Serial.println(WiFi.softAPIP());
}

void loop() {
  webServer.handleClient();

  unsigned long now = millis();

  readButtons(now);
  processButtons(now);
  processUART();
  updateLed(now);

  yield();
  ESP.wdtFeed();
}