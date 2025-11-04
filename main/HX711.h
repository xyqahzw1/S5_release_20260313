#ifndef __HX711_H
#define __HX711_H

#include "driver/gpio.h"
#include "esp_log.h"
#include "mydelay.h"
#include <stdbool.h>

#define HX711_TAG "HX711"

#define HX711_SCK_PIN 10  
#define HX711_DOUT_PIN 9


extern uint32_t ref_num;//初始值
extern uint32_t calibration;//校正系数，用于将电桥输出的电压映射到质量
void HX711_init(void);
bool HX711_Read(uint32_t *out_value);
bool getContactPressureAD(uint16_t *out_value);
bool getPressureHX711BaseLine(uint32_t *out_value);
bool getContactPressureUint32T(uint32_t *out_value);       // 专门验证传感器数据范围的函数；
void set_cali(uint32_t num);
bool set_zero(void);
void show_cali(void);
#endif
