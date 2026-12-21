#include "ui/AgentsCard.h"
#include "Style.h"
#include "hardware/Input.h"
#include <ArduinoJson.h>

namespace {
// 240x135 screen; the carousel draws its page dots along the right edge.
constexpr int SIDE_PAD = 6;
constexpr int RIGHT_RESERVED = 10;
constexpr int HEADER_Y = 3;
constexpr int ROWS_TOP = 25;
constexpr int ROW_H = 26;
constexpr int ROW_GAP = 1;
constexpr int DOT_SIZE = 8;
constexpr int TEXT_X = 22;

const lv_color_t COLOR_MUTED = lv_color_hex(0xAAAAAA);
const lv_color_t COLOR_TARGET_BG = lv_color_hex(0x1C1C1C);

// A bare object: no theme styles (the default theme is the light one, which
// would paint white backgrounds, borders and paddings).
lv_obj_t* plainObj(lv_obj_t* parent) {
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    return obj;
}
}

AgentsCard::AgentsCard(lv_obj_t* parent, EventQueue& eventQueue)
    : _eventQueue(eventQueue),
      _card(nullptr),
      _header(nullptr),
      _summary(nullptr),
      _message(nullptr),
      _lastStateMs(0),
      _stale(true) {

    _card = plainObj(parent);
    if (!_card) return;
    lv_obj_set_size(_card, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(_card, Style::backgroundColor(), 0);
    lv_obj_set_style_bg_opa(_card, LV_OPA_COVER, 0);

    const lv_font_t* font = Style::labelFont();
    const lv_coord_t lineH = lv_font_get_line_height(font);
    const lv_coord_t rowW = 240 - SIDE_PAD - RIGHT_RESERVED;

    _header = lv_label_create(_card);
    lv_label_set_text(_header, "AGENTES");
    lv_obj_set_style_text_font(_header, font, 0);
    lv_obj_set_style_text_color(_header, COLOR_MUTED, 0);
    lv_obj_set_pos(_header, SIDE_PAD + 2, HEADER_Y);

    _summary = lv_label_create(_card);
    lv_label_set_text(_summary, "");
    lv_obj_set_style_text_font(_summary, font, 0);
    lv_obj_align(_summary, LV_ALIGN_TOP_RIGHT, -RIGHT_RESERVED - 2, HEADER_Y);

    for (uint8_t i = 0; i < MAX_ROWS; ++i) {
        Row& row = _rows[i];
        row.container = plainObj(_card);
        lv_obj_set_size(row.container, rowW, ROW_H);
        lv_obj_set_pos(row.container, SIDE_PAD, ROWS_TOP + i * (ROW_H + ROW_GAP));
        lv_obj_set_style_bg_color(row.container, COLOR_TARGET_BG, 0);
        lv_obj_set_style_bg_opa(row.container, LV_OPA_TRANSP, 0);
        lv_obj_set_style_radius(row.container, 4, 0);
        lv_obj_add_flag(row.container, LV_OBJ_FLAG_HIDDEN);

        row.dot = plainObj(row.container);
        lv_obj_set_size(row.dot, DOT_SIZE, DOT_SIZE);
        lv_obj_set_style_radius(row.dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(row.dot, LV_OPA_COVER, 0);
        lv_obj_align(row.dot, LV_ALIGN_LEFT_MID, 7, 0);

        // One line, cut with "...": LONG_DOT needs a fixed height, otherwise
        // the label grows and wraps instead.
        row.label = lv_label_create(row.container);
        lv_label_set_long_mode(row.label, LV_LABEL_LONG_DOT);
        lv_obj_set_size(row.label, rowW - TEXT_X - 6, lineH);
        lv_obj_set_style_text_font(row.label, font, 0);
        lv_obj_align(row.label, LV_ALIGN_LEFT_MID, TEXT_X, 0);
    }

    _message = lv_label_create(_card);
    lv_obj_set_width(_message, rowW);
    lv_label_set_long_mode(_message, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(_message, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(_message, font, 0);
    lv_obj_set_style_text_color(_message, COLOR_MUTED, 0);
    lv_obj_align(_message, LV_ALIGN_CENTER, -(RIGHT_RESERVED - SIDE_PAD) / 2, 10);

    showMessage("Esperando al Mac...");
}

AgentsCard::~AgentsCard() {
    if (_card && lv_obj_is_valid(_card)) {
        lv_obj_add_flag(_card, LV_OBJ_FLAG_HIDDEN);
        lv_obj_del_async(_card);
    }
    _card = nullptr;
}

lv_color_t AgentsCard::stateColor(const char* state) {
    if (!state) return COLOR_MUTED;
    if (strcmp(state, "blocked") == 0) return lv_color_hex(0xFF4D4D);
    if (strcmp(state, "working") == 0) return lv_color_hex(0xF5A623);
    if (strcmp(state, "done") == 0)    return lv_color_hex(0x4CAF50);
    if (strcmp(state, "error") == 0)   return lv_color_hex(0xD94CFF);
    return lv_color_hex(0x666666);  // idle or unknown
}

void AgentsCard::showMessage(const char* text) {
    if (!_card) return;
    for (uint8_t i = 0; i < MAX_ROWS; ++i) {
        lv_obj_add_flag(_rows[i].container, LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text(_summary, "");
    lv_label_set_text(_message, text);
    lv_obj_clear_flag(_message, LV_OBJ_FLAG_HIDDEN);
    _targetId = "";
}

bool AgentsCard::applyState(const String& json) {
    _lastStateMs = millis();
    _stale = false;
    if (!_card) return false;

    DynamicJsonDocument doc(3072);
    if (deserializeJson(doc, json)) return false;
    JsonArray agents = doc["agents"].as<JsonArray>();

    if (agents.isNull() || agents.size() == 0) {
        showMessage("No hay sesiones de Claude en Rex");
        _blockedIds = "";
        return false;
    }

    lv_obj_add_flag(_message, LV_OBJ_FLAG_HIDDEN);

    uint8_t blocked = 0, working = 0;
    String blockedIds;
    bool newlyBlocked = false;
    uint8_t i = 0;

    for (JsonObject agent : agents) {
        const char* id = agent["id"] | "";
        const char* title = agent["title"] | "";
        const char* state = agent["state"] | "idle";

        if (strcmp(state, "blocked") == 0) {
            ++blocked;
            blockedIds += id;
            blockedIds += '\n';
            String needle = String(id) + '\n';
            if (_blockedIds.indexOf(needle) < 0) newlyBlocked = true;
        } else if (strcmp(state, "working") == 0) {
            ++working;
        }

        if (i < MAX_ROWS) {
            Row& row = _rows[i];
            lv_obj_set_style_bg_color(row.dot, stateColor(state), 0);
            lv_label_set_text(row.label, title[0] ? title : "Claude");
            lv_obj_set_style_bg_opa(row.container, i == 0 ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
            lv_obj_set_style_text_color(row.label, i == 0 ? lv_color_white() : COLOR_MUTED, 0);
            lv_obj_clear_flag(row.container, LV_OBJ_FLAG_HIDDEN);
            if (i == 0) _targetId = id;
        }
        ++i;
    }
    for (; i < MAX_ROWS; ++i) {
        lv_obj_add_flag(_rows[i].container, LV_OBJ_FLAG_HIDDEN);
    }

    char summary[32];
    if (blocked > 0) {
        snprintf(summary, sizeof(summary), "%u te espera%s", blocked, blocked > 1 ? "n" : "");
        lv_obj_set_style_text_color(_summary, stateColor("blocked"), 0);
    } else if (working > 0) {
        snprintf(summary, sizeof(summary), "%u trabajando", working);
        lv_obj_set_style_text_color(_summary, stateColor("working"), 0);
    } else {
        snprintf(summary, sizeof(summary), "en reposo");
        lv_obj_set_style_text_color(_summary, COLOR_MUTED, 0);
    }
    lv_label_set_text(_summary, summary);

    _blockedIds = blockedIds;
    return newlyBlocked;
}

bool AgentsCard::handleButtonPress(uint8_t button_index) {
    if (button_index != Input::BUTTON_CENTER) return false;
    if (_stale || _targetId.isEmpty()) return true;  // nothing to jump to
    _eventQueue.publishEvent(EventType::AGENT_JUMP_REQUESTED, _targetId);
    return true;
}

bool AgentsCard::update() {
    // Only runs while the card is on screen, which is when staleness matters.
    if (!_stale && _lastStateMs != 0 && millis() - _lastStateMs > STALE_MS) {
        _stale = true;
        _blockedIds = "";
        showMessage("Sin conexión con el Mac");
    }
    return true;
}
