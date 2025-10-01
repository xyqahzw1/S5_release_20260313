#ifndef __HX711_H
#define __HX711_H

#include "driver/gpio.h"
#include "esp_log.h"
#include "mydelay.h"

#define HX711_TAG "HX711"

#define HX711_SCK_PIN 10  
#define HX711_DOUT_PIN 9


extern uint32_t ref_num;//初始值
extern uint32_t calibration;//校正系数，用于将电桥输出的电压映射到质量
void HX711_init();
uint32_t HX711_Read();
uint16_t getContactPressureAD();
void getPressureHX711BaseLine();
uint32_t getContactPressureUint32T();       // 专门验证传感器数据范围的函数；
void set_cali(uint32_t num);
void set_zero();
void show_cali();
#endif