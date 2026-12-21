/**
 * @file sprites.c
 * @brief Contains arrays of sprite pointers for each subdirectory
 */

#include "sprites.h"

// Array of all claude_alert sprites
const lv_img_dsc_t* claude_alert_sprites[] = {
    &sprite_frame_01,
    &sprite_frame_02,
    &sprite_frame_03,
    &sprite_frame_04,
    &sprite_frame_05,
    &sprite_frame_06,
};

// Number of sprites in the claude_alert animation
const uint8_t claude_alert_sprites_count = sizeof(claude_alert_sprites) / sizeof(claude_alert_sprites[0]);

// Array of all claude_idle sprites
const lv_img_dsc_t* claude_idle_sprites[] = {
    &sprite_frame_01,
    &sprite_frame_02,
    &sprite_frame_03,
    &sprite_frame_04,
    &sprite_frame_05,
    &sprite_frame_06,
};

// Number of sprites in the claude_idle animation
const uint8_t claude_idle_sprites_count = sizeof(claude_idle_sprites) / sizeof(claude_idle_sprites[0]);

// Array of all claude_sleep sprites
const lv_img_dsc_t* claude_sleep_sprites[] = {
    &sprite_frame_01,
    &sprite_frame_02,
    &sprite_frame_03,
    &sprite_frame_04,
    &sprite_frame_05,
    &sprite_frame_06,
};

// Number of sprites in the claude_sleep animation
const uint8_t claude_sleep_sprites_count = sizeof(claude_sleep_sprites) / sizeof(claude_sleep_sprites[0]);

// Array of all claude_working sprites
const lv_img_dsc_t* claude_working_sprites[] = {
    &sprite_frame_01,
    &sprite_frame_02,
    &sprite_frame_03,
    &sprite_frame_04,
    &sprite_frame_05,
    &sprite_frame_06,
};

// Number of sprites in the claude_working animation
const uint8_t claude_working_sprites_count = sizeof(claude_working_sprites) / sizeof(claude_working_sprites[0]);

// Array of all walking sprites
const lv_img_dsc_t* walking_sprites[] = {
    &sprite_Normal_Walking_01,
    &sprite_Normal_Walking_02,
    &sprite_Normal_Walking_03,
    &sprite_Normal_Walking_04,
    &sprite_Normal_Walking_05,
    &sprite_Normal_Walking_06,
};

// Number of sprites in the walking animation
const uint8_t walking_sprites_count = sizeof(walking_sprites) / sizeof(walking_sprites[0]);

