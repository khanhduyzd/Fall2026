#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <WiFiClientSecure.h>
#include <ESP8266HTTPClient.h>
#include <Wire.h>
#include <U8g2lib.h>
#include "HX711.h"

// ---------- Wi-Fi settings ----------
const char* WIFI_SSID = "??????????";
const char* WIFI_PASSWORD = "????????";

// Purpose: PHP endpoint that receives events and saves them in FeedingEvents.
const char* SERVER_URL =
  "https://seagreen-fox-591983.hostingersite.com/petfeeder/save_event.php";

// ---------- Pin assignments ----------
#define HX711_DT          D5
#define HX711_SCK         D6
#define IR_PIN            D7
#define REFILL_BUTTON     D3
#define RED_LED           D8

// ---------- Scale settings ----------
#define CALIBRATION_FACTOR 348.0
#define ZERO_DEADBAND_G    5.0
#define MIN_CONSUMED_G     1.0

// Empty-bowl hysteresis prevents LED flickering.
#define EMPTY_ON_LIMIT_G   10.0
#define EMPTY_OFF_LIMIT_G  15.0

// ---------- Timing ----------
const unsigned long SENSOR_INTERVAL_MS = 500;
const unsigned long SESSION_END_DELAY_MS = 5000;
const unsigned long SESSION_LOCKOUT_MS = 2000;
const unsigned long BUTTON_DEBOUNCE_MS = 50;
const unsigned long WIFI_RETRY_INTERVAL_MS = 10000;

// Refill detection settings.
const float REFILL_MIN_CHANGE_G = 1.0;
const float REFILL_STABILITY_TOLERANCE_G = 0.5;
const int REFILL_REQUIRED_STABLE_READINGS = 3;

HX711 scale;
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(
  U8G2_R0,
  U8X8_PIN_NONE
);

// ---------- System state ----------
bool bowlEmpty = true;
bool eatingSession = false;
bool firstReading = true;
bool refillStage = false;
float refillBaselineWeight = 0.0;
float refillCandidateWeight = 0.0;
int refillStableReadings = 0;

float latestWeight = 0.0;
float sessionStartWeight = 0.0;
float lowestSessionWeight = 0.0;

unsigned long sessionStartTime = 0;
unsigned long lastPetDetectedTime = 0;
unsigned long lastSessionEndTime = 0;
unsigned long lastSensorReadTime = 0;
unsigned long lastWiFiRetryTime = 0;

bool lastButtonReading = HIGH;
bool stableButtonState = HIGH;
unsigned long lastDebounceTime = 0;

String temporaryMessage = "";
unsigned long temporaryMessageUntil = 0;
String lastOperation = "NO FOOD";

// Forward declaration because sendRecord() is defined later in this file.
bool sendRecord(long durationSeconds, float amountGrams, int code);

// ---------- OLED ----------
void drawCentered(const char* text, int y) {
  int width = oled.getStrWidth(text);
  oled.drawStr((128 - width) / 2, y, text);
}

void showMessage(const char* line1, const char* line2) {
  oled.clearBuffer();
  oled.setFont(u8g2_font_7x14B_tf);
  drawCentered(line1, 27);
  drawCentered(line2, 52);
  oled.sendBuffer();
}

void showTemporaryMessage() {
  oled.clearBuffer();
  oled.setFont(u8g2_font_ncenB14_tr);
  drawCentered(temporaryMessage.c_str(), 38);
  oled.sendBuffer();
}

void updateOLED() {
  oled.clearBuffer();
  oled.setFont(u8g2_font_ncenB14_tr);

  // Refill mode remains on the screen while waiting for stable new food.
  if (refillStage) {
    drawCentered("REFILL", 38);
    oled.sendBuffer();
    return;
  }

  // ATE is shown temporarily, then the display returns to weight.
  if (millis() < temporaryMessageUntil) {
    showTemporaryMessage();
    return;
  }

  // At zero grams, show NO FOOD instead of 0.0 g.
  if (latestWeight <= ZERO_DEADBAND_G) {
    drawCentered("NO FOOD", 38);
  } else {
    char weightText[20];
    snprintf(weightText, sizeof(weightText), "%.1f g", latestWeight);
    drawCentered(weightText, 38);
  }

  oled.sendBuffer();
}

void setTemporaryMessage(const String& message) {
  temporaryMessage = message;
  temporaryMessageUntil = millis() + 3000;
}

// ---------- HX711 ----------
float readWeight() {
  if (!scale.wait_ready_timeout(1000)) {
    Serial.println("HX711 not responding.");
    return latestWeight;
  }

  // This is the calibrated interface that was tested successfully:
  // HX711.begin(D5, D6), set_scale(348.0), tare(), get_units(15).
  float weight = scale.get_units(15);

  if (weight < 0) {
    weight = 0;
  }

  if (weight < ZERO_DEADBAND_G) {
    weight = 0;
  }

  return weight;
}

// ---------- Sensors ----------
bool readPresence() {
  // This IR module normally outputs LOW when an object is detected.
  return digitalRead(IR_PIN) == LOW;
}

// ---------- Empty-bowl LED ----------
void checkWarningLED(float weight) {
  if (bowlEmpty && weight >= EMPTY_OFF_LIMIT_G) {
    bowlEmpty = false;
  }

  if (!bowlEmpty && weight <= EMPTY_ON_LIMIT_G) {
    bowlEmpty = true;
  }

  // External LED wiring: D8 -> resistor -> LED anode; LED cathode -> GND.
  digitalWrite(RED_LED, bowlEmpty ? HIGH : LOW);
}

// ---------- Wi-Fi ----------
void checkWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    return;
  }

  if (millis() - lastWiFiRetryTime >= WIFI_RETRY_INTERVAL_MS) {
    lastWiFiRetryTime = millis();
    Serial.println("Wi-Fi disconnected. Reconnecting...");
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }
}

// ---------- Database transmission ----------
bool sendRecord(long durationSeconds, float amountGrams, int code) {
  checkWiFi();

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Event not sent because Wi-Fi is disconnected.");
    return false;
  }

  WiFiClientSecure client;
  client.setInsecure(); // Suitable for this school prototype.

  HTTPClient http;
  if (!http.begin(client, SERVER_URL)) {
    Serial.println("Could not connect to PHP server.");
    return false;
  }

  http.addHeader("Content-Type", "application/json");

  String json = "{";
  json += "\"duration_s\":" + String(durationSeconds);
  json += ",\"ate_g\":" + String(amountGrams, 2);
  json += ",\"code\":" + String(code);
  json += "}";

  Serial.println("Sending event:");
  Serial.println(json);

  int responseCode = http.POST(json);
  String response = http.getString();

  Serial.print("HTTP response code: ");
  Serial.println(responseCode);
  Serial.println("Server response:");
  Serial.println(response);

  http.end();
  return responseCode == 200;
}

// ---------- Refill button ----------
void handleRefill() {
  bool reading = digitalRead(REFILL_BUTTON);

  if (reading != lastButtonReading) {
    lastDebounceTime = millis();
  }

  if (millis() - lastDebounceTime > BUTTON_DEBOUNCE_MS) {
    if (reading != stableButtonState) {
      stableButtonState = reading;

      if (stableButtonState == LOW) {
        Serial.println("REFILL button pressed.");

        // One button press enters refill mode. The event is not sent yet.
        // The program waits until the new weight is stable.
        refillStage = true;
        refillBaselineWeight = latestWeight;
        refillCandidateWeight = latestWeight;
        refillStableReadings = 0;
        eatingSession = false;
      }
    }
  }

  lastButtonReading = reading;
}

void processRefillStage(float weight) {
  if (!refillStage) {
    return;
  }

  // Food must increase the measured weight before it can be accepted.
  if (weight < refillBaselineWeight + REFILL_MIN_CHANGE_G) {
    refillStableReadings = 0;
    refillCandidateWeight = weight;
    return;
  }

  // Require several consecutive readings close to one another.
  if (abs(weight - refillCandidateWeight) <= REFILL_STABILITY_TOLERANCE_G) {
    refillStableReadings++;
  } else {
    refillStableReadings = 1;
    refillCandidateWeight = weight;
  }

  if (refillStableReadings >= REFILL_REQUIRED_STABLE_READINGS) {
    // Assignment format: <-1, newly loaded food weight, -1>
    bool saved = sendRecord(-1, weight, -1);

    Serial.print("Stable refill weight sent: ");
    Serial.print(weight, 2);
    Serial.println(" g");

    refillStage = false;
    refillStableReadings = 0;

    if (!saved) {
      Serial.println("Refill event could not be saved.");
    }
  }
}

// ---------- Eating-session detection ----------
void detectEatingSession(float weight, bool petPresent) {
  if (petPresent) {
    lastPetDetectedTime = millis();

    if (!eatingSession &&
        millis() - lastSessionEndTime >= SESSION_LOCKOUT_MS) {
      eatingSession = true;
      sessionStartTime = millis();
      sessionStartWeight = weight;
      lowestSessionWeight = weight;

      Serial.println("Eating session started.");
      Serial.print("Starting weight: ");
      Serial.println(sessionStartWeight, 2);
    }

    if (eatingSession && weight < lowestSessionWeight) {
      lowestSessionWeight = weight;
    }
  }

  if (eatingSession &&
      millis() - lastPetDetectedTime >= SESSION_END_DELAY_MS) {
    eatingSession = false;
    lastSessionEndTime = millis();

    unsigned long durationSeconds =
      (lastPetDetectedTime - sessionStartTime) / 1000;

    float consumed = sessionStartWeight - lowestSessionWeight;
    if (consumed < 0) {
      consumed = 0;
    }

    Serial.println("Eating session ended.");
    Serial.print("Duration: ");
    Serial.print(durationSeconds);
    Serial.println(" seconds");
    Serial.print("Food consumed: ");
    Serial.print(consumed, 2);
    Serial.println(" g");

    if (consumed >= MIN_CONSUMED_G) {
      // Assignment format: <duration, consumed food, +1>
      bool saved = sendRecord(durationSeconds, consumed, 1);
      if (saved) {
        lastOperation = "ATE " + String(consumed, 1) + " g";
        setTemporaryMessage(lastOperation);
      }
    } else {
      // No database event is transmitted. The OLED remains limited to the
      // required REFILL, ATE amount, or NO FOOD messages.
    }
  }
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(IR_PIN, INPUT);
  pinMode(REFILL_BUTTON, INPUT_PULLUP);
  pinMode(RED_LED, OUTPUT);
  digitalWrite(RED_LED, LOW);

  Wire.begin(D2, D1);
  oled.begin();
  showMessage("SMART PET", "STARTING");

  scale.begin(HX711_DT, HX711_SCK);
  scale.set_scale(CALIBRATION_FACTOR);

  if (!scale.wait_ready_timeout(3000)) {
    Serial.println("HX711 not responding.");
    showMessage("HX711 ERROR", "CHECK WIRING");
  } else {
    Serial.println("HX711 ready.");
    showMessage("REMOVE FOOD", "TARING");
    delay(3000);
    scale.tare();
    Serial.println("Tare complete.");
  }

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to Wi-Fi");

  unsigned long wifiStart = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - wifiStart < 20000) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("Wi-Fi connected.");
    Serial.print("ESP8266 IP address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("Wi-Fi connection timed out. The system will retry.");
  }

  showMessage("SYSTEM READY", "");
  delay(1000);
}

// ---------- Main loop ----------
void loop() {
  checkWiFi();
  handleRefill();

  if (millis() - lastSensorReadTime >= SENSOR_INTERVAL_MS) {
    lastSensorReadTime = millis();

    latestWeight = readWeight();
    bool petPresent = readPresence();

    checkWarningLED(latestWeight);
    processRefillStage(latestWeight);

    if (!refillStage) {
      detectEatingSession(latestWeight, petPresent);
    }

    updateOLED();

    Serial.print("Weight: ");
    Serial.print(latestWeight, 2);
    Serial.print(" g | Pet: ");
    Serial.print(petPresent ? "Present" : "Absent");
    Serial.print(" | Empty: ");
    Serial.println(bowlEmpty ? "YES" : "NO");
  }
}
