"""Compile production profile, macro and report code with an in-memory NVS adapter."""
from pathlib import Path
import tempfile, subprocess, re, os
root=Path(__file__).resolve().parents[1]
def text(path):return (root/path).read_text()
def extract(file,a,b):
    s=text(file)
    i=s.index(a)
    return s[i:s.index(b,i)+len(b)]+'\n'
macros=['MATRIX_ROWS','MATRIX_COLS','KEYMAP_COLS','MACRO_LEN','MOD_LED_BYTES','REPORT_LEN',
        'USER_MACRO_NAME_LEN','MACRO_BASE_VAL','MACRO_HOLD_MAX_VAL','MAX_LAYOUT_NAME_LENGTH',
        'MAX_LAYER','ENCODER_SIZE','GESTURE_SIZE']
config=text('main/keyboard_config.h')
keymaps='components/nvsfuncs/include/nvs_keymaps.h'
types=''.join(re.search('^#define '+m+r'\s+.*$',config,re.M)[0]+'\n' for m in macros)
types+=extract(keymaps,'typedef struct dd_layer_str','} dd_layer;')
for k in ('TD_NAME_LENGTH','MT_NAME_LENGTH','LK_NAME_LENGTH'):
    types+=re.search('^#define '+k+r'\s+.*$',text(keymaps),re.M)[0]+'\n'
types+='#define TAPDANCE_LEN 6\n'
for k in ('dd_tapdance','dd_modtap','dd_leaderkey'):
    types+=extract(keymaps,'typedef struct '+k+'_str','} '+k+';')
types+=extract(keymaps,'typedef struct dd_macros_str','} dd_macros_static;')
types+=extract('components/rgb_led/include/rgb_led.h','enum\n{','RGB_MODE_HEATMAP = 14,\n};')
types+=extract('components/rgb_led/src/rgb_led.c','void hsv2rgb(', '\n}')
types+=extract('components/rgb_led/include/rgb_led.h','typedef struct rgb_mode_t','}rgb_mode_t;')
types+=extract('main/server_nvs.h','typedef struct { uint8_t r, g, b;', '} dd_palette;')
with tempfile.TemporaryDirectory() as tmp:
    wd=Path(tmp)
    (wd/'sys').mkdir()
    (wd/'sys/lock.h').write_text('typedef int _lock_t;\n#define _lock_acquire(x) ((void)(x))\n#define _lock_release(x) ((void)(x))\n')
    (wd/'model.h').write_text(types)
    (wd/'effect_names.inc').write_text(
        extract('components/menu/src/menu.c','static const char menu_led_mode[','};')+
        extract('components/menu/src/menu.c','static const uint8_t menu_led_mode_values[]','};'))
    # Exercise the production HID descriptor, queue adapter and Bluetooth report path offline.
    hid=text('components/ble/include/hid_dev.h')+'\n'+text('components/ble/include/hidd_le_prf_int.h')
    mouse_defines=('HID_RPT_ID_KEY_IN','HID_RPT_ID_MOUSE_IN','HID_MOUSE_IN_RPT_LEN','HID_REPORT_TYPE_INPUT',
                   'HID_PROTOCOL_MODE_BOOT','HID_PROTOCOL_MODE_REPORT','HIDD_LE_REPORT_MAP_MAX_LEN')
    mouse=''.join(re.search('^#define '+m+r'\s+.*$',hid+'\n'+config,re.M)[0]+'\n'
                  for m in (*mouse_defines,'MATRIX_ROWS','MATRIX_COLS','KEYMAP_COLS','MACRO_LEN','REPORT_COUNT_BYTES'))
    mouse+=extract('components/ble/hid_device_le_prf.c','static const uint8_t hidReportMap[]','};')
    handlers=text('main/keypress_handles.c')
    begin=handlers.index('#include "mouse_report.h"')
    end=handlers.index('\n}',handlers.index('static void mouse_reset(void)',begin))
    mouse+=handlers[begin:end+2]+'\n'
    mouse+=extract('components/ble/hid_dev.c','void hid_dev_send_report(', '\n}')
    (wd/'mouse_device.inc').write_text(mouse)
    def run(*args):
        return subprocess.run(args,cwd=wd,check=True,capture_output=True,text=True).stdout
    try:
        run('gcc','-std=c11','-Wall','-Werror','-fsanitize=address,undefined','-no-pie',
            str(root/'tests/hosts.c'),'-o','hosts')
        print(run('./hosts'))
        (wd/'esp_timer.h').touch()
        run('gcc','-std=c11','-Wall','-Werror','-fsanitize=address,undefined','-no-pie',
            '-I',str(wd),'-I',str(root/'components/ble/include'),
            str(root/'tests/forget.c'),'-o','forget')
        print(run('./forget'))
        levels=extract('components/menu/src/menu.c','#define BRIGHTNESS_LEVELS','#undef X')
        levels=levels.split('#define X(pct)')[0]
        levels+='#define X(pct) pct,\nstatic const uint8_t menu_brightness_values[]={BRIGHTNESS_LEVELS};\n#undef X\n'
        (wd/'brightness.inc').write_text(levels+''.join(
            extract('components/menu/src/menu.c',signature+'\n{','\n}')
            for signature in (
                'static int pick_led_level(int current,int saved)',
                'static void brightness_feedback(const char *title,int value,bool saved)',
                'static menu_ret menu_set_brightness(uint8_t percent)',
                'static menu_ret menu_contrast(void)')))
        run('gcc','-std=c11','-Wall','-Werror','-fsanitize=address,undefined','-no-pie',
            '-I',str(wd),str(root/'tests/brightness.c'),'-o','brightness')
        print(run('./brightness'))
        run('gcc','-std=c11','-g','-O0','-no-pie','-Wall','-Werror','-Wno-unused-function',
            '-fsanitize=address,undefined','-fno-sanitize-recover=all',
            '-I',str(wd),'-I',str(root/'main'),str(root/'tests/mouse.c'),'-o','mouse')
        print(run('./mouse'))
        station=text('main/wifi_handles.c')
        (wd/'station.inc').write_text(station[station.index('typedef enum { USE_SETUP'):station.index('static void wifi_init_softap')])
        run('gcc','-std=c11','-g','-O0','-no-pie','-Wall','-Werror','-Wno-unused-variable',
            '-fsanitize=address,undefined','-fno-sanitize-recover=all',
            '-I',str(wd),'-I',str(root/'main'),str(root/'tests/networks.c'),'-o','networks')
        print(run('./networks').splitlines()[-1])
        run('gcc','-std=c11','-fanalyzer','-Wall','-Werror','-Wno-unused-function',
            '-I',str(wd),'-I',str(root/'main'),'-c',str(root/'tests/unit.c'),'-o','analysis.o')
        api=[]
        if os.environ.get('DD_HOST_CJSON'):
            cjson=Path(os.environ['DD_HOST_CJSON']).resolve()
            (wd/'oled_tasks.h').touch()
            (wd/'in_range.inc').write_text(extract('main/beta_api.inc','static bool in_range(', '\n}'))
            run('gcc','-std=c11','-g','-O0','-fsanitize=address,undefined','-c',str(cjson/'cJSON.c'),'-o','json.o')
            api=['-DDD_TEST_BEHAVIOR_API','-I',str(cjson),'json.o','-lm']
        run('gcc','-std=c11','-g','-O0','-no-pie','-Wall','-Werror','-Wno-unused-function',
            '--coverage','-fsanitize=address,undefined','-fno-sanitize-recover=all',
            '-I',str(wd),'-I',str(root/'main'),str(root/'tests/unit.c'),*api,'-o','unit')
        # Compile the real I²C drivers and display callbacks against a fake bus.
        for header in ('driver/i2c.h','freertos/FreeRTOS.h','freertos/semphr.h','esp_log.h'):
            (wd/header).parent.mkdir(exist_ok=True)
            (wd/header).touch()
        (wd/'panel.inc').write_text(
            extract('components/oled/oled_tasks.c','static i2c_bus_handle_t panel_bus;', 'return oled_online();\n}')+
            extract('components/oled/u8g2_esp32_hal.c','uint8_t u8g2_esp32_i2c_byte_cb(', '} // u8g2_esp32_i2c_byte_cb'))
        (wd/'wave_handlers.inc').write_text(
            extract('main/gesture_handles.c','static dd_wave_state wave;', '// How to process gesture activity'))
        (wd/'sensor.inc').write_text(
            extract('main/gesture_handles.c','static i2c_bus_handle_t sensor_bus;', 'static uint8_t consecutive;')+
            extract('main/gesture_handles.c','bool gesture_online(void)', 'return gesture_online();\n}'))
        run('gcc','-std=c11','-g','-O0','-no-pie','-Wall','-Werror','-Wno-unused-function',
            '-Wno-unused-variable','-fsanitize=address,undefined','-fno-sanitize-recover=all',
            '-I',str(wd),'-I',str(root/'components/bus/include'),'-I',str(root/'components/apds9960/include'),
            str(root/'tests/peripherals.c'),'-lm','-o','peripherals')
        print(run('./peripherals'))
        (wd/'dashboard.inc').write_text(extract('components/oled/oled_tasks.c',
            'static portMUX_TYPE banner_mux=', 'u8g2_SendBuffer(&u8g2);\n}'))
        run('gcc','-std=c11','-g','-O0','-no-pie','-Wall','-Werror',
            '-fsanitize=address,undefined','-fno-sanitize-recover=all',
            '-I',str(wd),'-I',str(root/'main'),'-I',str(root/'components/oled/include'),
            str(root/'tests/dashboard.c'),'-o','dashboard')
        print(run('./dashboard'))
        # Exercise the real scanner, queue handling and diagnostic transitions.
        for header in ('esp_err.h','freertos/queue.h'):
            (wd/header).touch()
        (wd/'keyboard_config.h').write_text(''.join(
            re.search('^#define '+m+r'\b.*$',config,re.M)[0]+'\n'
            for m in ('DEBOUNCE','COL2ROW','LK_MAX_KEYS')))
        scanner='components/keys/src/keys.c'
        (wd/'light_inputs.inc').write_text(extract('main/light_shortcuts.h','enum {','return lighting;\n}'))
        (wd/'dispatch.inc').write_text(
            extract('components/rotary_encoder/include/rotary_encoder.h','typedef enum','} encoder_state_t;')+
            extract('main/keypress_handles.c','void dd_keyboard_tap(', '\n}')+
            extract('components/rotary_encoder/src/rotary_encoder_pcnt_ec11.c','void encoder_command(', '\n}')+
            extract('main/keypress_handles.c','static dd_behavior_state pending_behavior;', '\n}\n\n#endif')
            .rsplit('#endif',1)[0].replace('void keys_get_report_from_event(', 'static void dispatch_key('))
        (wd/'input.inc').write_text(
            extract('components/ble/hal_ble.c','static uint32_t input_epoch;', 'applied = current;\n    return true;\n}')+
            extract('main/owner.inc','void dd_test_begin(bool active)','bool dd_testing(void){return dd_input_test(0);}')+
            extract(scanner,'typedef enum {','} keys_basic_fsm_t;')+
            extract(scanner,'#define STATE_MATRIX_STATE_MASK','\n}')+
            extract(scanner,'void init_event_struct(', 'memcpy(event->lk_seq_array,lk_array, (size_t)LK_MAX_KEYS);\n}')+
            extract(scanner,'void scan_matrix(', '\n}')+
            extract('components/keys/src/keys_task.c','static uint32_t scan_epoch;', 'scan_matrix(*config, key_event_to_queue);\n}')+
            extract('main/keypress_handles.c','static void dd_press_or_release(', '\n}')+
            extract('main/deepdeck_tasks.c','static void process_key_events(', '\n}'))
        run('gcc','-std=c11','-g','-O0','-no-pie','-Wall','-Werror','-Wno-unused-function',
            '-Wno-unused-variable','-fsanitize=address,undefined','-fno-sanitize-recover=all',
            '-I',str(wd),'-I',str(root/'main'),'-I',str(root/'components/keys/include'),
            str(root/'tests/key_queue.c'),'-o','key_queue')
        print(run('./key_queue'))
        print(run('./unit'))
        # GCC prefixes the notes file when the test links an extra object.
        unit_notes=next(wd.glob('*unit.gcno')).name
        for section in run('gcov','-b',unit_notes).split('\n\n'):
            if any(f in section for f in ('profile_core.h','profile_store.inc','report.h','macro_lookup.h','effects.h','wifi_retry.h','waves.h','lighting_menu.inc')):
                print(section.replace(str(root)+'/', ''))
                assert float(re.search('Lines executed:([0-9.]+)',section)[1])>=90
    except subprocess.CalledProcessError as error:
        print(error.stdout,error.stderr)
        raise
