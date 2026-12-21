#include "hardware/PowerManager.h"
#include "hardware/DisplayInterface.h"
#include "hardware/Input.h"

#include <WiFi.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>

namespace {
// Power-rail / backlight pins of the Adafruit ESP32-S3 Reverse TFT Feather (pins_arduino.h)
const gpio_num_t kHeldPins[] = {
    (gpio_num_t)TFT_BACKLITE,
    (gpio_num_t)TFT_I2C_POWER,
    (gpio_num_t)NEOPIXEL_POWER,
};
}

PowerManager::PowerManager(DisplayInterface& display, EventQueue& eventQueue)
    : _display(display), _eventQueue(eventQueue) {}

void PowerManager::releaseSleepHolds() {
    // A previous powerOff() latched these pins LOW through deep sleep. The hold survives
    // the wake-up reset, so initVariant()'s writes were ignored: lift it and drive again.
    gpio_deep_sleep_hold_dis();
    for (gpio_num_t pin : kHeldPins) {
        gpio_hold_dis(pin);
    }
    // ext0 wake routed ● to the RTC mux; hand it back to the digital GPIO matrix.
    rtc_gpio_deinit((gpio_num_t)Input::BUTTON_CENTER);

    pinMode(TFT_I2C_POWER, OUTPUT);
    digitalWrite(TFT_I2C_POWER, HIGH);
    pinMode(NEOPIXEL_POWER, OUTPUT);
    digitalWrite(NEOPIXEL_POWER, NEOPIXEL_POWER_ON);

    Serial.printf("[Power] Reset reason: %d, wakeup cause: %d\n",
                  (int)esp_reset_reason(), (int)esp_sleep_get_wakeup_cause());
}

bool PowerManager::update(bool upHeld, bool centerHeld, bool downHeld) {
    const uint32_t now = millis();
    const bool combo = centerHeld && downHeld;
    const bool anyHeld = upHeld || centerHeld || downHeld;

    switch (_state) {
        case State::Idle:
            if (combo) {
                _state = State::ComboHeld;
                _comboStart = now;
                return true;
            }
            return false;

        case State::ComboHeld:
            if (combo) {
                if (now - _comboStart >= POWER_OFF_HOLD_MS) {
                    powerOff();  // does not return
                }
                return true;
            }
            // Combo broken before the power-off threshold: it was a "press" -> suspend.
            _state = (now - _comboStart >= COMBO_MIN_MS) ? State::WaitReleaseSuspend
                                                         : State::SwallowUntilRelease;
            return true;

        case State::WaitReleaseSuspend:
            // GPIO wake-up is level triggered: a held button would wake us immediately.
            if (anyHeld) return true;
            suspend();  // blocks in light sleep until a button is pressed
            _state = State::SwallowUntilRelease;
            return true;

        case State::SwallowUntilRelease:
            if (!anyHeld) _state = State::Idle;
            return true;
    }
    return false;
}

void PowerManager::waitForRadioOff(uint32_t timeoutMs) {
    const uint32_t start = millis();
    while (WiFi.getMode() != WIFI_OFF && millis() - start < timeoutMs) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

bool PowerManager::anyButtonHeldRaw() {
    return digitalRead(Input::BUTTON_DOWN) == LOW ||     // pull-up, active LOW
           digitalRead(Input::BUTTON_CENTER) == HIGH ||  // pull-down, active HIGH
           digitalRead(Input::BUTTON_UP) == HIGH;        // pull-down, active HIGH
}

void PowerManager::suspend() {
    Serial.println("[Power] Suspending (light sleep)");
    _display.sleep();

    // WiFi and NeoPixel release themselves on their own tasks.
    _eventQueue.publishEvent(EventType::SYSTEM_SUSPENDING, "");
    waitForRadioOff(1500);
    vTaskDelay(pdMS_TO_TICKS(50));  // let neoPixelTask blank the LED and cut its power
    Serial.flush();

    gpio_wakeup_enable((gpio_num_t)Input::BUTTON_DOWN, GPIO_INTR_LOW_LEVEL);
    gpio_wakeup_enable((gpio_num_t)Input::BUTTON_CENTER, GPIO_INTR_HIGH_LEVEL);
    gpio_wakeup_enable((gpio_num_t)Input::BUTTON_UP, GPIO_INTR_HIGH_LEVEL);
    esp_sleep_enable_gpio_wakeup();

    const esp_err_t err = esp_light_sleep_start();

    // Leave no wake sources armed: a stale GPIO source makes deep sleep wake instantly.
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
    gpio_wakeup_disable((gpio_num_t)Input::BUTTON_DOWN);
    gpio_wakeup_disable((gpio_num_t)Input::BUTTON_CENTER);
    gpio_wakeup_disable((gpio_num_t)Input::BUTTON_UP);

    Serial.printf("[Power] Resumed (%s, cause %d)\n", esp_err_to_name(err),
                  (int)esp_sleep_get_wakeup_cause());

    _display.wake();
    _eventQueue.publishEvent(EventType::SYSTEM_RESUMED, "");
}

void PowerManager::powerOff() {
    Serial.println("[Power] Powering off (deep sleep). Release the buttons.");
    _display.sleep();  // immediate feedback: screen goes dark while still held

    _eventQueue.publishEvent(EventType::SYSTEM_SUSPENDING, "");
    waitForRadioOff(1000);

    // ext0 wakes on ● HIGH: entering deep sleep with ● still held would wake instantly.
    while (anyButtonHeldRaw()) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    vTaskDelay(pdMS_TO_TICKS(50));  // contact bounce

    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    const gpio_num_t wakePin = (gpio_num_t)Input::BUTTON_CENTER;
    esp_sleep_enable_ext0_wakeup(wakePin, 1);
    rtc_gpio_pullup_dis(wakePin);
    rtc_gpio_pulldown_en(wakePin);

    // Cut backlight, TFT/I2C rail and NeoPixel rail, and keep them off during deep sleep
    // (digital pads float in deep sleep unless held).
    ledcDetach(TFT_BACKLITE);
    pinMode(TFT_BACKLITE, OUTPUT);
    digitalWrite(TFT_BACKLITE, LOW);
    digitalWrite(TFT_I2C_POWER, LOW);
    digitalWrite(NEOPIXEL_POWER, !NEOPIXEL_POWER_ON);
    for (gpio_num_t pin : kHeldPins) {
        gpio_hold_en(pin);
    }
    gpio_deep_sleep_hold_en();

    Serial.flush();
    esp_deep_sleep_start();
}
