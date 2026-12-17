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
#include <stdlib.h>
#include <string.h>
#include <sys/cdefs.h>
#include "esp_compiler.h"
#include "esp_log.h"
#include "menu.h"
#include "keyboard_config.h"
#include "nvs_funcs.h"
#include "server_nvs.h"
#include "deepdeck_tasks.h"

#define true 1
#define false 0

// The screensaver task only exists when both are set (see deepdeck_tasks.c),
// so the menu that drives it must follow the same condition.
#if defined(SCREENSAVER_SECS) && defined(OLED_ENABLE)
#define SCREENSAVER_MENU_ENABLED 1
#endif

#define MAIN_MENU_TITLE "Main Menu " FIRMWARE_VERSION

/* The title is copied into menu_titles[][MENU_CHAR_NUM]. C lets a string that
 * exactly fills a char array drop its terminator without complaint, so a longer
 * FIRMWARE_VERSION would silently ship a menu title that reads off the end of
 * the array. sizeof includes the NUL, so this fails the build instead.
 * As of 0.5.7+fork.1 the title is 22 characters in a 23 byte array - it fits,
 * with exactly one byte to spare. */
_Static_assert(sizeof(MAIN_MENU_TITLE) <= MENU_CHAR_NUM,
			   "MAIN_MENU_TITLE (\"Main Menu \" + FIRMWARE_VERSION) does not fit in "
			   "MENU_CHAR_NUM. Shorten FIRMWARE_VERSION or raise MENU_CHAR_NUM.");
#define MY_BORDER_SIZE 1
// #define U8G2_REF_MAN_PIC
// static const char *TAG = "menu";

volatile menu_event_t menu_event;

// typedef struct menu_item_str_t{
//     char * description; //String of the menu item
//     menu_item_action action;        //Action if the item. It can take to a new menu or run a function
//     menu_t * next_menu;               // Pointer of the next menu
//     void (*function_pointer)(void); // Pointer of a function

// } menu_item_t;

// struct menu_str_t{
//     char * title;
//     char * subtitle;
// 	menu_item_t * menu_item_array;
// };

enum
{
  NONE = -1,
  MAIN_MENU = 0,
  // BLUETOOTH_MENU,
  LED_MODE_MENU,
  LED_BRIGHTNESS_MENU,
#ifdef SCREENSAVER_MENU_ENABLED
  SCREENSAVER_MENU,
#endif
  FORGET_MENU,
  WIFI_SETUP_MENU,
  menu_num

} menu_list;

// Titles array
char menu_titles[menu_num][MENU_CHAR_NUM] =
    {
        MAIN_MENU_TITLE,
        // "Bluetooth",
        "LED modes",
        "LED brightness",
#ifdef SCREENSAVER_MENU_ENABLED
        "Screensaver",
#endif
        "Forget browsers?",
        "Wi-Fi setup?",
};

char menu_subtitles[menu_num][MENU_CHAR_NUM] =
    {
        "DeepSea",
        // "DeepDeck",
        "DeepDeck",
        "Dim the keys",
#ifdef SCREENSAVER_MENU_ENABLED
        "Blank screen after",
#endif
        "Sign out everywhere",
        "Restart in setup mode",
};

// --------------------Main Menu!-------------------------------
static menu_ret menu_disconnect_ble(void)
{
    extern void disconnect_ble(void);
    disconnect_ble();
    return mret_exit;
}
static menu_ret menu_pair(void) { dd_pair_start(); return mret_exit; }
static menu_ret menu_setup_wifi(void)
{
    extern void dd_setup_wifi_once(void);
    dd_setup_wifi_once();
    return mret_exit;
}
static menu_item_t m_wifi_array[] = {
    {"Cancel", MA_FUNCTION, NONE, &menu_goto_main},
    {"Start hotspot", MA_FUNCTION, NONE, &menu_setup_wifi},
    {0, MA_END, 0, 0}
};
static menu_ret menu_forget(void) { return dd_forget_browsers() ? mret_exit : mret_none; }
static menu_item_t m_forget_array[] = {
    {"Cancel", MA_FUNCTION, NONE, &menu_goto_main},
    {"Forget all", MA_FUNCTION, NONE, &menu_forget},
    {0, MA_END, 0, 0}
};
char menu_main_description[7][MENU_CHAR_NUM] =
    {
        //"Bluetooth",
        "LED configuration",
        "LED brightness",
        "Screensaver",
        "DancingBerlin",
        //"Go to Sleep",
        "Exit",
        "Disconnect BLE", "Edit code"};
menu_item_t m_main_array[] =
    {
        // Descripción                 //Acción             //Siguiente menu      ó     //Función
        //  {menu_main_description[0],    MA_MENU,                BLUETOOTH_MENU,             0},
        {menu_main_description[6], MA_FUNCTION, NONE, &menu_pair},
        {menu_main_description[0], MA_MENU, LED_MODE_MENU, 0},
        {menu_main_description[1], MA_MENU, LED_BRIGHTNESS_MENU, 0},
#ifdef SCREENSAVER_MENU_ENABLED
        {menu_main_description[2], MA_MENU, SCREENSAVER_MENU, 0},
#endif
        {menu_main_description[3], MA_FUNCTION, NONE, &menu_berlin_dance},
        {menu_main_description[5], MA_FUNCTION, NONE, &menu_disconnect_ble},
        {"Forget browsers", MA_MENU, FORGET_MENU, 0},
        {"Wi-Fi setup", MA_MENU, WIFI_SETUP_MENU, 0},
        {menu_main_description[4], MA_FUNCTION, NONE, &menu_exit},
        {0, MA_END, 0, 0}};
// ------------------Bluetooth Menu-------------------------------
// char menu_bt_description[2][MENU_CHAR_NUM] =
// {
//     "Bluetooth 1",
//     "Bluetooth 2"
// };
// menu_item_t m_bluetooth_array[] =
// {
//     //Descripción                 //Acción             //Siguiente menu      ó     //Función
//     {menu_bt_description[0],      MA_FUNCTION,            NONE,                       &splashScreen},
//     {menu_bt_description[1],      MA_FUNCTION,            NONE,                       &splashScreen},
//     {0,                           MA_END,                 0,                          0}
// };

// ------------------LED modes -------------------------------
static menu_ret menu_reactive(void){return menu_send_rgb_mode(RGB_MODE_REACTIVE);}
static menu_ret menu_ripple(void){return menu_send_rgb_mode(RGB_MODE_RIPPLE);}
static menu_ret menu_breathing(void){return menu_send_rgb_mode(RGB_MODE_BREATHING);}
static menu_ret menu_wave(void){return menu_send_rgb_mode(RGB_MODE_WAVE);}
static menu_ret menu_heatmap(void){return menu_send_rgb_mode(RGB_MODE_HEATMAP);}
char menu_led_mode[13][MENU_CHAR_NUM] =
    {
        "Off",
        "Pulsating",
        "Progressive",
        "Rainbow",
        "Solid",
        "Layer color",
        "Key colors",
        "Reactive",
        "Ripple",
        "Breathing",
        "Wave",
        "Heatmap",
        "Back"};
/* Mode number behind each row above, so menu_rgb_mode_current() can map the
   stored mode back to a row. Kept in the same order, Back excluded. */
static const uint8_t menu_led_mode_values[] = {
    RGB_MODE_OFF,
    RGB_MODE_PULSATING,
    RGB_MODE_PROGRESSIVE,
    RGB_MODE_SPARKS,
    RGB_MODE_SOLID,
    RGB_MODE_LAYER_COLOR,
    RGB_MODE_KEY_COLOR,
    RGB_MODE_REACTIVE, RGB_MODE_RIPPLE, RGB_MODE_BREATHING,
    RGB_MODE_WAVE, RGB_MODE_HEATMAP,
};

menu_item_t m_led_array[] =
    {
        // Descripción                 //Acción             //Siguiente menu      ó     //Función
        {menu_led_mode[0], MA_FUNCTION, NONE, &menu_rgb_mode_0},
        {menu_led_mode[1], MA_FUNCTION, NONE, &menu_rgb_mode_1},
        {menu_led_mode[2], MA_FUNCTION, NONE, &menu_rgb_mode_2},
        {menu_led_mode[3], MA_FUNCTION, NONE, &menu_rgb_mode_3},
        {menu_led_mode[4], MA_FUNCTION, NONE, &menu_rgb_mode_4},
        {menu_led_mode[5], MA_FUNCTION, NONE, &menu_rgb_mode_layer_color},
        {menu_led_mode[6], MA_FUNCTION, NONE, &menu_rgb_mode_key_color},
        {menu_led_mode[7], MA_FUNCTION, NONE, &menu_reactive},
        {menu_led_mode[8], MA_FUNCTION, NONE, &menu_ripple},
        {menu_led_mode[9], MA_FUNCTION, NONE, &menu_breathing},
        {menu_led_mode[10], MA_FUNCTION, NONE, &menu_wave},
        {menu_led_mode[11], MA_FUNCTION, NONE, &menu_heatmap},
        {menu_led_mode[12], MA_FUNCTION, NONE, &menu_goto_main},
        {0, MA_END, 0, 0}};

// ------------------LED brightness -------------------------------
/* The levels, finest first. Everything below is generated from this one list -
   the row label, the function behind the row, and the table that maps a stored
   brightness back to a row - so a label can never drift from the value it
   sets. Menu items take a menu_ret (*)(void), so each level needs its own
   function; that is what the X macro is spelling out.

   Fine steps at the bottom because that is where the difference shows: the
   LEDs are far from linear, and everything above about 50% looks much the
   same. menu_selection2() scrolls, and menu_brightness_current() opens the
   menu on the level already set, so the length costs little in practice. */
#define BRIGHTNESS_LEVELS       \
    X(1) X(2) X(3) X(4) X(5)    \
    X(6) X(7) X(8) X(9) X(10)   \
    X(15) X(20) X(25) X(30)     \
    X(35) X(40) X(45) X(50)     \
    X(60) X(70) X(80) X(90)     \
    X(100)

#define X(pct) static menu_ret menu_brightness_##pct(void);
BRIGHTNESS_LEVELS
#undef X

// Same order as the menu items below - menu_brightness_current() maps the
// stored brightness back to a row using this.
#define X(pct) pct,
static const uint8_t menu_brightness_values[] = {BRIGHTNESS_LEVELS};
#undef X

static uint8_t menu_brightness_current(void);

menu_item_t m_led_brightness_array[] =
    {
        // Descripción                 //Acción             //Siguiente menu      ó     //Función
#define X(pct) {#pct " %", MA_FUNCTION, NONE, &menu_brightness_##pct},
        BRIGHTNESS_LEVELS
#undef X
        {"Back", MA_FUNCTION, NONE, &menu_goto_main},
        {0, MA_END, 0, 0}};

// ------------------Screensaver timeout -----------------------
#ifdef SCREENSAVER_MENU_ENABLED
char menu_screensaver_timeout[6][MENU_CHAR_NUM] =
    {
        "Off",
        "30 sec",
        "1 min",
        "10 min",
        "30 min",
        "Back"};
// Same order as the menu items above - menu_screensaver_current() maps the
// stored timeout back to a row using this.
static const uint16_t screensaver_menu_seconds[] = {0, 30, 60, 600, 1800};

menu_item_t m_screensaver_array[] =
    {
        // Descripción                 //Acción             //Siguiente menu      ó     //Función
        {menu_screensaver_timeout[0], MA_FUNCTION, NONE, &menu_screensaver_off},
        {menu_screensaver_timeout[1], MA_FUNCTION, NONE, &menu_screensaver_30sec},
        {menu_screensaver_timeout[2], MA_FUNCTION, NONE, &menu_screensaver_1min},
        {menu_screensaver_timeout[3], MA_FUNCTION, NONE, &menu_screensaver_10min},
        {menu_screensaver_timeout[4], MA_FUNCTION, NONE, &menu_screensaver_30min},
        {menu_screensaver_timeout[5], MA_FUNCTION, NONE, &menu_goto_main},
        {0, MA_END, 0, 0}};
#endif

// ----------------------------------- Menu Array ------------------------------------------

menu_t menu_array[menu_num] =
    {
        // Title                      //Subtitle                      //Item array
        {menu_titles[MAIN_MENU], menu_subtitles[MAIN_MENU], m_main_array},
        //{menu_titles[BLUETOOTH_MENU], menu_subtitles[BLUETOOTH_MENU], &m_bluetooth_array},
        {menu_titles[LED_MODE_MENU], menu_subtitles[LED_MODE_MENU], m_led_array, menu_rgb_mode_current},
        {menu_titles[LED_BRIGHTNESS_MENU], menu_subtitles[LED_BRIGHTNESS_MENU], m_led_brightness_array, menu_brightness_current},
#ifdef SCREENSAVER_MENU_ENABLED
        {menu_titles[SCREENSAVER_MENU], menu_subtitles[SCREENSAVER_MENU], m_screensaver_array, menu_screensaver_current},
#endif
        {menu_titles[FORGET_MENU], menu_subtitles[FORGET_MENU], m_forget_array, NULL},
        {menu_titles[WIFI_SETUP_MENU], menu_subtitles[WIFI_SETUP_MENU], m_wifi_array, NULL},
};

/*
  Draw a string at x,y
  Center string within w (left adjust if w < pixel len of s)

  Side effects:
    u8g2_SetFontDirection(u8g2, 0);
    u8g2_SetFontPosBaseline(u8g2);

*/
void u8g2_DrawUTF8Line(u8g2_t *u8g2, u8g2_uint_t x, u8g2_uint_t y, u8g2_uint_t w, const char *s, uint8_t border_size, uint8_t is_invert)
{
  u8g2_uint_t d, str_width;
  u8g2_uint_t fx, fy, fw, fh;

  /* only horizontal strings are supported, so force this here */
  u8g2_SetFontDirection(u8g2, 0);

  /* revert y position back to baseline ref */
  y += u8g2->font_calc_vref(u8g2);

  /* calculate the width of the string in pixel */
  str_width = u8g2_GetUTF8Width(u8g2, s);

  /* calculate delta d within the box */
  d = 0;
  if (str_width < w)
  {
    d = w;
    d -= str_width;
    d /= 2;
  }
  else
  {
    w = str_width;
  }

  /* caluclate text box */
  fx = x;
  fy = y - u8g2_GetAscent(u8g2);
  fw = w;
  fh = u8g2_GetAscent(u8g2) - u8g2_GetDescent(u8g2);

  /* draw the box, if inverted */
  u8g2_SetDrawColor(u8g2, 1);
  if (is_invert)
  {
    u8g2_DrawBox(u8g2, fx, fy, fw, fh);
  }

  /* draw the frame */
  while (border_size > 0)
  {
    fx--;
    fy--;
    fw += 2;
    fh += 2;
    u8g2_DrawFrame(u8g2, fx, fy, fw, fh);
    border_size--;
  }

  if (is_invert)
  {
    u8g2_SetDrawColor(u8g2, 0);
  }
  else
  {
    u8g2_SetDrawColor(u8g2, 1);
  }

  /* draw the text */
  u8g2_DrawUTF8(u8g2, x + d, y, s);

  /* revert draw color */
  u8g2_SetDrawColor(u8g2, 1);
}

/*
  draw several lines at position x,y.
  lines are stored in s and must be separated with '\n'.
  lines can be centered with respect to "w"
  if s == NULL nothing is drawn and 0 is returned
  returns the number of lines in s multiplied with line_height
*/
u8g2_uint_t menu_DrawUTF8Lines(u8g2_t *u8g2, u8g2_uint_t x, u8g2_uint_t y, u8g2_uint_t w, u8g2_uint_t line_height, const char *s)
{
  uint8_t i;
  uint8_t cnt;
  u8g2_uint_t yy = 0;
  cnt = u8x8_GetStringLineCnt(s);
  // printf("str=%s\n", s);
  // printf("cnt=%d, y=%d, line_height=%d\n", cnt, y, line_height);
  for (i = 0; i < cnt; i++)
  {
    // printf("  i=%d, y=%d, line_height=%d\n", i, y, line_height);
    u8g2_DrawUTF8Line(u8g2, x, y, w, u8x8_GetStringLineStart(i, s), 0, 0);
    y += line_height;
    yy += line_height;
  }
  return yy;
}

/*
  selection list with string line
  returns line height
*/
// static u8g2_uint_t u8g2_draw_selection_list_line(u8g2_t *u8g2, u8sl_t *u8sl, u8g2_uint_t y, uint8_t idx, const char *s) U8G2_NOINLINE;

static u8g2_uint_t menu_draw_selection_list_line(u8g2_t *u8g2, u8sl_t *u8sl, u8g2_uint_t y, uint8_t idx, menu_t current_menu)
{
  u8g2_uint_t yy;
  uint8_t border_size = 0;
  uint8_t is_invert = 0;

  u8g2_uint_t line_height = u8g2_GetAscent(u8g2) - u8g2_GetDescent(u8g2) + MY_BORDER_SIZE;

  /* calculate offset from display upper border */
  yy = idx;
  yy -= u8sl->first_pos;
  yy *= line_height;
  yy += y;

  /* check whether this is the current cursor line */
  if (idx == u8sl->current_pos)
  {
    border_size = MY_BORDER_SIZE;
    is_invert = 1;
  }

  /* get the line from the array */
  // s = u8x8_GetStringLineStart(idx, s);
  char *s = current_menu.menu_item_array[idx].description;

  /* draw the line */
  if (s == NULL)
    s = "";
  u8g2_DrawUTF8Line(u8g2, MY_BORDER_SIZE, y, u8g2_GetDisplayWidth(u8g2) - 2 * MY_BORDER_SIZE, s, border_size, is_invert);
  return line_height;
}

void menu_DrawSelectionList(u8g2_t *u8g2, u8sl_t *u8sl, u8g2_uint_t y, menu_t current_menu)
{
  uint8_t i;
  for (i = 0; i < u8sl->visible; i++)
  {
    y += menu_draw_selection_list_line(u8g2, u8sl, y, i + u8sl->first_pos, current_menu);
  }
}

uint8_t menu_selection2(u8g2_t *u8g2, menu_t current_menu)
{
  u8sl_t u8sl;
  u8g2_uint_t yy;
  uint8_t start_pos = 0;

  u8g2_uint_t line_height = u8g2_GetAscent(u8g2) - u8g2_GetDescent(u8g2) + MY_BORDER_SIZE;

  uint8_t title_lines = 2;
  uint8_t display_lines;

  // A menu that represents a setting opens on that setting. The bounds and
  // scroll-into-view fixups below already handle an out-of-range start.
  if (current_menu.current_selection != NULL)
  {
    start_pos = current_menu.current_selection();
  }

  if (title_lines > 0)
  {
    display_lines = (u8g2_GetDisplayHeight(u8g2) - 3) / line_height;
    u8sl.visible = display_lines;
    u8sl.visible -= title_lines;
  }
  else
  {
    display_lines = u8g2_GetDisplayHeight(u8g2) / line_height;
    u8sl.visible = display_lines;
  }

  uint8_t num_items = 0;
  while (current_menu.menu_item_array[num_items].action != MA_END)
  {
    num_items++;
  }
  ESP_LOGI("MENU_SELECTION2", "%d", num_items);

  u8sl.total = num_items;
  u8sl.first_pos = 0;
  u8sl.current_pos = start_pos;

  if (u8sl.current_pos >= u8sl.total)
    u8sl.current_pos = u8sl.total - 1;
  if (u8sl.first_pos + u8sl.visible <= u8sl.current_pos)
    u8sl.first_pos = u8sl.current_pos - u8sl.visible + 1;

  u8g2_SetFontPosBaseline(u8g2);

  menu_event = MENU_NONE;
  for (;;)
  {
    u8g2_FirstPage(u8g2);
    do
    {
      yy = u8g2_GetAscent(u8g2);
      if (title_lines > 0)
      {
        yy += menu_DrawUTF8Lines(u8g2, 0, yy, u8g2_GetDisplayWidth(u8g2), line_height, current_menu.title);
        yy += menu_DrawUTF8Lines(u8g2, 0, yy, u8g2_GetDisplayWidth(u8g2), line_height, current_menu.subtitle);

        u8g2_DrawHLine(u8g2, 0, yy - line_height - u8g2_GetDescent(u8g2) + 1, u8g2_GetDisplayWidth(u8g2));

        yy += 3;
      }

      menu_DrawSelectionList(u8g2, &u8sl, yy, current_menu);
    } while (u8g2_NextPage(u8g2));

    for (;;)
    {
      if (!oled_service(false)) return 0;
      if (menu_event == MENU_SELECT)
      {
        ESP_LOGI("MENU", "select");
        return u8sl.current_pos + 1;
      }
      else if (menu_event == MENU_HOME)
      {
        ESP_LOGI("MENU", "return");
        return 0;
      }
      else if (menu_event == MENU_NEXT || menu_event == MENU_DOWN)
      {
        ESP_LOGI("MENU", "next");
        u8sl_Next(&u8sl);
        break;
      }
      else if (menu_event == MENU_PREV || menu_event == MENU_UP)
      {
        ESP_LOGI("MENU", "Previous");
        u8sl_Prev(&u8sl);
        break;
      }
      vTaskDelay(pdMS_TO_TICKS(10));
    }
    menu_event = MENU_NONE;
  }
}

void menu_screen()
{
  uint8_t current_menu = MAIN_MENU;
  uint8_t prev_menu = MAIN_MENU;
  uint8_t selection;

  // selection = menu_selection(&u8g2, menu_main.title, 1, menu_main.subtitle);

  ESP_LOGI("MENU_SCREEN", "Enter");
  menu_ret ret;

  while (true)
  {
    selection = menu_selection2(&u8g2, menu_array[current_menu]);
    if (!oled_online()) return;
    if (selection == 0)
    {
      current_menu = prev_menu;
    }
    else
    {
      selection--;
      ESP_LOGI("MENU_SCREEN", "selection %d", selection);

      switch (menu_array[current_menu].menu_item_array[selection].action)
      {
      case MA_MENU:
        prev_menu = current_menu;
        current_menu = menu_array[current_menu].menu_item_array[selection].next_menu;
        ESP_LOGI("MENU_SCREEN", "Next menu %d", current_menu);
        break;
      case MA_FUNCTION:
        ret = menu_array[current_menu].menu_item_array[selection].function_pointer();
        switch (ret)
        {
        case mret_exit:
          return;
          break;
        case mret_goto_main_menu:
          current_menu = MAIN_MENU;
          prev_menu = MAIN_MENU;
          break;
        default:
          break;
        }
        break;
      default:
        break;
      }
    }
  }
  ESP_LOGI("MENU_SCREEN", "Exit");
}

void menu_command(encoder_state_t encoder_action)
{
  switch (encoder_action)
  {
  case ENC_CCW:
    menu_event = MENU_UP;
    ESP_LOGI("MENU_COMMAND", "UP");
    break;
  case ENC_CW:
    menu_event = MENU_DOWN;
    ESP_LOGI("MENU_COMMAND", "DOWN");
    break;
  case ENC_BUT_SHORT_PRESS:
    menu_event = MENU_SELECT;
    ESP_LOGI("MENU_COMMAND", "SELECT");
    break;
  case ENC_BUT_LONG_PRESS:
    menu_event = MENU_HOME;
    ESP_LOGI("MENU_COMMAND", "HOME");
    break;

  default:
    break;
  }
}

void menu_init(void)
{
  // char titles[5][110] = {"DeepDeck\nMainMenu", "Bluetooth Options\nLED test mode\nSleep Mode\netc\netc1\netc2"};
  // ESP_LOGI("MENU", "%s",titles[0]);
  // ESP_LOGI("MENU", "%s",titles[1]);
  // menu_main.title = titles[0];
  // menu_main.subtitle = titles[1];
  // menu_main.menu_item_array = &menu_bluetooth;
}

uint8_t goto_sleep = false;
menu_ret menu_goto_sleep(void)
{
  ESP_LOGI("menu_goto_sleep", "True!");
  goto_sleep = true;
  while (true)
    ; // To avoid the function to try to render anything on the screen. it works. believe me. If you dont, write me to nick@dsd.dev :)
  return mret_none;
}

menu_ret menu_exit(void)
{
  return mret_exit;
}

// berlinDance() returns void, so it cannot sit in a menu_ret(*)(void) slot directly.
menu_ret menu_berlin_dance(void)
{
  berlinDance();
  return mret_none;
}

menu_ret menu_goto_main(void) 
{
  return mret_goto_main_menu;
}

// ------------------ Screensaver ------------------------------
#ifdef SCREENSAVER_MENU_ENABLED
static menu_ret menu_set_screensaver(uint16_t seconds)
{
  esp_err_t error;

  screensaver_set_timeout_sec(seconds);

  error = nvs_save_screensaver_secs(seconds);
  if (error != ESP_OK)
  {
    ESP_LOGE("MENU_SCREENSAVER", "could not save timeout: %s", esp_err_to_name(error));
  }
  else
  {
    ESP_LOGI("MENU_SCREENSAVER", "timeout set to %d sec", seconds);
  }

  return mret_goto_main_menu;
}

/* Row the cursor should land on when the screensaver menu opens. Picks the
   closest listed value, so a timeout that is not on the list - carried over
   from the older minutes-based NVS key, say - still highlights sensibly. */
uint8_t menu_screensaver_current(void)
{
  uint16_t current = screensaver_get_timeout_sec();
  uint8_t best = 0;
  uint32_t best_delta = 0xFFFFFFFFu;
  uint8_t i;

  for (i = 0; i < sizeof(screensaver_menu_seconds) / sizeof(screensaver_menu_seconds[0]); i++)
  {
    uint32_t delta = (current > screensaver_menu_seconds[i])
                         ? (uint32_t)(current - screensaver_menu_seconds[i])
                         : (uint32_t)(screensaver_menu_seconds[i] - current);
    if (delta < best_delta)
    {
      best_delta = delta;
      best = i;
    }
  }

  return best;
}

menu_ret menu_screensaver_off(void)
{
  return menu_set_screensaver(0);
}

menu_ret menu_screensaver_30sec(void)
{
  return menu_set_screensaver(30);
}

menu_ret menu_screensaver_1min(void)
{
  return menu_set_screensaver(60);
}

menu_ret menu_screensaver_10min(void)
{
  return menu_set_screensaver(600);
}

menu_ret menu_screensaver_30min(void)
{
  return menu_set_screensaver(1800);
}
#endif /* SCREENSAVER_MENU_ENABLED */

menu_ret menu_get_goto_sleep(void)
{
  if (goto_sleep)
  {
    goto_sleep = false;
    ESP_LOGI("menu_get_goto_sleep", "True!");
    return true;
  }
  return goto_sleep;
}

menu_ret menu_send_rgb_mode(uint8_t mode)
{
  rgb_mode_t led_mode;

  if (profile_effect(mode, &led_mode)!=ESP_OK) return mret_none;
  if (nvs_save_led_mode(led_mode)!=ESP_OK) return mret_none;
  rgb_publish(&led_mode, false);

  return mret_none;
}

/* Row the cursor should land on when the LED mode menu opens, so it shows the
   mode that is actually running. Kept in the same order as m_led_array. */
uint8_t menu_rgb_mode_current(void)
{
  rgb_mode_t led_mode;
  uint8_t i;

  rgb_mode_defaults(&led_mode);
  nvs_load_led_mode(&led_mode);

  for (i = 0; i < sizeof(menu_led_mode_values) / sizeof(menu_led_mode_values[0]); i++)
  {
    if (menu_led_mode_values[i] == led_mode.mode)
    {
      return i;
    }
  }

  return 0;
}

/* ------------------ LED brightness ------------------------------ */

static menu_ret menu_set_brightness(uint8_t percent)
{
  rgb_mode_t led_mode;

  rgb_mode_defaults(&led_mode);
  nvs_load_led_mode(&led_mode);

  led_mode.brightness = percent;

  if (nvs_save_led_mode(led_mode)!=ESP_OK) return mret_none;
  rgb_publish(&led_mode, false);

  ESP_LOGI("MENU_LED", "brightness set to %d%%", percent);

  /* Stay on this menu rather than returning to the top. The LEDs change as
     soon as the queue is read, so with this many levels the useful thing is to
     step through them and watch, not to walk back in for each one. "Back"
     leaves. */
  return mret_none;
}

/* Closest listed value, so a brightness set over the API to something that is
   not on the list still highlights the nearest row. */
static uint8_t menu_brightness_current(void)
{
  rgb_mode_t led_mode;
  uint8_t best = 0;
  uint16_t best_delta = 0xFFFFu;
  uint8_t i;

  rgb_mode_defaults(&led_mode);
  nvs_load_led_mode(&led_mode);

  for (i = 0; i < sizeof(menu_brightness_values) / sizeof(menu_brightness_values[0]); i++)
  {
    uint16_t delta = (led_mode.brightness > menu_brightness_values[i])
                         ? (uint16_t)(led_mode.brightness - menu_brightness_values[i])
                         : (uint16_t)(menu_brightness_values[i] - led_mode.brightness);
    if (delta < best_delta)
    {
      best_delta = delta;
      best = i;
    }
  }

  return best;
}

#define X(pct)                            \
  static menu_ret menu_brightness_##pct(void) \
  {                                       \
    return menu_set_brightness(pct);      \
  }
BRIGHTNESS_LEVELS
#undef X

// ToDo: Optimize this
menu_ret menu_rgb_mode_0(void)
{
  return menu_send_rgb_mode(0);
}

menu_ret menu_rgb_mode_1(void)
{
  return menu_send_rgb_mode(1);
}

menu_ret menu_rgb_mode_2(void)
{
  return menu_send_rgb_mode(2);
}

menu_ret menu_rgb_mode_3(void)
{
  return menu_send_rgb_mode(3);
}

menu_ret menu_rgb_mode_4(void)
{
  return menu_send_rgb_mode(4);
}

menu_ret menu_rgb_mode_layer_color(void)
{
  return menu_send_rgb_mode(RGB_MODE_LAYER_COLOR);
}

menu_ret menu_rgb_mode_key_color(void)
{
  return menu_send_rgb_mode(RGB_MODE_KEY_COLOR);
}
