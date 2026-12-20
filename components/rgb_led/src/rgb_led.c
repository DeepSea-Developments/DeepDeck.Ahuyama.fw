// Copyright 2020 Espressif Systems (Shanghai) PTE LTD
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "driver/rmt.h"
#include "soc/soc_caps.h"
#include "esp_timer.h"
#include <string.h>
#include "esp_log.h"
#include "led_strip.h"
#include "rgb_led.h"
#include "nvs_flash.h"
#include "nvs_funcs.h"
#include "server_nvs.h"
#include "keymap.h"

static const char *TAG = "RGB_LEDs";

led_strip_t *rgb_key;
led_strip_t *rgb_notif;
#include "effects.h"
#include "energy_frame.h"

// Key scanning publishes an edge mask. Only this task owns the animation clock.
static portMUX_TYPE press_lock=portMUX_INITIALIZER_UNLOCKED;
static uint16_t presses;
static bool input_activity;
static dd_energy_frame energy;
static dd_energy_settings preview_prefs;
static uint32_t preview_revision;
static int64_t preview_until;
static uint32_t sample_rgb, sample_revision;
static int64_t sample_until;

// A separate lease also works when previewing a highlight or palette. The
// animation task is still the only writer to either physical LED strip.
void rgb_color_sample(const uint8_t color[3],uint32_t revision)
{
    int64_t until=color?esp_timer_get_time()+2500000LL:0;
    uint32_t value=color?0x1000000u | color[0]<<16 | color[1]<<8 | color[2]:0;
    portENTER_CRITICAL(&press_lock);
    sample_rgb=value;
    sample_until=until;
    sample_revision=revision;
    portEXIT_CRITICAL(&press_lock);
}


void rgb_input_activity(void)
{
    portENTER_CRITICAL(&press_lock);
    input_activity=true;
    portEXIT_CRITICAL(&press_lock);
}

// An explicit save (NULL) ends the preview, including on a no-op write.
void rgb_energy_preview(const dd_energy_settings *v,uint32_t revision)
{
    int64_t until=v?esp_timer_get_time()+2500000LL:0;
    portENTER_CRITICAL(&press_lock);
    if(v)preview_prefs=*v;
    preview_until=until;
    preview_revision=revision;
    input_activity=true;
    portEXIT_CRITICAL(&press_lock);
}

// 384 data symbols plus a stop symbol must fit before transmission starts.
// Otherwise delayed Wi-Fi/flash interrupts can starve the refill halfway through.
#define KEY_BLOCKS 7
_Static_assert(RGB_LED_KEYBOARD_NUMBER * 24 + 1 <= KEY_BLOCKS * SOC_RMT_MEM_WORDS_PER_CHANNEL, "key frame too long");
_Static_assert(RMT_TX_CHANNEL_KEYPAD + KEY_BLOCKS <= RMT_TX_CHANNEL_NOTIFICATION, "RMT overlap");
_Static_assert(RGB_LED_NOTIFICATION_NUMBER * 24 + 1 <= SOC_RMT_MEM_WORDS_PER_CHANNEL, "notification frame too long");

#include "lighting_queue.inc"

/* Current global brightness, as a percentage. Held here rather than read out of
 * led_mode on every pixel so the animated modes pay for it once. */
static uint8_t led_brightness = RGB_LED_BRIGHTNESS_DEFAULT;

/**
 * @brief Scale one colour component by the global brightness
 */
static inline uint32_t apply_brightness(uint32_t component)
{
    return (component * led_brightness * energy.level) / 10000;
}

/**
 * @brief Write one key LED, dimmed to the global brightness
 *
 * Every mode goes through here instead of calling set_pixel() directly, which
 * is what makes the brightness setting apply to the modes that write RGB
 * values straight through as well as the ones built on hsv2rgb().
 */
static esp_err_t key_set_pixel(uint32_t index, uint32_t red, uint32_t green, uint32_t blue)
{
    dd_energy_overlay(&energy,index,&red,&green,&blue);
    return rgb_key->set_pixel(rgb_key, index,
                              apply_brightness(red),
                              apply_brightness(green),
                              apply_brightness(blue));
}

/**
 * @brief Write one notification LED, dimmed to the global brightness
 */
static esp_err_t notif_set_pixel(uint32_t index, uint32_t red, uint32_t green, uint32_t blue)
{
    return rgb_notif->set_pixel(rgb_notif, index,
                                apply_brightness(red),
                                apply_brightness(green),
                                apply_brightness(blue));
}

void rgb_mode_defaults(rgb_mode_t *led_mode)
{
    led_mode->mode = RGB_MODE_OFF;
    led_mode->H = 180;
    led_mode->S = 50;
    led_mode->V = 100;
    led_mode->speed = 20;
    led_mode->rgb[0] = 0;
    led_mode->rgb[1] = 40;
    led_mode->rgb[2] = 120;
    led_mode->brightness = RGB_LED_BRIGHTNESS_DEFAULT;
}
/**
 * @brief HSV to RGB conversion
 *
 * @param h  hue
 * @param s  saturation
 * @param v  value
 * @param r
 * @param g
 * @param b
 */
void hsv2rgb(uint32_t h, uint32_t s, uint32_t v, uint32_t *r, uint32_t *g, uint32_t *b)
{
    /* Both are percentages. Values above 100 overflow rgb_max and wrap into
     * nonsense, and NVS can hold a stale out of range value written before
     * these were validated, so clamp rather than trust the caller. */
    if (s > 100)
        s = 100;
    if (v > 100)
        v = 100;

    h %= 360; // h -> [0,360]
    uint32_t rgb_max = v * 2.55f;
    uint32_t rgb_min = rgb_max * (100 - s) / 100.0f;

    uint32_t i = h / 60;
    uint32_t diff = h % 60;

    // RGB adjustment amount by hue
    uint32_t rgb_adj = (rgb_max - rgb_min) * diff / 60;

    switch (i)
    {
    case 0:
        *r = rgb_max;
        *g = rgb_min + rgb_adj;
        *b = rgb_min;
        break;
    case 1:
        *r = rgb_max - rgb_adj;
        *g = rgb_max;
        *b = rgb_min;
        break;
    case 2:
        *r = rgb_min;
        *g = rgb_max;
        *b = rgb_min + rgb_adj;
        break;
    case 3:
        *r = rgb_min;
        *g = rgb_max - rgb_adj;
        *b = rgb_max;
        break;
    case 4:
        *r = rgb_min + rgb_adj;
        *g = rgb_min;
        *b = rgb_max;
        break;
    default:
        *r = rgb_max;
        *g = rgb_min;
        *b = rgb_max - rgb_adj;
        break;
    }
}

void rgb_notification_led_init(void)
{
    rmt_config_t config = RMT_DEFAULT_CONFIG_TX(NOTIFICATION_RGB_GPIO, RMT_TX_CHANNEL_NOTIFICATION);
    // set counter clock to 40MHz
    config.clk_div = 2;

    ESP_ERROR_CHECK(rmt_config(&config));
    ESP_ERROR_CHECK(rmt_driver_install(config.channel, 0, 0));

    // install ws2812 driver
    led_strip_config_t strip_config = LED_STRIP_DEFAULT_CONFIG(RGB_LED_NOTIFICATION_NUMBER, (led_strip_dev_t)config.channel);
    rgb_notif = led_strip_new_rmt_ws2812(&strip_config);
    if (!rgb_notif)
    {
        ESP_LOGE(TAG, "Install notification LEDs failed");
    }
    // Clear LED strip (turn off all LEDs)
    ESP_ERROR_CHECK(rgb_notif->clear(rgb_notif, 100));
}

void rgb_key_led_init(void)
{
    rmt_config_t config = RMT_DEFAULT_CONFIG_TX(KEYBOARD_RGB_GPIO, RMT_TX_CHANNEL_KEYPAD);
    config.mem_block_num = KEY_BLOCKS;

    // set counter clock to 40MHz
    config.clk_div = 2;

    ESP_ERROR_CHECK(rmt_config(&config));
    ESP_ERROR_CHECK(rmt_driver_install(config.channel, 0, 0));

    // install ws2812 driver
    led_strip_config_t strip_config = LED_STRIP_DEFAULT_CONFIG(RGB_LED_KEYBOARD_NUMBER, (led_strip_dev_t)config.channel);
    rgb_key = led_strip_new_rmt_ws2812(&strip_config);
    if (!rgb_key)
    {
        ESP_LOGE(TAG, "Install key LEDs failed");
    }
    // Clear LED strip (turn off all LEDs)
    ESP_ERROR_CHECK(rgb_key->clear(rgb_key, 100));

    /* Queue to send the key led modes */
    keyled_q = xQueueCreate(
        /* The number of items the queue can hold. */
        1,
        /* Size of each item is big enough to hold the
        whole structure. */
        sizeof(rgb_update_t));
    shortcut_q=xQueueCreate(SHORTCUT_DEPTH,sizeof(uint16_t));
    if(!shortcut_q)ESP_LOGE(TAG,"No lighting shortcut queue");
}

void rgb_key_led_press(uint8_t row, uint8_t col)
{
    if (row>=4 || col>=4) return;
    portENTER_CRITICAL(&press_lock);
    presses |= 1u << (row*4+col);
    portEXIT_CRITICAL(&press_lock);
}

/**
 * @brief Colour to use for one key in RGB_MODE_KEY_COLOR
 *
 * An all zero per key colour means "nobody picked one", and falls back to the
 * layer colour. That way the web UI only has to send the keys somebody
 * actually chose, and a layer with no per key colours set still lights up.
 */
static dd_key_color_t key_color_for(const dd_palette *layer, uint8_t row, uint8_t col)
{
    dd_key_color_t color = layer->key_map_colors[row][col];

    if (color.r == 0 && color.g == 0 && color.b == 0)
    {
        color = layer->layer_color;
    }

    return color;
}

/**
 * @brief Paint the modes that hold a still image rather than animating
 *
 * Static modes also repaint until the last highlight has faded.
 *
 * @param mode      the mode to paint. Anything else is ignored.
 * @param led_mode  current settings, for the modes that use a fixed colour
 */
static void paint_static_mode(uint8_t mode, const rgb_mode_t *led_mode, const rgb_update_t *edit)
{
    dd_palette current;
    palette_for_index(current_layout, &current);
    if(edit->slot){
        dd_key_color_t c={edit->color[0],edit->color[1],edit->color[2]};
        unsigned pos=edit->slot-1;
        if(pos==16)current.layer_color=c;
        else current.key_map_colors[pos/4][pos%4]=c;
    }
    const dd_palette *layer = &current;
    uint8_t led = 0;

    if (mode == RGB_MODE_SOLID)
    {
        for (int i = 0; i < RGB_LED_KEYBOARD_NUMBER; i++)
        {
            ESP_ERROR_CHECK(key_set_pixel(i, led_mode->rgb[0], led_mode->rgb[1], led_mode->rgb[2]));
        }
    }
    else if (mode == RGB_MODE_SOLID_MAPPED || mode == RGB_MODE_KEY_COLOR ||
             mode == RGB_MODE_LAYER_COLOR)
    {
        for (int row = 0; row < MATRIX_ROWS; row++)
        {
            for (int col = 0; col < MATRIX_COLS; col++)
            {
                dd_key_color_t color = {0, 0, 0};

                /* A key with nothing mapped to it stays dark in all three of
                 * these modes, so the lit keys are the ones that do something. */
                if (layer->key_map[row][col] != 0)
                {
                    if (mode == RGB_MODE_SOLID_MAPPED)
                    {
                        color.r = led_mode->rgb[0];
                        color.g = led_mode->rgb[1];
                        color.b = led_mode->rgb[2];
                    }
                    else if (mode == RGB_MODE_KEY_COLOR)
                    {
                        color = key_color_for(layer, row, col);
                    }
                    else
                    {
                        color = layer->layer_color;
                    }
                }

                ESP_ERROR_CHECK(key_set_pixel(led, color.r, color.g, color.b));
                led++;
            }
        }
    }
    else
    {
        return;
    }

    ESP_ERROR_CHECK(rgb_key->refresh(rgb_key, 100));
}

void key_led_modes(void)
{
    dd_animation animation={0};
    int64_t last=esp_timer_get_time();
    rgb_mode_t led_mode;
    nvs_load_led_mode(&led_mode);
    uint8_t modes = led_mode.mode;
    led_brightness = led_mode.brightness;
    uint8_t painted_layout = 0xFF;
    bool repaint = true;
    int64_t expires = 0;
    uint8_t target[3] = {0};
    unsigned fade = 0;
    rgb_update_t edit={0};
    uint32_t displayed_sample=0;

    while (true)
    {
        vTaskDelay(pdMS_TO_TICKS(RGB_LED_REFRESH_SPEED));
        rgb_update_t next={0};
        bool changed = xQueueReceive(keyled_q, &next, 0) == pdPASS;
        if(shortcut_q)changed=apply_shortcuts(&next,changed,esp_timer_get_time());
        if (changed) expires = next.expires;
        if (expires && esp_timer_get_time() >= expires) {
            expires = 0;
            nvs_load_led_mode(&next.mode);
            changed = true;
        }
        if (changed) {
            edit=expires?next:(rgb_update_t){0};
            // Retarget the current visible color. Never replay missed drag steps.
            if (modes == RGB_MODE_SOLID && next.mode.mode == RGB_MODE_SOLID &&
                memcmp(led_mode.rgb, next.mode.rgb, sizeof(target))) {
                memcpy(target, next.mode.rgb, sizeof(target));
                memcpy(next.mode.rgb, led_mode.rgb, sizeof(target));
                fade = 4;
            } else {
                fade = 0;
            }
            if (next.mode.mode != modes) {
                animation=(dd_animation){0};
                if (next.mode.mode == RGB_MODE_OFF)
                    ESP_ERROR_CHECK(rgb_key->clear(rgb_key, 100));
                if(!displayed_sample)ESP_ERROR_CHECK(rgb_notif->clear(rgb_notif, 100));
            }
            led_mode = next.mode;
            modes = led_mode.mode;
            led_brightness = led_mode.brightness > 100 ? 100 : led_mode.brightness;
            repaint = true;
        }
        if (fade) {
            for (int i = 0; i < 3; i++)
                led_mode.rgb[i] += ((int)target[i] - led_mode.rgb[i]) / (int)fade;
            fade--;
            repaint = true;
        }

        if (painted_layout != current_layout)
        {
            painted_layout = current_layout;
            repaint = true;
        }

        int64_t now=esp_timer_get_time();
        unsigned dt=(unsigned)((now-last)/1000);
        last=now;
        dd_energy_settings prefs;
        uint32_t revision=profile_energy(&prefs);
        portENTER_CRITICAL(&press_lock);
        uint16_t hits=presses;
        presses=0;
        bool activity=input_activity;
        input_activity=false;
        uint32_t sample=sample_until>now && sample_revision==revision?sample_rgb:0;
        if(preview_until>now && preview_revision==revision)prefs=preview_prefs;
        portEXIT_CRITICAL(&press_lock);
        unsigned previous=energy.level;
        repaint|=dd_energy_step(&energy,&prefs,now,dt,hits,
            activity || (changed && !next.profile_sync),modes!=RGB_MODE_OFF);
        if(sample!=displayed_sample){
            // A consistent reference independent of effect brightness, idle
            // dimming and animation phase. Scale to 25% for the status LEDs.
            if(sample){
                uint8_t r=(sample>>16)&255,g=(sample>>8)&255,b=sample&255;
                for(unsigned k=0;k<RGB_LED_NOTIFICATION_NUMBER;k++)
                    ESP_ERROR_CHECK(rgb_notif->set_pixel(rgb_notif,k,(r+2)/4,(g+2)/4,(b+2)/4));
                ESP_ERROR_CHECK(rgb_notif->refresh(rgb_notif,100));
            }else if(!energy.level || modes!=RGB_MODE_PROGRESSIVE){
                ESP_ERROR_CHECK(rgb_notif->clear(rgb_notif,100));
            }
            displayed_sample=sample;
        }
        if(!energy.level){
            if(previous){
                ESP_ERROR_CHECK(rgb_key->clear(rgb_key,100));
                if(!sample)ESP_ERROR_CHECK(rgb_notif->clear(rgb_notif,100));
                animation=(dd_animation){0};
            }
            continue;
        }
        if(repaint){
            if(!dd_animated(modes))paint_static_mode(modes,&led_mode,&edit);
            repaint=false;
        }
        if (!dd_animated(modes)) continue;
        dd_advance(&animation, &led_mode, hits, dt);
        for (unsigned i=0; i<RGB_LED_KEYBOARD_NUMBER; i++) {
            uint32_t r,g,b;
            dd_pixel(&animation, &led_mode, i, &r,&g,&b);
            ESP_ERROR_CHECK(key_set_pixel(i,r,g,b));
            if (!sample && modes==RGB_MODE_PROGRESSIVE && i==0) {
                for(unsigned k=0;k<RGB_LED_NOTIFICATION_NUMBER;k++)
                    ESP_ERROR_CHECK(notif_set_pixel(k,r,g,b));
                ESP_ERROR_CHECK(rgb_notif->refresh(rgb_notif,100));
            }
        }
        ESP_ERROR_CHECK(rgb_key->refresh(rgb_key,100));
    }
}
