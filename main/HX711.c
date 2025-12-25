#include "HX711.h"
#include "esp_log.h"
#include "freertos/semphr.h"



uint32_t ref_num=0;
uint32_t calibration=1;
extern uint32_t pressureHX711BaseLine;

static SemaphoreHandle_t s_hx711_mutex = NULL;
static StaticSemaphore_t s_hx711_mutex_buf;
static uint32_t s_last_raw = 0;
static bool s_last_raw_valid = false;

#define HX711_DATA_READY_TIMEOUT pdMS_TO_TICKS(120)

static bool hx711_wait_for_data(TickType_t timeout_ticks)
{
    TickType_t start = xTaskGetTickCount();
    while (gpio_get_level(HX711_DOUT_PIN) == 1)
    {
        if (timeout_ticks != portMAX_DELAY && (xTaskGetTickCount() - start) >= timeout_ticks)
        {
            return false;
        }
        vTaskDelay(1);
    }
    return true;
}


void HX711_init(){
    gpio_config_t io_conf;

    io_conf.intr_type = GPIO_INTR_DISABLE;   // 不使用中断
    io_conf.pin_bit_mask = (1ULL << HX711_SCK_PIN);  // 设置引脚 0
    io_conf.mode = GPIO_MODE_OUTPUT;         // 设置为输出模式
    io_conf.pull_up_en = GPIO_PULLUP_DISABLE; // 不启用上拉
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE; // 不启用下拉
    gpio_config(&io_conf);                   // 配置引脚
    
    gpio_set_level(HX711_SCK_PIN, 1);  // 设置为高电平


    // 配置 HX711_DOUT 引脚（GPIO 1）为输入，并启用上拉
    io_conf.pin_bit_mask = (1ULL << HX711_DOUT_PIN);  // 设置引脚 1
    io_conf.mode = GPIO_MODE_INPUT;        // 设置为输入模式
    io_conf.pull_up_en = GPIO_PULLUP_ENABLE; // 启用上拉
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE; // 不启用下拉
    gpio_config(&io_conf);                // 配置引脚

    delay_ms(100);
    if (s_hx711_mutex == NULL)
    {
        s_hx711_mutex = xSemaphoreCreateMutexStatic(&s_hx711_mutex_buf);
        configASSERT(s_hx711_mutex);
    }

    uint32_t init_sample = 0;
    if (HX711_Read(&init_sample))
    {
        ref_num = init_sample;
    }
    else
    {
        ESP_LOGW(HX711_TAG, "HX711 initial read timed out; using default baseline %lu", (unsigned long)ref_num);
    }


    // 此处可以添加 HX711 读取数据的逻辑
}

bool HX711_Read(uint32_t *out_value) {
    if (out_value == NULL)
    {
        return false;
    }
    if (s_hx711_mutex == NULL)
    {
        s_hx711_mutex = xSemaphoreCreateMutexStatic(&s_hx711_mutex_buf);
        configASSERT(s_hx711_mutex);
    }

    if (xSemaphoreTake(s_hx711_mutex, portMAX_DELAY) != pdPASS)
    {
        ESP_LOGE(HX711_TAG, "Failed to take HX711 mutex");
        *out_value = s_last_raw;
        return false;
    }

    uint32_t count = 0;

    gpio_set_level(HX711_SCK_PIN, 0);
    delay_us(1);

    if (!hx711_wait_for_data(HX711_DATA_READY_TIMEOUT))
    {
        if (!s_last_raw_valid)
        {
            ESP_LOGE(HX711_TAG, "HX711 data not ready within timeout");
        }
        else
        {
            ESP_LOGW(HX711_TAG, "HX711 data ready timeout; using last sample");
        }
        gpio_set_level(HX711_SCK_PIN, 0);
        delay_us(1);
        *out_value = s_last_raw;
        xSemaphoreGive(s_hx711_mutex);
        return false;
    }

    gpio_set_level(HX711_DOUT_PIN, 1);

    for (uint8_t i = 0; i < 24; i++)
    {
        gpio_set_level(HX711_SCK_PIN, 1);
        count = (count << 1);
        delay_us(1);
        gpio_set_level(HX711_SCK_PIN, 0);
        if (gpio_get_level(HX711_DOUT_PIN) == 1)
        {
            count++;
        }
        delay_us(1);
    }

    gpio_set_level(HX711_SCK_PIN, 1);
    count ^= 0x800000;
    delay_us(1);
    gpio_set_level(HX711_SCK_PIN, 0);

    s_last_raw = count;
    s_last_raw_valid = true;

    *out_value = s_last_raw;
    xSemaphoreGive(s_hx711_mutex);
    return true;
}

bool getPressureHX711BaseLine(uint32_t *out_value){
    uint32_t baseline = 0;   // 获取初始状态下的HX711传感器数值；
    bool ok = HX711_Read(&baseline);
    if (ok)
    {
        pressureHX711BaseLine = baseline;
        ESP_LOGI("Yang", "HX711零点值 : %lu", pressureHX711BaseLine);
    }
    else
    {
        ESP_LOGW("Yang", "HX711 baseline read failed; keeping previous value %lu", pressureHX711BaseLine);
    }
    if (out_value)
    {
        *out_value = pressureHX711BaseLine;
    }
    return ok;
}

bool getContactPressureAD(uint16_t *out_value){
    if (out_value == NULL)
    {
        return false;
    }
    // ESP_LOGE("STRAIN","result should be %f",(float)(HX711_Read(i)-ref_num[i])/calibration[i]);
    // return (((float)HX711_Read()-(float)ref_num)/calibration);
    uint32_t raw_value = 0;
    bool ok = HX711_Read(&raw_value);
    int64_t pressureSensorValue = (int64_t)raw_value - (int64_t)(pressureHX711BaseLine) + (1ll << 17) + (1ll << 16);    // 在有符号的情况下，将32位的数据的0位对应到1<<31
    *out_value = (uint16_t)(((uint64_t)(pressureSensorValue)) >> 2);          // 接下来对数据进行压缩，应该是将0位置数据压缩到2^15；
    // 传感器读取的值是一个uint32，首先对其进行平移，然后对数据范围进行压缩。
    return ok;
}

bool getContactPressureUint32T(uint32_t *out_value){
    return HX711_Read(out_value);
}


void set_cali(uint32_t num){
    calibration=num;
    ESP_LOGE("STRAIN","calibration is %ld",calibration);
}

bool set_zero(){
    uint32_t zero_point = 0;
    bool ok = HX711_Read(&zero_point);
    if (ok)
    {
        ref_num = zero_point;
    }
    else
    {
        ESP_LOGW("STRAIN", "Failed to capture HX711 zero point; keeping previous value %lu", (unsigned long)ref_num);
    }
    return ok;

}
void show_cali(){
    ESP_LOGE("STRAIN","calibration is %ld",calibration);
}
