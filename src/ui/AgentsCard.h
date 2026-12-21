#pragma once

#include <Arduino.h>
#include <lvgl.h>
#include "ui/InputHandler.h"
#include "EventQueue.h"

/**
 * @class AgentsCard
 * @brief Lists the Claude Code sessions running in Rex panes on the Mac.
 *
 * The Mac-side bridge (rex-bridge/) polls Rex for each pane's program status
 * and POSTs the list to /api/agents/state. The portal publishes it as
 * AGENTS_STATE_UPDATED; CardController forwards it here on the LVGL task.
 *
 * The bridge sends agents already sorted, most urgent first (blocked, then
 * working, then the rest), so row 0 is always the one ● jumps to. Pressing ●
 * publishes AGENT_JUMP_REQUESTED; the portal hands it to the bridge in its
 * next response and the bridge focuses that pane in Rex.
 *
 * All methods run on the LVGL task.
 */
class AgentsCard : public InputHandler {
public:
    AgentsCard(lv_obj_t* parent, EventQueue& eventQueue);
    ~AgentsCard();

    lv_obj_t* getCard() { return _card; }

    /**
     * @brief Apply a state payload from the bridge.
     * @return true if an agent is newly waiting for the user (a blocked agent
     *         whose id wasn't blocked in the previous payload), so the caller
     *         can bring this card to the front.
     */
    bool applyState(const String& json);

    bool handleButtonPress(uint8_t button_index) override;
    bool update() override;
    void prepareForRemoval() override { _card = nullptr; }

private:
    static constexpr uint8_t MAX_ROWS = 4;
    // The bridge posts every ~1.5 s; after this long without news the Mac is
    // asleep, the bridge stopped, or WiFi dropped.
    static constexpr uint32_t STALE_MS = 10000;

    struct Row {
        lv_obj_t* container;
        lv_obj_t* dot;
        lv_obj_t* label;
    };

    static lv_color_t stateColor(const char* state);
    void showMessage(const char* text);

    EventQueue& _eventQueue;
    lv_obj_t* _card;
    lv_obj_t* _header;
    lv_obj_t* _summary;
    lv_obj_t* _message;
    Row _rows[MAX_ROWS];

    String _targetId;          // agent ● jumps to (row 0), empty if none
    String _blockedIds;        // ids blocked in the last payload, '\n'-separated
    uint32_t _lastStateMs;
    bool _stale;
};
