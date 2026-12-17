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
    def run(*args):
        return subprocess.run(args,cwd=wd,check=True,capture_output=True,text=True).stdout
    try:
        run('gcc','-std=c11','-fanalyzer','-Wall','-Werror','-Wno-unused-function',
            '-I',str(wd),'-I',str(root/'main'),'-c',str(root/'tests/unit.c'),'-o','analysis.o')
        run('gcc','-std=c11','-g','-O0','-no-pie','-Wall','-Werror','-Wno-unused-function',
            '--coverage','-fsanitize=address,undefined','-fno-sanitize-recover=all',
            '-I',str(wd),'-I',str(root/'main'),str(root/'tests/unit.c'),'-o','unit')
        # Compile the real I²C drivers and display callbacks against a fake bus.
        for header in ('driver/i2c.h','freertos/FreeRTOS.h','freertos/semphr.h','esp_log.h'):
            (wd/header).parent.mkdir(exist_ok=True)
            (wd/header).touch()
        (wd/'panel.inc').write_text(
            extract('components/oled/oled_tasks.c','static i2c_bus_handle_t panel_bus;', 'return oled_online();\n}')+
            extract('components/oled/u8g2_esp32_hal.c','uint8_t u8g2_esp32_i2c_byte_cb(', '} // u8g2_esp32_i2c_byte_cb'))
        (wd/'sensor.inc').write_text(
            extract('main/gesture_handles.c','static i2c_bus_handle_t sensor_bus;', 'static uint8_t consecutive;')+
            extract('main/gesture_handles.c','bool gesture_online(void)', 'return gesture_online();\n}'))
        run('gcc','-std=c11','-g','-O0','-no-pie','-Wall','-Werror','-Wno-unused-function',
            '-Wno-unused-variable','-fsanitize=address,undefined','-fno-sanitize-recover=all',
            '-I',str(wd),'-I',str(root/'components/bus/include'),'-I',str(root/'components/apds9960/include'),
            str(root/'tests/peripherals.c'),'-lm','-o','peripherals')
        print(run('./peripherals'))
        print(run('./unit'))
        for section in run('gcov','-b','unit.gcno').split('\n\n'):
            if any(f in section for f in ('profile_core.h','profile_store.inc','report.h','macro_lookup.h','effects.h','wifi_retry.h')):
                print(section.replace(str(root)+'/', ''))
                assert float(re.search('Lines executed:([0-9.]+)',section)[1])>=90
    except subprocess.CalledProcessError as error:
        print(error.stdout,error.stderr)
        raise
