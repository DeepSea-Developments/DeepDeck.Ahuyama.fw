/**
 * @file deepdeck_tasks.h
 * @author ElectroNick (nick@dsd.dev)
 * @brief header file for the main FreeRtos tasks on DeepDeck
 * @version 0.1
 * @date 2022-12-08
 *
 * @copyright Copyright (c) 2022
 *
 */

#ifndef INC_SERVER_NVS_H
#define INC_SERVER_NVS_H

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <keyboard_config.h>
#include "nvs_keymaps.h"
#include "nvs.h"
#include "rgb_led.h"
#include "input_gate.h"

typedef struct
{
    dd_modtap *item;
    size_t size;
} dd_modtap_lst_t;

typedef struct
{
    dd_tapdance *item;
    size_t size;
} dd_tapdance_lst_t;

typedef struct
{
    dd_layer *item;
    size_t size;
} dd_layer_lst_t;

typedef struct
{
    dd_macros *item;
    size_t size;
} dd_macros_lst_t;

typedef struct
{
    dd_leaderkey *item;
    size_t size;
} dd_leaderkey_lst_t;

// TODO: Document macro NVS functions
dd_macros_lst_t nvs_get_macros_lst(void);

dd_layer_lst_t nvs_get_layer_lst(void);

void nvs_load_modtap(void);
dd_modtap_lst_t nvs_get_modtap_lst(void);
esp_err_t nvs_restore_default_modtap(void);
esp_err_t nvs_create_modtap(dd_modtap modtap);
esp_err_t nvs_update_modtap(dd_modtap modtap);
esp_err_t nvs_delete_modtap(uint16_t keycode);

void nvs_load_tapdance(void);
dd_tapdance_lst_t nvs_get_tapdance_lst(void);
esp_err_t nvs_restore_default_tapdance(void);
esp_err_t nvs_create_tapdance(dd_tapdance tapdance);
esp_err_t nvs_update_tapdance(dd_tapdance tapdance);
esp_err_t nvs_delete_tapdance(uint16_t keycode);

void nvs_load_leaderkey(void);
dd_leaderkey_lst_t nvs_get_leaderkey_lst(void);
esp_err_t nvs_restore_default_leaderkey(void);
esp_err_t nvs_create_leaderkey(dd_leaderkey leaderkey);
esp_err_t nvs_update_leaderkey(dd_leaderkey leaderkey);
esp_err_t nvs_delete_leaderkey(uint16_t keycode);

// TODO: Document led functions
esp_err_t nvs_save_led_mode(rgb_mode_t led_mode);
esp_err_t profile_effect(unsigned id,rgb_mode_t *v);
esp_err_t nvs_load_led_mode(rgb_mode_t *led_mode);

esp_err_t nvs_server_prepare(void);
esp_err_t nvs_server_init(void);

bool macro_keycode_exist(uint16_t keycode);

esp_err_t nvs_save_screensaver_secs(uint16_t);
esp_err_t nvs_load_screensaver_secs(uint16_t *);
esp_err_t nvs_save_proximity_wake(bool, uint8_t);
esp_err_t nvs_load_proximity_wake(bool *, uint8_t *);
typedef struct { uint8_t r, g, b; } dd_key_color_t;
typedef struct {
    dd_key_color_t layer_color;
    dd_key_color_t key_map_colors[MATRIX_ROWS][MATRIX_COLS];
    bool key_map[MATRIX_ROWS][MATRIX_COLS]; // derived, never persisted
} dd_palette;
void palette_load(const char *uuid, dd_palette *palette);
void palette_for_index(uint8_t index, dd_palette *palette);
#include "profile_core.h"
#include "light_shortcuts.h"
void profile_light_begin(dd_light_batch *d);
bool profile_light_matches(const dd_light_batch *d);
esp_err_t profile_light_commit(const dd_light_batch *d);
dd_profile *profile_copy(void);
bool profile_slice(uint32_t generation,size_t offset,void *dest,size_t length);
esp_err_t profile_commit(dd_profile *);
esp_err_t profile_undo(void);
esp_err_t profile_undo_at(uint32_t revision);
esp_err_t profile_led_at(rgb_mode_t value, uint32_t revision);
uint32_t profile_energy(dd_energy_settings *out);
esp_err_t profile_energy_at(dd_energy_settings value,uint32_t revision);
void profile_defaults(dd_profile *);
void profile_current(dd_layer *);
unsigned profile_display(dd_display_settings *out,dd_layer *selected);
uint8_t profile_display_contrast(void);
esp_err_t profile_display_save_contrast(uint8_t percent);
bool display_art_read(uint8_t *bits);
esp_err_t display_art_write(const uint8_t *bits);
unsigned profile_program_snapshot(uint16_t action,uint8_t **out);
void profile_read_begin(void);
void profile_read_end(void);
void profile_step(int);
bool profile_switch(const char *uuid);
uint32_t profile_revision(void);
uint32_t profile_waves(dd_wave_options *cfg);
uint32_t profile_behaviors(uint32_t previous,dd_behavior_bank *out,unsigned pos,uint16_t *code);
uint32_t profile_failures(void);
bool profile_recovered(void);
void dd_pair_start(void);
bool dd_forget_browsers(void);
unsigned dd_pair_code(void);
bool dd_input_test(unsigned id);
void dd_test_begin(bool active);
unsigned dd_test_event(void);

#endif
