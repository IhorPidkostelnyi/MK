#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>

const char* SSID = "Oleksandr's Board";
const char* PASSWORD = "87654321";

ESP8266WebServer webServer(80);

#define LED1_PIN 13
#define LED2_PIN 0
#define LED3_PIN 2

#define BTN_LOCAL_PIN 15
#define BTN_PARTNER_PIN 12

#define LED_INTERVAL_MS 500UL
#define DEBOUNCE_MS 50UL
#define HOLD_MS 600UL
#define DOUBLE_CLICK_MS 400UL

const int UART_COMMAND_DEC = 72;

int currentLed = 0;
bool directionForward = true;
unsigned long lastLedSwitch = 0;

bool localLastRaw = LOW;
bool localStable = LOW;
bool localLastStable = LOW;
unsigned long localLastDebounceMs = 0;

unsigned long localFirstClickMs = 0;
bool localWaitingSecondClick = false;

bool partnerLastRaw = LOW;
bool partnerStable = LOW;
bool partnerLastStable = LOW;
unsigned long partnerLastDebounceMs = 0;

unsigned long partnerHoldStartMs = 0;
bool partnerHoldStarted = false;
bool partnerHoldSent = false;

String uartBuffer = "";

void ledsOff() {
  digitalWrite(LED1_PIN, LOW);
  digitalWrite(LED2_PIN, LOW);
  digitalWrite(LED3_PIN, LOW);
}

void showLed(int idx) {
  ledsOff();

  if (idx == 0) {
    digitalWrite(LED1_PIN, HIGH);
  }

  if (idx == 1) {
    digitalWrite(LED2_PIN, HIGH);
  }

  if (idx == 2) {
    digitalWrite(LED3_PIN, HIGH);
  }
}

String ledName(int idx) {
  if (idx == 0) return "L1";
  if (idx == 1) return "L2";
  if (idx == 2) return "L3";
  return "UNKNOWN";
}

String dirName() {
  return directionForward ? "Forward" : "Backward";
}

void applyAlgorithm1() {
  directionForward = !directionForward;
  Serial.print("Algorithm 1: direction changed to ");
  Serial.println(dirName());
}

void sendToPartner() {
  Serial.println(UART_COMMAND_DEC);
  Serial.print("TX DEC ");
  Serial.println(UART_COMMAND_DEC);
}

void processReceivedLine(String line) {
  line.trim();

  if (line == String(UART_COMMAND_DEC)) {
    Serial.print("RX DEC ");
    Serial.print(UART_COMMAND_DEC);
    Serial.println(": command received");
    applyAlgorithm1();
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
    if (localWaitingSecondClick && now - localFirstClickMs <= DOUBLE_CLICK_MS) {
      applyAlgorithm1();
      localWaitingSecondClick = false;
    } else {
      localFirstClickMs = now;
      localWaitingSecondClick = true;
    }
  }

  if (localWaitingSecondClick && now - localFirstClickMs > DOUBLE_CLICK_MS) {
    localWaitingSecondClick = false;
  }

  localLastStable = localStable;
}

void processPartnerButton(unsigned long now) {
  if (partnerStable == HIGH && partnerLastStable == LOW) {
    partnerHoldStarted = true;
    partnerHoldStartMs = now;
    partnerHoldSent = false;
  }

  if (partnerStable == HIGH && partnerHoldStarted && !partnerHoldSent) {
    if (now - partnerHoldStartMs >= HOLD_MS) {
      sendToPartner();
      partnerHoldSent = true;
    }
  }

  if (partnerStable == LOW && partnerLastStable == HIGH) {
    partnerHoldStarted = false;
    partnerHoldSent = false;
  }

  partnerLastStable = partnerStable;
}

void processButtons(unsigned long now) {
  processLocalButton(now);
  processPartnerButton(now);
}

void updateLed(unsigned long now) {
  if (now - lastLedSwitch >= LED_INTERVAL_MS) {
    if (directionForward) {
      currentLed = (currentLed + 1) % 3;
    } else {
      currentLed--;

      if (currentLed < 0) {
        currentLed = 2;
      }
    }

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
    "<title>Oleksandr</title>"
    "<style>"
    "body{text-align:center;font-family:Arial}"
    ".led{display:inline-block;width:40px;height:40px;border:1px solid #000;border-radius:50%;margin:5px}"
    "</style>"
    "</head>"
    "<body>"
    "<h2>Oleksandr's Board</h2>"
    "<button onclick='localAction()'>Local action</button>"
    "<button onclick='sendAction()'>Send DEC command to partner</button>"
    "<p>Direction: <b id='direction'>-</b></p>"
    "<p>LED: <b id='led'>-</b></p>"
    "<p>UART command: <b>DEC 72</b></p>"
    "<div>"
    "<div id='l1' class='led'></div>"
    "<div id='l2' class='led'></div>"
    "<div id='l3' class='led'></div>"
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
    "document.getElementById('direction').innerText=d.direction;"
    "document.getElementById('led').innerText=d.led;"
    "document.getElementById('l1').style.background=d.led=='L1'?'red':'white';"
    "document.getElementById('l2').style.background=d.led=='L2'?'yellow':'white';"
    "document.getElementById('l3').style.background=d.led=='L3'?'blue':'white';"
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
  applyAlgorithm1();
  webServer.send(200, "text/plain", "OK");
}

void handleSend() {
  sendToPartner();
  webServer.send(200, "text/plain", "SENT DEC 72");
}

void handleStatus() {
  String json = "{";
  json += "\"direction\": \"" + dirName() + "\",";
  json += "\"led\": \"" + ledName(currentLed) + "\"";
  json += "}";
  webServer.send(200, "application/json; charset=utf-8", json);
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

void setupPins() {
  pinMode(LED1_PIN, OUTPUT);
  pinMode(LED2_PIN, OUTPUT);
  pinMode(LED3_PIN, OUTPUT);

  pinMode(BTN_LOCAL_PIN, INPUT);
  pinMode(BTN_PARTNER_PIN, INPUT);
}

void printInfoToPutty() {
  Serial.println();
  Serial.println("Oleksandr board started");
  Serial.println("UART settings: 28800 8E2");
  Serial.println("Command: H in DEC = 72");
  Serial.print("IP: ");
  Serial.println(WiFi.softAPIP());
}

void setup() {
  Serial.begin(28800, SERIAL_8E2);

  setupPins();

  showLed(currentLed);
  lastLedSwitch = millis();

  setupWiFi();
  setupWebServer();
  printInfoToPutty();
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