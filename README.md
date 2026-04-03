## Pull-Up Rep Counter (ESP32 + Proximity Sensor)

This project uses an ESP32 and a proximity sensor to automatically count pull-up reps and send completed sets to a backend API over Wi-Fi.

---

## What It Does

* Detects when you reach the top of a pull-up using a proximity sensor
* Counts valid reps using timing rules (filters noise and false triggers)
* Detects when a set is finished (based on inactivity)
* Sends the set to an API as JSON

Example payload:

```json
{
  "exercise_slug": "pullups",
  "reps": 8
}
```

---

## How It Works

The system continuously reads the sensor and uses a state machine to:

* count a rep only if the sensor is triggered long enough at the top
* require a full return to the bottom before counting the next rep
* prevent double-counting or accidental triggers

A set is considered complete if no new reps occur for a short period (default: 10 seconds), at which point it sends the data to the server.

---

## Hardware

* ESP32
* Proximity sensor (e.g., E18-D80NK)

Sensor behavior:

* **LOW = triggered (top of pull-up)**
* **HIGH = not triggered**

---

## Wi-Fi Setup

Create a `secrets.h` file:

```cpp
#pragma once

#define SECRET_WIFI_SSID "your_wifi_name"
#define SECRET_WIFI_PASSWORD "your_wifi_password"
```

---

## Configuration

Key values you may tune:

* `TOP_HOLD_MS` → how long you must hold the top to count a rep
* `BOTTOM_HOLD_MS` → how long you must return to bottom before next rep
* `SET_COMPLETE_IDLE_MS` → inactivity time before sending a set

---

## Usage

1. Mount the sensor above the pull-up bar, aimed down at your upper chest
2. Power on the ESP32
3. Wait briefly for startup
4. Perform pull-ups — reps are counted automatically
5. After finishing, wait a few seconds — the set is sent to the server

---

## Purpose

Provides a simple, hands-free way to track pull-up reps and log workout data to a backend system.
