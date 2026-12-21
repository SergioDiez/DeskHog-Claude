#pragma once

#include <FastLED.h>
#include <atomic>

// Define the data pin for the NeoPixel.
// This should match PIN_NEOPIXEL from pins_arduino.h for the board (33 for Adafruit ESP32-S3 Reverse TFT)
#ifndef NEOPIXEL_DATA_PIN // Allow override from build flags if needed
  #define NEOPIXEL_DATA_PIN 33
#endif

class EventQueue;

class NeoPixelController {
public:
    NeoPixelController();
    void begin();
    void update();

    /**
     * @brief Subscribe to CLAUDE_EVENT_RECEIVED to drive a red alert breathing mode.
     *
     * When any Claude slot reports status="alert", the LED flips to red breathing.
     * When the same slot reports any non-alert status (or another slot does), the
     * LED returns to the default rainbow breathing. The flag is atomic so the
     * EventQueue task can set it without coordinating with the NeoPixel task.
     */
    void attachEventQueue(EventQueue& eventQueue);

private:
    static constexpr uint8_t NUM_PIXELS = 1;
    static constexpr uint16_t UPDATE_INTERVAL_MS = 16;  // ~60fps
    static constexpr float BREATH_SPEED = 0.0167f * .75f ;
    static constexpr float BREATH_CYCLE = 2.0f * PI;
    static constexpr float COLOR_VARIANCE = 0.2f;
    // static constexpr uint8_t DATA_PIN = 33; // Explicitly define data pin for FastLED

    CRGB leds[NUM_PIXELS]; // Changed from Adafruit_NeoPixel pixel;
    unsigned long lastUpdate;
    float breathPhase;
    std::atomic<bool> alertMode;
    std::atomic<bool> suspended;  // set from EventQueue task on SYSTEM_SUSPENDING/RESUMED
    bool poweredOff = false;      // only touched by neoPixelTask
};
