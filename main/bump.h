#ifndef BUMP
#define BUMP
#include "ADS1115.h"
#include "relay.h"
#include "mydelay.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
extern uint16_t bump_temp;
void extract();
void extract2();
#endif
