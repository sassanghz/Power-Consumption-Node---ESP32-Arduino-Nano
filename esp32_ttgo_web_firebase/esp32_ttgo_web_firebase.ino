/******************************************************
   TTGO ESP32: WiFi + Firebase + LED + UART bridge
******************************************************/

#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// ----------- USER CONFIG -----------

// WiFi credentials
const char* WIFI_SSID     = "iPhone";
const char* WIFI_PASSWORD = "bingoooo";

// Firebase Realtime Database URL
const char* FIREBASE_HOST = "https://soen422-power-node-default-rtdb.firebaseio.com";

// Node ID in the database
const char* NODE_PATH = "/nodes/powerNode1";  // base path

bool cloudOverride = true; // false will go into auto mode

// LED pin on TTGO 
const int LED_GREEN = 2;// on   
const int LED_RED = 4;// off

// Nano is connected to Serial2 
const int NANO_RX_PIN = 16; // ESP32 RX from Nano TX
const int NANO_TX_PIN = 17; // ESP32 TX to Nano RX 

unsigned long lastLedPoll = 0;
const unsigned long LED_POLL_INTERVAL = 1000; // ms

// ----------- HELPERS -----------

void connectWiFi() {
  Serial.println("Connecting to WiFi...");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected. IP: " + WiFi.localIP().toString());
}

// POST or PATCH JSON to Firebase at a given path
bool firebasePatch(const String& path, const String& jsonPayload) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi not connected.");
    return false;
  }

  HTTPClient http;
  String url = String(FIREBASE_HOST) + path;
  http.begin(url);
  http.addHeader("Content-Type", "application/json");

  int httpCode = http.PATCH(jsonPayload);
  if (httpCode > 0) {
    Serial.print("PATCH ");
    Serial.print(path);
    Serial.print(" -> HTTP ");
    Serial.println(httpCode);
  } else {
    Serial.print("HTTP error: ");
    Serial.println(http.errorToString(httpCode));
  }

  http.end();
  return (httpCode >= 200 && httpCode < 300);
}

// GET from Firebase path, returns response as String
String firebaseGet(const String& path) {
  String payload = "";
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi not connected.");
    return payload;
  }

  HTTPClient http;
  String url = String(FIREBASE_HOST) + path;
  http.begin(url);

  int httpCode = http.GET();
  if (httpCode > 0) {
    payload = http.getString();
    Serial.print("GET ");
    Serial.print(path);
    Serial.print(" -> HTTP ");
    Serial.println(httpCode);
  } else {
    Serial.print("HTTP error: ");
    Serial.println(http.errorToString(httpCode));
  }

  http.end();
  return payload;
}

// Write LED state back to Firebase
void updateLedState(bool on) {
  StaticJsonDocument<64> doc;
  doc["led_state"] = on ? "ON" : "OFF";
  String json;
  serializeJson(doc, json);

  firebasePatch(String(NODE_PATH) + ".json", json);
}

// Poll Firebase for led_cmd ("ON" / "OFF")
void pollLedCommand() {
  String payload = firebaseGet(String(NODE_PATH) + "/led_cmd.json");
  if (payload.length() == 0) return;

  payload.trim();
  payload.replace("\"", "");

  if (payload == "ON") {
    cloudOverride = true;
    digitalWrite(LED_GREEN, HIGH);
    digitalWrite(LED_RED, LOW);
    updateLedState(true);
  }
  else if (payload == "OFF") {
    cloudOverride = true;
    digitalWrite(LED_GREEN, LOW);
    digitalWrite(LED_RED, HIGH);
    updateLedState(false);
  }
  else if (payload == "AUTO") {
    Serial.println("AUTO mode enabled.");
    cloudOverride = false;
  }
}

void setup() {
  Serial.begin(115200); // baud rate
  delay(1000);

  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_RED, OUTPUT);
  digitalWrite(LED_GREEN, LOW);
  digitalWrite(LED_RED, HIGH);

  // Serial2 for Nano communication
  Serial2.begin(115200, SERIAL_8N1, NANO_RX_PIN, NANO_TX_PIN);
  connectWiFi();

  // TO FIREBASE
  updateLedState(false);
}

void loop() {
  // 1) Read JSON lines from Nano over Serial2
  if (Serial2.available()) {
    String line = Serial2.readStringUntil('\n');
    line.trim();
    if (line.length() > 0) {
      Serial.print("From Nano: ");
      Serial.println(line);

      // Try to parse JSON
      StaticJsonDocument<256> doc;
      DeserializationError err = deserializeJson(doc, line);
      if (!err) {
        float irms  = doc["irms"]  | 0.0;
        float power = doc["power"] | 0.0;

        // Build Firebase JSON
        StaticJsonDocument<256> out;
        out["irms"] = irms;
        out["power"] = power;
        out["timestamp_ms"] = millis();

        String json;
        serializeJson(out, json);

        // PATCH /nodes/powerNode1
        firebasePatch(String(NODE_PATH) + ".json", json);
      } else {
        Serial.print("JSON parse error: ");
        Serial.println(err.c_str());
      }      
    }
  }
  // ===== ACTIVE LED LOGIC =====
  if (!cloudOverride) {

    float currentIrms = 0.0;

    // Read Irms directly from Firebase (or you can store locally)
    String irmsPayload = firebaseGet(String(NODE_PATH) + "/irms.json");
    if (irmsPayload.length() > 0) {
      currentIrms = irmsPayload.toFloat();
    }

    const float THRESHOLD = 0.5; // A

    if (currentIrms > THRESHOLD) {
      // Blink green = active load
      static unsigned long lastBlink = 0;
      if (millis() - lastBlink > 250) {  // blink every 250ms
        lastBlink = millis();
        digitalWrite(LED_GREEN, !digitalRead(LED_GREEN));
        digitalWrite(LED_RED, LOW);
      }
    } else {
      // Idle load = red ON, green OFF
      digitalWrite(LED_GREEN, LOW);
      digitalWrite(LED_RED, HIGH);
    }
  }

  // 2) Poll Firebase for LED command
  unsigned long now = millis();
  if (now - lastLedPoll >= LED_POLL_INTERVAL) {
    lastLedPoll = now;
    pollLedCommand();
  }
}
