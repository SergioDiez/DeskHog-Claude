#include "ui/ClaudeSessionCard.h"
#include "ui/CardNavigationStack.h"
#include "ui/UICallback.h"
#include "Style.h"
#include "hardware/Input.h"
#include "sprites/sprites.h"
#include <ArduinoJson.h>

ClaudeSessionCard::ClaudeSessionCard(lv_obj_t* parent,
                                     EventQueue& eventQueue,
                                     const String& label,
                                     CardNavigationStack* cardStack,
                                     bool ephemeral)
    : _eventQueue(eventQueue),
      _label(label),
      _cardStack(cardStack),
      _ephemeral(ephemeral),
      _status(Status::Unknown),
      _lastEventTime(millis()),
      _activity(""),
      _card(nullptr),
      _labelTitle(nullptr),
      _labelStatus(nullptr),
      _labelActivity(nullptr),
      _animimg(nullptr) {

    rebuildUI(parent);
    // No EventQueue subscription here — CardController owns the routing so
    // freshly-created cards don't miss the event that spawned them and we
    // can't leave a dangling `this` capture behind after destruction.
}

ClaudeSessionCard::~ClaudeSessionCard() {
    if (_card && lv_obj_is_valid(_card)) {
        lv_obj_add_flag(_card, LV_OBJ_FLAG_HIDDEN);
        lv_obj_del_async(_card);
    }
    _card = nullptr;
    _labelTitle = nullptr;
    _labelStatus = nullptr;
    _labelActivity = nullptr;
    _animimg = nullptr;
}

void ClaudeSessionCard::rebuildUI(lv_obj_t* parent) {
    _card = lv_obj_create(parent);
    if (!_card) return;

    lv_obj_set_width(_card, lv_pct(100));
    lv_obj_set_height(_card, lv_pct(100));
    lv_obj_set_style_bg_color(_card, lv_color_black(), 0);
    lv_obj_set_style_border_width(_card, 0, 0);
    lv_obj_set_style_pad_all(_card, 4, 0);
    lv_obj_clear_flag(_card, LV_OBJ_FLAG_SCROLLABLE);

    // Animated mascot on the left (sprites are 48x48; zoomed 2x = 96x96)
    _animimg = lv_animimg_create(_card);
    if (_animimg) {
        lv_img_set_zoom(_animimg, 512);
        lv_obj_align(_animimg, LV_ALIGN_LEFT_MID, 4, 0);
        lv_animimg_set_duration(_animimg, 1000);
        lv_animimg_set_repeat_count(_animimg, LV_ANIM_REPEAT_INFINITE);
    }

    // Right column: label / status / activity stacked vertically
    _labelTitle = lv_label_create(_card);
    lv_label_set_text(_labelTitle, _label.c_str());
    lv_obj_set_style_text_color(_labelTitle, lv_color_hex(0xAAAAAA), 0);
    lv_obj_align(_labelTitle, LV_ALIGN_TOP_RIGHT, -4, 4);

    _labelStatus = lv_label_create(_card);
    lv_label_set_text(_labelStatus, statusName(_status));
    lv_obj_set_style_text_color(_labelStatus, statusColor(_status), 0);
    lv_obj_set_style_text_font(_labelStatus, Style::loudNoisesFont(), 0);
    lv_obj_align(_labelStatus, LV_ALIGN_RIGHT_MID, -4, 0);

    _labelActivity = lv_label_create(_card);
    lv_label_set_text(_labelActivity, "");
    lv_obj_set_style_text_color(_labelActivity, lv_color_hex(0x888888), 0);
    lv_obj_align(_labelActivity, LV_ALIGN_BOTTOM_RIGHT, -4, -4);

    setAnimationForStatus(_status);
}

void ClaudeSessionCard::setAnimationForStatus(Status s) {
    if (!_animimg || !lv_obj_is_valid(_animimg)) return;

    const lv_img_dsc_t** src = nullptr;
    uint8_t count = 0;
    uint32_t duration_ms = 1000;

    switch (s) {
        case Status::Working:
            src = claude_working_sprites;
            count = claude_working_sprites_count;
            duration_ms = 600;
            break;
        case Status::Alert:
            src = claude_alert_sprites;
            count = claude_alert_sprites_count;
            duration_ms = 400;
            break;
        case Status::Sleep:
            src = claude_sleep_sprites;
            count = claude_sleep_sprites_count;
            duration_ms = 2400;
            break;
        case Status::Idle:
        case Status::Unknown:
        default:
            src = claude_idle_sprites;
            count = claude_idle_sprites_count;
            duration_ms = 1600;
            break;
    }

    if (src && count > 0) {
        lv_animimg_set_src(_animimg, (const void**)src, count);
        lv_animimg_set_duration(_animimg, duration_ms);
        lv_animimg_start(_animimg);
    }
}

void ClaudeSessionCard::ingest(const String& jsonData) {
    DynamicJsonDocument doc(1024);
    if (deserializeJson(doc, jsonData)) return;

    String statusStr = doc["status"].as<String>();
    Status next = parseStatus(statusStr);

    String activity;
    if (doc.containsKey("tool") && !doc["tool"].isNull()) {
        activity = doc["tool"].as<String>();
    } else if (doc.containsKey("hook") && !doc["hook"].isNull()) {
        activity = doc["hook"].as<String>();
    }

    applyStatusOnLVGLTask(next, activity);
}

void ClaudeSessionCard::handleEvent(const Event& event) {
    ingest(event.jsonData);
}

void ClaudeSessionCard::applyStatusOnLVGLTask(Status next, const String& activity) {
    extern std::function<void(std::function<void()>, bool)> globalUIDispatch;
    if (!globalUIDispatch) return;

    globalUIDispatch([this, next, activity]() {
        Status prev = _status;
        _status = next;
        _activity = activity;
        _lastEventTime = millis();
        if (_labelStatus && lv_obj_is_valid(_labelStatus)) {
            lv_label_set_text(_labelStatus, statusName(_status));
            lv_obj_set_style_text_color(_labelStatus, statusColor(_status), 0);
        }
        if (_labelActivity && lv_obj_is_valid(_labelActivity)) {
            lv_label_set_text(_labelActivity, _activity.c_str());
        }
        if (prev != _status) {
            setAnimationForStatus(_status);
        }
        if (next == Status::Alert && _cardStack && _card && lv_obj_is_valid(_card)) {
            // Find self in the stack and navigate there
            uint32_t count = _cardStack->getCardCount();
            // CardNavigationStack doesn't expose by-object lookup; iterate via LVGL parent
            lv_obj_t* container = lv_obj_get_parent(_card);
            if (container) {
                for (uint32_t i = 0; i < count; ++i) {
                    if (lv_obj_get_child(container, i) == _card) {
                        _cardStack->goToCard((uint8_t)i);
                        break;
                    }
                }
            }
        }
    }, /*to_front=*/false);
}

bool ClaudeSessionCard::handleButtonPress(uint8_t button_index) {
    // Don't consume nav buttons; let the carousel handle Up/Down.
    // Center button: if we're in Alert, clear it back to Idle (acknowledge).
    if (button_index == Input::BUTTON_CENTER && _status == Status::Alert) {
        applyStatusOnLVGLTask(Status::Idle, "");
        return true;
    }
    return false;
}

bool ClaudeSessionCard::update() {
    if (_status != Status::Sleep && _status != Status::Unknown) {
        if (millis() - _lastEventTime > SLEEP_TIMEOUT_MS) {
            applyStatusOnLVGLTask(Status::Sleep, "");
        }
    }
    return true;
}

ClaudeSessionCard::Status ClaudeSessionCard::parseStatus(const String& s) {
    if (s == "working") return Status::Working;
    if (s == "idle") return Status::Idle;
    if (s == "alert") return Status::Alert;
    if (s == "sleep") return Status::Sleep;
    return Status::Unknown;
}

const char* ClaudeSessionCard::statusName(Status s) {
    switch (s) {
        case Status::Idle: return "idle";
        case Status::Working: return "working";
        case Status::Alert: return "ALERT";
        case Status::Sleep: return "sleep";
        default: return "...";
    }
}

lv_color_t ClaudeSessionCard::statusColor(Status s) {
    switch (s) {
        case Status::Working: return lv_color_hex(0x00E676);  // green
        case Status::Idle:    return lv_color_white();
        case Status::Alert:   return lv_color_hex(0xFF1744);  // red
        case Status::Sleep:   return lv_color_hex(0x607D8B);  // muted blue-grey
        default:              return lv_color_hex(0x666666);
    }
}
