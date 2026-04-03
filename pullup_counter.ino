#include <WiFi.h>
#include <HTTPClient.h>
#include "secrets.h" 

// ================= CONFIG =================

#define PROX_PIN 13
#define LED_PIN 12

// Sensor timing
const unsigned long TOP_HOLD_MS = 200;
const unsigned long BOTTOM_HOLD_MS = 400;
const unsigned long STARTUP_IGNORE_MS = 1500;

// Set completion rule
const unsigned long SET_COMPLETE_IDLE_MS = 10000;

// API
const char* LOG_URL = "http://192.168.1.208:8003/api/logs";

// Use secrets (no hardcoded credentials)
const char* WIFI_SSID = SECRET_WIFI_SSID;
const char* WIFI_PASSWORD = SECRET_WIFI_PASSWORD;


// ================= STATE =================

enum RepState {
  READY_FOR_REP,
  TOP_PENDING,
  LOCKED_AT_TOP,
  BOTTOM_PENDING
};

RepState state = READY_FOR_REP;

unsigned long stateStartTime = 0;
unsigned long triggerStartTime = 0;
unsigned long untriggerStartTime = 0;

int repCount = 0;

// Per-set tracking
int currentSetReps = 0;
unsigned long lastRepTime = 0;
bool setInProgress = false;
bool setSent = false;


// ================= HELPERS =================

bool isSensorTriggered() {
  return digitalRead(PROX_PIN) == LOW; // active LOW
}

void setState(RepState newState) {
  state = newState;
  stateStartTime = millis();

  switch (state) {
    case READY_FOR_REP: Serial.println("[STATE] READY_FOR_REP"); break;
    case TOP_PENDING: Serial.println("[STATE] TOP_PENDING"); break;
    case LOCKED_AT_TOP: Serial.println("[STATE] LOCKED_AT_TOP"); break;
    case BOTTOM_PENDING: Serial.println("[STATE] BOTTOM_PENDING"); break;
  }
}

void blinkLed(unsigned long durationMs = 50) {
  digitalWrite(LED_PIN, HIGH);
  delay(durationMs);
  digitalWrite(LED_PIN, LOW);
}

void connectToWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.print("Connecting to WiFi");
  unsigned long start = millis();

  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("WiFi connected. IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("WiFi connection failed");
  }
}

bool sendSetLog(int reps) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[POST] WiFi not connected, attempting reconnect");
    connectToWiFi();
  }

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[POST] Failed: no WiFi");
    return false;
  }

  HTTPClient http;
  http.begin(LOG_URL);
  http.addHeader("Content-Type", "application/json");

  String body = "{\"exercise_slug\":\"pullups\",\"reps\":";
  body += String(reps);
  body += "}";

  Serial.print("[POST] Sending body: ");
  Serial.println(body);

  int httpCode = http.POST(body);
  String response = http.getString();

  Serial.print("[POST] HTTP code: ");
  Serial.println(httpCode);

  if (response.length() > 0) {
    Serial.print("[POST] Response: ");
    Serial.println(response);
  }

  http.end();

  return httpCode >= 200 && httpCode < 300;
}

void onRepCounted() {
  repCount++;
  currentSetReps++;
  lastRepTime = millis();
  setInProgress = true;
  setSent = false;

  Serial.print("REP COUNTED: total=");
  Serial.print(repCount);
  Serial.print(" set=");
  Serial.println(currentSetReps);

  blinkLed(50);
}

void maybeCompleteSet() {
  if (!setInProgress || currentSetReps <= 0) return;

  unsigned long now = millis();

  if (now - lastRepTime < SET_COMPLETE_IDLE_MS) return;
  if (setSent) return;

  Serial.print("[SET] Completed with reps=");
  Serial.println(currentSetReps);

  bool success = sendSetLog(currentSetReps);

  if (success) {
    Serial.println("[SET] Log sent successfully");
    setSent = true;
    currentSetReps = 0;
    setInProgress = false;
  } else {
    Serial.println("[SET] Log send failed, will retry");
  }
}


// ================= SETUP =================

void setup() {
  Serial.begin(115200);

  pinMode(PROX_PIN, INPUT);
  pinMode(LED_PIN, OUTPUT);

  Serial.println("Pullup Rep Counter Initialized");

  connectToWiFi();

  delay(500);
  setState(READY_FOR_REP);
}


// ================= LOOP =================

void loop() {
  unsigned long now = millis();

  if (WiFi.status() != WL_CONNECTED) {
    static unsigned long lastReconnectAttempt = 0;
    if (now - lastReconnectAttempt > 10000) {
      lastReconnectAttempt = now;
      connectToWiFi();
    }
  }

  if (now < STARTUP_IGNORE_MS) return;

  bool triggered = isSensorTriggered();

  switch (state) {
    case READY_FOR_REP:
      if (triggered) {
        triggerStartTime = now;
        setState(TOP_PENDING);
      }
      break;

    case TOP_PENDING:
      if (!triggered) {
        setState(READY_FOR_REP);
      } else if (now - triggerStartTime >= TOP_HOLD_MS) {
        onRepCounted();
        setState(LOCKED_AT_TOP);
      }
      break;

    case LOCKED_AT_TOP:
      if (!triggered) {
        untriggerStartTime = now;
        setState(BOTTOM_PENDING);
      }
      break;

    case BOTTOM_PENDING:
      if (triggered) {
        setState(LOCKED_AT_TOP);
      } else if (now - untriggerStartTime >= BOTTOM_HOLD_MS) {
        setState(READY_FOR_REP);
      }
      break;
  }

  maybeCompleteSet();
}