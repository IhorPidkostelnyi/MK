#include <Arduino.h>
#include <Wire.h>
#include <time.h>

#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <ESP8266WebServer.h>
#include <LittleFS.h>

#include <Adafruit_BMP280.h>
#include <DHT.h>
#include <U8g2lib.h>
#include <DFRobot_ENS160.h>

const char* WIFI_SSID = "iPhone";
const char* WIFI_PASSWORD = "87654321";

const char* BACKEND_URL = "http://172.20.10.4:8000/api/save";

#define DHT_PIN 14U
#define TOUCH_PIN 12U
#define SDA_PIN 4U
#define SCL_PIN 5U

#define DHT_TYPE DHT22

#define DISPLAY_UPDATE_MS 1000UL
#define SENSOR_READ_MS 2000UL
#define BACKEND_SEND_MS 5000UL
#define CSV_SAVE_MS 5000UL

#define DEBOUNCE_MS 50UL
#define SCREEN_COUNT 5U

ESP8266WebServer webServer(80);

Adafruit_BMP280 bmp;
DHT dht(DHT_PIN, DHT_TYPE);
U8G2_SSD1306_128X32_UNIVISION_F_HW_I2C display(U8G2_R0);
DFRobot_ENS160_I2C ens160(&Wire, 0x53);

bool bmpOk = false;
bool ensOk = false;

uint8_t screenMode = 0U;

unsigned long lastDisplayUpdate = 0UL;
unsigned long lastSensorRead = 0UL;
unsigned long lastBackendSend = 0UL;
unsigned long lastCsvSave = 0UL;
unsigned long lastTouchChange = 0UL;

bool lastTouchState = LOW;
bool touchState = LOW;

float dhtTemperature = 0.0;
float bmpTemperature = 0.0;
float temperature = 0.0;
float humidity = 0.0;
float pressure = 0.0;

uint8_t aqi = 0U;
uint16_t tvoc = 0U;
uint16_t eco2 = 0U;

String forecast = "Unknown";

String getDateTime() {
  time_t now = time(nullptr);
  struct tm* timeInfo = localtime(&now);

  char buffer[24];
  strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", timeInfo);

  return String(buffer);
}

void showMessage(const char* line1, const char* line2 = "") {
  display.clearBuffer();
  display.setFont(u8g2_font_6x10_tf);
  display.drawStr(0, 12, line1);
  display.drawStr(0, 26, line2);
  display.sendBuffer();
}

String makeForecast(float p) {
  if (p > 1015.0) return "Clear";
  if (p >= 1000.0) return "Stable";
  return "Rain";
}

String urlEncode(String text) {
  String encoded = "";

  for (uint16_t i = 0U; i < text.length(); i++) {
    char c = text.charAt(i);

    if (isalnum(c)) encoded += c;
    else if (c == ' ') encoded += "%20";
    else encoded += c;
  }

  return encoded;
}

void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  showMessage("Connecting WiFi");

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.print("ESP IP: ");
  Serial.println(WiFi.localIP());
}

void setupTime() {
  configTime(2 * 3600, 0, "pool.ntp.org", "time.nist.gov");
}

void readSensors() {
  float dhtTemp = dht.readTemperature();
  float hum = dht.readHumidity();

  if (!isnan(dhtTemp)) dhtTemperature = dhtTemp;
  if (!isnan(hum)) humidity = hum;

  if (bmpOk) {
    bmpTemperature = bmp.readTemperature();
    pressure = bmp.readPressure() / 100.0;
  }

  if (dhtTemperature != 0.0 && bmpTemperature != 0.0) {
    temperature = (dhtTemperature + bmpTemperature) / 2.0;
  } else if (dhtTemperature != 0.0) {
    temperature = dhtTemperature;
  } else {
    temperature = bmpTemperature;
  }

  if (ensOk) {
    aqi = ens160.getAQI();
    tvoc = ens160.getTVOC();
    eco2 = ens160.getECO2();
  }

  forecast = makeForecast(pressure);
}

String makeJson() {
  String json = "{";
  json += "\"time\":\"" + getDateTime() + "\",";
  json += "\"temperature\":" + String(temperature, 2) + ",";
  json += "\"humidity\":" + String(humidity, 2) + ",";
  json += "\"pressure\":" + String(pressure, 2) + ",";
  json += "\"aqi\":" + String(aqi) + ",";
  json += "\"tvoc\":" + String(tvoc) + ",";
  json += "\"eco2\":" + String(eco2) + ",";
  json += "\"forecast\":\"" + forecast + "\",";
  json += "\"ip\":\"" + WiFi.localIP().toString() + "\"";
  json += "}";

  return json;
}

void saveCsvLog() {
  bool exists = LittleFS.exists("/logs.csv");

  File file = LittleFS.open("/logs.csv", "a");

  if (!file) {
    Serial.println("CSV open error");
    return;
  }

  if (!exists) {
    file.println("time,temperature,humidity,pressure,aqi,tvoc,eco2,forecast");
  }

  file.print(getDateTime());
  file.print(",");
  file.print(temperature, 2);
  file.print(",");
  file.print(humidity, 2);
  file.print(",");
  file.print(pressure, 2);
  file.print(",");
  file.print(aqi);
  file.print(",");
  file.print(tvoc);
  file.print(",");
  file.print(eco2);
  file.print(",");
  file.println(forecast);

  file.close();
}

void sendToBackend() {
  if (WiFi.status() != WL_CONNECTED) return;

  WiFiClient client;
  HTTPClient http;

  String url = String(BACKEND_URL)
    + "?temperature=" + String(temperature, 2)
    + "&humidity=" + String(humidity, 2)
    + "&pressure=" + String(pressure, 2)
    + "&aqi=" + String(aqi)
    + "&tvoc=" + String(tvoc)
    + "&eco2=" + String(eco2)
    + "&forecast=" + urlEncode(forecast);

  http.begin(client, url);
  int code = http.GET();

  Serial.print("Backend HTTP: ");
  Serial.println(code);

  http.end();
}

void handleApiLatest() {
  webServer.send(200, "application/json", makeJson());
}

void handleApiLogs() {
  if (!LittleFS.exists("/logs.csv")) {
    webServer.send(200, "text/csv", "time,temperature,humidity,pressure,aqi,tvoc,eco2,forecast\n");
    return;
  }

  File file = LittleFS.open("/logs.csv", "r");
  webServer.streamFile(file, "text/csv");
  file.close();
}

void setupWebServer() {
  if (!LittleFS.begin()) {
    Serial.println("LittleFS mount failed");
    showMessage("LittleFS ERROR");
    return;
  }

  webServer.on("/api/latest", HTTP_GET, handleApiLatest);
  webServer.on("/api/logs", HTTP_GET, handleApiLogs);
  webServer.on("/logs.csv", HTTP_GET, handleApiLogs);

  webServer.serveStatic("/", LittleFS, "/index.html");
  webServer.serveStatic("/index.html", LittleFS, "/index.html");
  webServer.serveStatic("/style.css", LittleFS, "/style.css");
  webServer.serveStatic("/app.js", LittleFS, "/app.js");

  webServer.begin();
}

void checkTouch() {
  bool reading = digitalRead(TOUCH_PIN);

  if (reading != lastTouchState) {
    lastTouchChange = millis();
  }

  if ((millis() - lastTouchChange) > DEBOUNCE_MS) {
    if (reading != touchState) {
      touchState = reading;

      if (touchState == HIGH) {
        screenMode++;
        if (screenMode >= SCREEN_COUNT) screenMode = 0U;
      }
    }
  }

  lastTouchState = reading;
}

void drawClockScreen() {
  time_t now = time(nullptr);
  struct tm* timeInfo = localtime(&now);

  char timeStr[16];
  char dateStr[16];

  strftime(timeStr, sizeof(timeStr), "%H:%M:%S", timeInfo);
  strftime(dateStr, sizeof(dateStr), "%d.%m.%Y", timeInfo);

  display.setFont(u8g2_font_6x13_tf);
  display.setCursor(22, 14);
  display.print(timeStr);

  display.setFont(u8g2_font_6x10_tf);
  display.setCursor(25, 30);
  display.print(dateStr);
}

void drawMainScreen() {
  display.setFont(u8g2_font_5x8_tf);
  display.setCursor(0, 8);
  display.print("Meteo Station");

  display.setCursor(0, 18);
  display.print("Temp: ");
  display.print(temperature, 1);
  display.print(" C");

  display.setCursor(0, 28);
  display.print("Hum:");
  display.print(humidity, 0);
  display.print("% AQI:");
  display.print(aqi);
}

void drawPressureScreen() {
  display.setFont(u8g2_font_5x8_tf);
  display.setCursor(0, 8);
  display.print("Pressure");

  display.setCursor(0, 20);
  display.print(pressure, 1);
  display.print(" hPa");

  display.setCursor(0, 30);
  display.print(forecast);
}

void drawAirScreen() {
  display.setFont(u8g2_font_5x8_tf);
  display.setCursor(0, 8);
  display.print("Air Quality");

  display.setCursor(0, 18);
  display.print("AQI:");
  display.print(aqi);
  display.print(" CO2:");
  display.print(eco2);

  display.setCursor(0, 28);
  display.print("TVOC:");
  display.print(tvoc);
}

void drawSystemScreen() {
  display.setFont(u8g2_font_5x8_tf);
  display.setCursor(0, 8);
  display.print("System");

  display.setCursor(0, 18);
  display.print("WiFi OK");

  display.setCursor(0, 28);
  display.print(WiFi.localIP());
}

void drawDisplay() {
  display.clearBuffer();

  if (screenMode == 0U) drawClockScreen();
  else if (screenMode == 1U) drawMainScreen();
  else if (screenMode == 2U) drawPressureScreen();
  else if (screenMode == 3U) drawAirScreen();
  else if (screenMode == 4U) drawSystemScreen();

  display.sendBuffer();
}

void printDebug() {
  Serial.println("==========");
  Serial.print("Temperature: "); Serial.println(temperature);
  Serial.print("Humidity: "); Serial.println(humidity);
  Serial.print("Pressure: "); Serial.println(pressure);
  Serial.print("AQI: "); Serial.println(aqi);
  Serial.print("TVOC: "); Serial.println(tvoc);
  Serial.print("eCO2: "); Serial.println(eco2);
  Serial.print("Forecast: "); Serial.println(forecast);
  Serial.print("Web: http://"); Serial.println(WiFi.localIP());
}

void setup() {
  Serial.begin(115200);

  pinMode(TOUCH_PIN, INPUT);

  Wire.begin(SDA_PIN, SCL_PIN);

  display.begin();
  showMessage("Starting...");

  dht.begin();

  bmpOk = bmp.begin(0x76);
  if (!bmpOk) bmpOk = bmp.begin(0x77);

  ensOk = ens160.begin() == NO_ERR;
  if (ensOk) ens160.setPWRMode(ENS160_STANDARD_MODE);

  connectWiFi();
  setupTime();
  setupWebServer();

  readSensors();
  saveCsvLog();

  showMessage(bmpOk ? "BMP280 OK" : "BMP280 ERROR",
              ensOk ? "ENS160 OK" : "ENS160 ERROR");

  delay(2000);
}

void loop() {
  webServer.handleClient();
  checkTouch();

  if (millis() - lastSensorRead >= SENSOR_READ_MS) {
    lastSensorRead = millis();
    readSensors();
    printDebug();
  }

  if (millis() - lastDisplayUpdate >= DISPLAY_UPDATE_MS) {
    lastDisplayUpdate = millis();
    drawDisplay();
  }

  if (millis() - lastCsvSave >= CSV_SAVE_MS) {
    lastCsvSave = millis();
    saveCsvLog();
  }

  if (millis() - lastBackendSend >= BACKEND_SEND_MS) {
    lastBackendSend = millis();
    sendToBackend();
  }
}