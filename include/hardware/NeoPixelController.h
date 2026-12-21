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
     * @brief Subscribe to AGENTS_STATE_UPDATED (Rex bridge) and power events.
     *
     * The LED shows the most urgent state among the Claude sessions:
     *   - any agent blocked (waiting for the user) -> red blink
     *   - else any agent working                   -> breathing pulse
     *   - else (idle, none, or no news for STALE_MS) -> steady dim light
     * The mode and timestamp are atomics so the EventQueue task can set them
     * without coordinating with the NeoPixel task.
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
    enum class AgentLed : uint8_t { Steady, Pulse, Blink };
    static constexpr uint32_t AGENTS_STALE_MS = 10000;   // bridge posts every ~1.5 s
    static constexpr uint32_t BLINK_HALF_PERIOD_MS = 400;

    void showBreathing(float brightness);

    std::atomic<uint8_t> agentLed;
    std::atomic<uint32_t> lastAgentsMs;
    std::atomic<bool> suspended;  // set from EventQueue task on SYSTEM_SUSPENDING/RESUMED
    bool poweredOff = false;      // only touched by neoPixelTask
};
