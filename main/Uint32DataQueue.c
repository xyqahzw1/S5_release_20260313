#include "Uint32DataQueue.h"

static QueueHandle_t s_data_queue;

void queue_init(void) {
    s_data_queue = xQueueCreate(QUEUE_LEN, sizeof(uint32_t));
    configASSERT(s_data_queue);
}

bool queue_push(uint32_t sample, TickType_t timeout_ticks) {
    if (xQueueSend(s_data_queue, &sample, timeout_ticks) == pdPASS) {
        return true;
    }

    uint32_t discarded;
    if (xQueueReceive(s_data_queue, &discarded, 0) == pdPASS) {
        return xQueueSend(s_data_queue, &sample, 0) == pdPASS;
    }

    return false;
}

UBaseType_t queue_count(void) {
    return uxQueueMessagesWaiting(s_data_queue);
}

bool queue_pop(uint32_t *out_value, TickType_t timeout_ticks) {
    if (out_value == NULL) {
        return false;
    }
    return xQueueReceive(s_data_queue, out_value, timeout_ticks) == pdPASS;
}

bool queue_drop_oldest(TickType_t timeout_ticks) {
    uint32_t discarded;
    return xQueueReceive(s_data_queue, &discarded, timeout_ticks) == pdPASS;
}

bool queue_clear(void) {
    return xQueueReset(s_data_queue) == pdPASS;
}

uint32_t queue_average(void) {
    UBaseType_t count = uxQueueMessagesWaiting(s_data_queue);
    if (count == 0) {
        return 0;
    }

    uint64_t sum = 0;
    uint32_t min_value = UINT32_MAX;
    uint32_t max_value = 0;
    for (UBaseType_t i = 0; i < count; ++i) {
        uint32_t value;
        if (xQueueReceive(s_data_queue, &value, 0) == pdPASS) {
            sum += value;
            if (value < min_value) {
                min_value = value;
            }
            if (value > max_value) {
                max_value = value;
            }
            xQueueSend(s_data_queue, &value, 0); // 放回队列，保持内容
        }
    }
    if (count <= 2) {
        return (uint32_t)(sum / (uint64_t)count);
    }
    uint64_t trimmed_sum = sum - min_value - max_value;
    return (uint32_t)(trimmed_sum / (uint64_t)(count - 2));
}

uint32_t queue_median(void) {
    UBaseType_t count = uxQueueMessagesWaiting(s_data_queue);
    if (count == 0) {
        return 0;
    }

    uint32_t values[QUEUE_LEN];
    UBaseType_t collected = 0;

    for (UBaseType_t i = 0; i < count; ++i) {
        uint32_t value;
        if (xQueueReceive(s_data_queue, &value, 0) == pdPASS) {
            if (collected < QUEUE_LEN) {
                values[collected++] = value;
            }
            xQueueSend(s_data_queue, &value, 0);
        }
    }

    if (collected == 0) {
        return 0;
    }

    for (UBaseType_t i = 1; i < collected; ++i) {
        uint32_t key = values[i];
        int j = (int)i - 1;
        while (j >= 0 && values[j] > key) {
            values[j + 1] = values[j];
            --j;
        }
        values[j + 1] = key;
    }

    if (collected & 1U) {
        return values[collected / 2];
    }

    uint64_t mid_sum = (uint64_t)values[(collected / 2) - 1] + (uint64_t)values[collected / 2];
    return (uint32_t)(mid_sum / 2U);
}
