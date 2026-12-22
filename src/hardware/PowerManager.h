#pragma once

#include <Arduino.h>
#include "EventQueue.h"

class DisplayInterface;

/**
 * @class PowerManager
 * @brief Suspend (light sleep) and power-off (deep sleep) driven by the ● + ▼ combo.
 *
 * Gesture:
 *  - Press ● + ▼ together and release   -> suspend: screen off, WiFi off, light sleep.
 *                                          Any button resumes instantly (RAM/UI state kept).
 *  - Hold ● + ▼ for POWER_OFF_HOLD_MS   -> power off: deep sleep. ● (or the reset tab) boots it.
 *
 * Threading: update() MUST be called from lvglTask only (it owns the buttons and the display).
 * Radio and NeoPixel are not touched directly; they react to SYSTEM_SUSPENDING / SYSTEM_RESUMED
 * on their own tasks via the EventQueue.
 */
class PowerManager {
public:
    PowerManager(DisplayInterface& display, EventQueue& eventQueue);

    /**
     * @brief Undo GPIO holds left by a previous power-off. Call first thing in setup().
     */
    static void releaseSleepHolds();

    /**
     * @brief Advance the gesture state machine. Call after the buttons were updated.
     * @return true if button presses must be ignored this cycle (combo in progress,
     *         or the button that woke the device is still held).
     */
    bool update(bool upHeld, bool centerHeld, bool downHeld);

private:
    enum class State {
        Idle,
        ComboHeld,            // ● + ▼ currently held, timing the hold
        WaitReleaseSuspend,   // combo ended early: suspend once every button is released
        SwallowUntilRelease   // just resumed: ignore the wake button until released
    };

    static constexpr uint32_t COMBO_MIN_MS = 80;          // ignore accidental brushes
    static constexpr uint32_t POWER_OFF_HOLD_MS = 3000;   // hold this long to power off

    void suspend();
    [[noreturn]] void powerOff();
    void waitForRadioOff(uint32_t timeoutMs);
    static bool anyButtonHeldRaw();

    DisplayInterface& _display;
    EventQueue& _eventQueue;
    State _state = State::Idle;
    uint32_t _comboStart = 0;
};
