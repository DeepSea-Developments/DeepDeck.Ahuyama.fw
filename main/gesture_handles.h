/**
 * @file gesture_handles.h
 * @author Mauro (mauriciop@dsd.dev)
 * @brief 
 * @version 0.1
 * @date Feb 2023
 * 
 * @copyright Copyright (c) 2022
 * 
 */

#ifndef MAIN_GESTURE_HANDLES_H_
#define MAIN_GESTURE_HANDLES_H_

#include <stdio.h>
#include "esp_log.h"
#include "apds9960.h"

#include "nvs_funcs.h"
#include "key_definitions.h"
#include "keyboard_config.h"

//#define APDS9960_VL_IO                       (gpio_num_t)19

#define INTERRUPT_GPIO 19
#define APDS9960_INT_PIN     19
#define GPIO_INPUT_PIN_SEL  (1ULL<<APDS9960_INT_PIN)
#define ESP_INTR_FLAG_DEFAULT 0
#define LONG_TIME 0xffff
extern TaskHandle_t xGesture;
extern TaskHandle_t xOledTask;
extern SemaphoreHandle_t xSemaphore;

bool gesture_online(void);
bool gesture_blocked(void);
#ifdef DD_BENCH_USB
unsigned gesture_probe(void);
#endif
bool gesture_service(void);
void apds9960_init(i2c_bus_handle_t *i2cbus);
void gesture_tick(void);
void gesture_knob(void);
void dd_wave_log(unsigned event);
#ifdef DD_BENCH_USB
bool gesture_simulate(unsigned direction);
#endif
void read_gesture(void);
void gesture_command(uint8_t command, uint16_t gesture_commands[GESTURE_SIZE]);

void proximity_wake_set(bool enabled, uint8_t threshold);
void proximity_wake_get(bool *enabled, uint8_t *threshold);
void proximity_wake_load(void);
void gesture_proximity_wake_check(void);
#endif /* MAIN_GESTURE_HANDLES_H_ */
