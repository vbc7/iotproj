// ESP32: DHT11 + Soil Moisture + MQ5 -> HTTPS POST (JSON) to cloud backend
// Library needed: "DHT sensor library" + "Adafruit Unified Sensor" (Adafruit)
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include "DHT.h"

// ---------- CONFIG ----------
const char* WIFI_SSID = "YOUR_WIFI";
const char* WIFI_PASS = "YOUR_PASSWORD";
const char* SERVER_URL = "https://YOUR-APP.onrender.com/api/readings";
const char* API_KEY    = "your-secret-key";   // same as API_KEY on Render
const char* DEVICE_ID  = "esp32-01";

#define DHT_PIN    4
#define SOIL_PIN   34   // ADC1
#define MQ5_PIN    35   // ADC1 (use 5V->3.3V voltage divider on AO!)
#define BUZZER_PIN 26

const int SOIL_DRY = 3200;   // raw ADC in air/dry soil  (calibrate)
const int SOIL_WET = 1300;   // raw ADC in water         (calibrate)
const int GAS_ALARM_RAW = 2000; // local buzzer threshold (calibrate after warm-up)

const unsigned long SEND_INTERVAL_MS = 15000;
const int SAMPLES = 10;
// ----------------------------

DHT dht(DHT_PIN, DHT11);
unsigned long lastSend = 0;

int readAvg(int pin) {
  long sum = 0;
  for (int i = 0; i < SAMPLES; i++) { sum += analogRead(pin); delay(10); }
  return sum / SAMPLES;
}

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  Serial.print("Connecting WiFi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  unsigned long t = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t < 15000) { delay(500); Serial.print("."); }
  Serial.println(WiFi.status() == WL_CONNECTED ? "\nConnected: " + WiFi.localIP().toString() : "\nFailed");
}

void setup() {
  Serial.begin(115200);
  pinMode(BUZZER_PIN, OUTPUT);
  analogReadResolution(12);
  dht.begin();
  connectWiFi();
  Serial.println("MQ5 warming up (30s)...");
  delay(30000);
}

void loop() {
  // local gas alarm runs continuously
  int gasRaw = readAvg(MQ5_PIN);
  digitalWrite(BUZZER_PIN, gasRaw > GAS_ALARM_RAW ? HIGH : LOW);

  if (millis() - lastSend >= SEND_INTERVAL_MS) {
    lastSend = millis();

    float t = dht.readTemperature();
    float h = dht.readHumidity();
    int soilRaw = readAvg(SOIL_PIN);
    int soilPct = constrain(map(soilRaw, SOIL_DRY, SOIL_WET, 0, 100), 0, 100);

    if (isnan(t) || isnan(h)) { Serial.println("DHT read failed"); return; }

    String json = "{\"deviceId\":\"" + String(DEVICE_ID) + "\"," +
                  "\"temperature\":" + String(t, 1) + "," +
                  "\"humidity\":" + String(h, 1) + "," +
                  "\"soilMoisture\":" + String(soilPct) + "," +
                  "\"gasRaw\":" + String(gasRaw) + "}";
    Serial.println(json);

    connectWiFi();
    if (WiFi.status() == WL_CONNECTED) {
      WiFiClientSecure client;
      client.setInsecure();          // skips certificate check; fine for a project
      HTTPClient http;
      http.setTimeout(15000);        // free tier can be slow to wake up
      http.begin(client, SERVER_URL);
      http.addHeader("Content-Type", "application/json");
      http.addHeader("x-api-key", API_KEY);
      int code = http.POST(json);
      Serial.printf("HTTP %d\n", code);
      http.end();
    }
  }
  delay(200);
}
