#pragma once

#include <Arduino.h>
#include <lvgl.h>
#include "ui/InputHandler.h"
#include "EventQueue.h"

class CardNavigationStack;

/**
 * @class ClaudeSessionCard
 * @brief LVGL card showing the live status of one Claude Code session
 *
 * Each card is bound to a friendly label (e.g. "main", "pr-42"). Claude Code
 * hooks POST status updates to /api/claude/event with that label and a status
 * string (working/idle/sleep/alert). The CaptivePortal publishes those as
 * CLAUDE_EVENT_RECEIVED events; this card subscribes and filters by label.
 *
 * Status transitions drive an animated mascot and surface alerts via a
 * shared NeoPixel / carousel signal (set up elsewhere via the same event).
 */
class ClaudeSessionCard : public InputHandler {
public:
    enum class Status { Idle, Working, Alert, Sleep, Unknown };

    /**
     * @param parent LVGL parent (CardController gives the active screen)
     * @param eventQueue Reference to system EventQueue
     * @param label The slot label this card is bound to
     * @param cardStack Used for auto-jump on alert (may be nullptr early; caller may set later)
     * @param ephemeral True if this card was spawned by a hook event (lives only
     *                  for the lifetime of the session); false if it was pinned
     *                  by the user via the web portal (persists across events).
     */
    ClaudeSessionCard(lv_obj_t* parent,
                      EventQueue& eventQueue,
                      const String& label,
                      CardNavigationStack* cardStack,
                      bool ephemeral = false);
    ~ClaudeSessionCard();

    lv_obj_t* getCard() { return _card; }
    const String& getLabel() const { return _label; }
    Status getStatus() const { return _status; }
    bool isEphemeral() const { return _ephemeral; }

    bool handleButtonPress(uint8_t button_index) override;
    bool update() override;
    void prepareForRemoval() override { _card = nullptr; }

    /**
     * @brief Apply a raw event JSON payload (parses status + activity, then
     * dispatches the UI change to the LVGL task). Called by CardController
     * — the single subscriber — for every CLAUDE_EVENT_RECEIVED whose label
     * matches this card. Cards don't subscribe to the EventQueue themselves
     * so they can't outlive their subscription.
     */
    void ingest(const String& jsonData);

private:
    // Inactivity threshold before auto-transitioning to Sleep
    static constexpr uint32_t SLEEP_TIMEOUT_MS = 5UL * 60UL * 1000UL;

    static Status parseStatus(const String& s);
    static const char* statusName(Status s);
    static lv_color_t statusColor(Status s);

    void handleEvent(const Event& event);
    void applyStatusOnLVGLTask(Status next, const String& activity);
    void rebuildUI(lv_obj_t* parent);

    EventQueue& _eventQueue;
    String _label;
    CardNavigationStack* _cardStack;
    bool _ephemeral;

    Status _status;
    uint32_t _lastEventTime;
    String _activity;

    void setAnimationForStatus(Status s);

    // LVGL objects
    lv_obj_t* _card;
    lv_obj_t* _labelTitle;
    lv_obj_t* _labelStatus;
    lv_obj_t* _labelActivity;
    lv_obj_t* _animimg;
};
