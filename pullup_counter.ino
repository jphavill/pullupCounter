#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoOTA.h>
#include "secrets.h" 

// ================= CONFIG =================

#define PROX_PIN 13

// Sensor timing
const unsigned long TOP_HOLD_MS = 200;
const unsigned long BOTTOM_HOLD_MS = 400;
const unsigned long STARTUP_IGNORE_MS = 2000;

// Set completion rule
const unsigned long SET_COMPLETE_IDLE_MS = 10000;

// API
const char* LOG_URL = "http://192.168.1.208:8003/api/logs";

// Use secrets (no hardcoded credentials)
const char* WIFI_SSID = SECRET_WIFI_SSID;
const char* WIFI_PASSWORD = SECRET_WIFI_PASSWORD;
const char* OTA_HOSTNAME = "pullup-counter";
const char* OTA_PASSWORD = SECRET_OTA_PASSWORD;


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
bool otaReady = false;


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

void setupOTA() {
  if (WiFi.status() != WL_CONNECTED) return;

  ArduinoOTA.setHostname(OTA_HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASSWORD);

  ArduinoOTA.onStart([]() {
    Serial.println("[OTA] Update start");
  });

  ArduinoOTA.onEnd([]() {
    Serial.println("[OTA] Update complete");
  });

  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    Serial.printf("[OTA] Progress: %u%%\r", (progress * 100U) / total);
  });

  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("[OTA] Error[%u]\n", error);
  });

  ArduinoOTA.begin();
  otaReady = true;
  Serial.print("[OTA] Ready. Hostname: ");
  Serial.println(OTA_HOSTNAME);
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
    setupOTA();
  } else {
    Serial.println("WiFi connection failed");
    otaReady = false;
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

  Serial.println("Pullup Rep Counter Initialized");

  connectToWiFi();

  delay(500);
  setState(READY_FOR_REP);
}


// ================= LOOP =================

void loop() {
  unsigned long now = millis();

  if (otaReady) {
    ArduinoOTA.handle();
  }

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
