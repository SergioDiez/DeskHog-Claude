#include "hardware/NeoPixelController.h"
#include "EventQueue.h"
#include <Arduino.h> // For pinMode, digitalWrite, delay, PI, sin, constrain, millis
#include <ArduinoJson.h>
// FastLED.h is included via NeoPixelController.h

NeoPixelController::NeoPixelController()
    // No explicit member initializer for leds array or FastLED controller here
    : lastUpdate(0),
      breathPhase(0.0f),
      alertMode(false),
      suspended(false) {
}

void NeoPixelController::begin() {
    // Power on the NeoPixel (board-specific, keep this logic)
    #if defined(NEOPIXEL_POWER) && defined(NEOPIXEL_POWER_ON)
      pinMode(NEOPIXEL_POWER, OUTPUT);
      digitalWrite(NEOPIXEL_POWER, NEOPIXEL_POWER_ON);
      delay(10);
    #elif defined(NEOPIXEL_POWER)
      pinMode(NEOPIXEL_POWER, OUTPUT);
      digitalWrite(NEOPIXEL_POWER, HIGH);
      delay(10);
    #endif

    // Initialize FastLED
    // Using NEOPIXEL_DATA_PIN from NeoPixelController.h
    FastLED.addLeds<WS2812B, NEOPIXEL_DATA_PIN, GRB>(leds, NUM_PIXELS);
    FastLED.setBrightness(255); // Set max brightness initially
    leds[0] = CRGB::Black; // Clear the pixel
    FastLED.show();
}

void NeoPixelController::update() {
    // Suspend: blank the LED and cut its power rail (a WS2812 latches its last colour).
    if (suspended.load()) {
        if (!poweredOff) {
            leds[0] = CRGB::Black;
            FastLED.show();
            #if defined(NEOPIXEL_POWER)
              digitalWrite(NEOPIXEL_POWER, LOW);
            #endif
            poweredOff = true;
        }
        return;
    }
    if (poweredOff) {
        #if defined(NEOPIXEL_POWER)
          digitalWrite(NEOPIXEL_POWER, HIGH);
        #endif
        poweredOff = false;
    }

    unsigned long currentTime = millis();
    if (currentTime - lastUpdate < UPDATE_INTERVAL_MS) {
        return;
    }

    lastUpdate = currentTime;

    breathPhase += BREATH_SPEED;
    if (breathPhase >= BREATH_CYCLE) {
        breathPhase -= BREATH_CYCLE;
    }

    float brightness = (sin(breathPhase) + 1.0f) * 0.5f;
    const uint8_t MIN_VALUE = static_cast<uint8_t>(255.0f * 0.05f);

    if (alertMode.load()) {
        // Red breathing for Claude alert state. Brightness oscillates faster to
        // feel urgent without changing the actual phase clock elsewhere.
        float pulse = (sin(breathPhase * 3.0f) + 1.0f) * 0.5f;
        uint8_t r = constrain(static_cast<long>(pulse * 255), MIN_VALUE, 255);
        leds[0] = CRGB(r, 0, 0);
        FastLED.show();
        return;
    }

    float redVar = sin(breathPhase * 1.1f) * COLOR_VARIANCE;
    float greenVar = sin(breathPhase * 0.9f) * COLOR_VARIANCE;
    float blueVar = sin(breathPhase * 1.2f) * COLOR_VARIANCE;

    float red = (brightness + redVar);
    float green = (brightness + greenVar);
    float blue = (brightness + blueVar);

    uint8_t finalRed = constrain(static_cast<long>(red * 255), MIN_VALUE, 255);
    uint8_t finalGreen = constrain(static_cast<long>(green * 255), MIN_VALUE, 255);
    uint8_t finalBlue = constrain(static_cast<long>(blue * 255), MIN_VALUE, 255);

    leds[0] = CRGB(finalRed, finalGreen, finalBlue);
    FastLED.show();
}

void NeoPixelController::attachEventQueue(EventQueue& eventQueue) {
    eventQueue.subscribe([this](const Event& event) {
        if (event.type == EventType::SYSTEM_SUSPENDING) { suspended.store(true); return; }
        if (event.type == EventType::SYSTEM_RESUMED) { suspended.store(false); return; }
        if (event.type != EventType::CLAUDE_EVENT_RECEIVED) return;
        // The endpoint already validated `status` is present; parse just that field.
        DynamicJsonDocument doc(256);
        if (deserializeJson(doc, event.jsonData)) return;
        const char* status = doc["status"].as<const char*>();
        if (!status) return;
        alertMode.store(strcmp(status, "alert") == 0);
    });
}
