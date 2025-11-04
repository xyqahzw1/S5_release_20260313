#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#define QUEUE_LEN 32

void queue_init(void);
bool queue_push(uint32_t sample, TickType_t timeout_ticks);
UBaseType_t queue_count(void);
bool queue_pop(uint32_t *out_value, TickType_t timeout_ticks);
bool queue_drop_oldest(TickType_t timeout_ticks);
bool queue_clear(void);
uint32_t queue_average(void);
uint32_t queue_median(void);
