#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_bt.h"

#include "esp_gap_ble_api.h"
#include "esp_gatts_api.h"
#include "esp_bt_main.h"
#include "gatts_table_creat_demo.h"
#include "mybluetooth.h"

#include <stdio.h>
#include "driver/i2c.h"

#include "HX711.h"
#include "ADS1115.h"

#include "relay.h"
#include "bump.h"
#include "OLED.h"
#include "mydelay.h"

#define APPMAIN_TAG "MAIN"
#define SWITCH_GPIO 40
// #define LED_GPIO 38
// #define LED_GPIO2 39


// #define OLED_I2C    I2C_NUM_1
// #define OLED_SCL    39
// #define OLED_SDA    38
// #define OLED_ADD    0x78
// #define OLED_SPEED  400000

int switch_state;
// 创建一个file
// uint16_t heart_rate_handle_table[HRS_IDX_NB];

TaskHandle_t *pTask1 = NULL;
TaskHandle_t *pTask2 = NULL;
TaskHandle_t *pTask3 = NULL;
// TaskHandle_t *pTask4 = NULL;
// TaskHandle_t *pTask5 = NULL;
bool notify_flag = false;

uint8_t start_buf[13] = {0xFF, 0, 0, 0xFA, 0, 0, 0xFA, 0, 0, 0xFA, 0, 0, 0xFE};
uint8_t end_buf[13] = {0xFF, 0, 0, 0xFC, 0, 0, 0xFC, 0, 0, 0xFC, 0, 0, 0xFE};

int led_state = 0; // 0常灭 1常亮 2闪烁
int led_top=0;
bool detection_start = 0;
// 发送数据计数器
uint16_t send_count = 0;
uint32_t threshold = 1000; // 修改这个值以判断触摸传感器有没有接触到皮肤
// 在这里采集数据并发送通知
uint32_t pressureHX711BaseLine = 0; // 用于校准压力传感器的示数

static void get_val(void *arg)
{
    uint8_t buf1[13] = {0}; // 包头+1个气压传感器数值+光学位移传感器数值+接触压力传感器数值+数据发送次数+包尾
    buf1[0] = 0xFF;
    buf1[3] = 0xFB;
    buf1[6] = 0xFB;
    buf1[9] = 0xFB;
    buf1[12] = 0xFE;
    uint8_t buf[130]={0};
    // uint16_t temp[4];
    // unsigned char *ptr;
    uint16_t temp = 0;
    // int temp3=0;
    TickType_t xLastWakeTime;
    // TickType_t endtime;
    bool need_send=0;
    while (1)
    {
        xLastWakeTime = xTaskGetTickCount();
        if (notify_flag == true)
        {

            // ESP_LOGI(APPMAIN_TAG, "MPU use %lu ", pdTICKS_TO_MS(end_ticks-start_ticks));
            bump_temp =ADS1115_ReadVoltage(3);
            buf1[1] = (bump_temp >> 8) & 255;
            buf1[2] = bump_temp & 255; // 两个字节用来描述气泵的压力；
            //endtime=xTaskGetTickCount();
            //ESP_LOGI("TIMEUSE1", "%lu", pdTICKS_TO_MS(endtime-xLastWakeTime));
            //ESP_LOGI("PRESSURE", "%u", bump_temp);
            // vTaskDelay(pdMS_TO_TICKS(25));
            temp = ADS1115_ReadVoltage(0);
            buf1[4] = (temp >> 8) & 255;
            buf1[5] = temp & 255; // 两个字节用来描述光学传感器的位置；
            // ESP_LOGI("RAY","%u",temp);
            //endtime=xTaskGetTickCount();
            //ESP_LOGI("TIMEUSE2", "%lu", pdTICKS_TO_MS(endtime-xLastWakeTime));
            // ESP_LOGI("PRESSURE","%f",ref_num);
            uint16_t contactPressureADVal = getContactPressureAD();
            buf1[7] = (contactPressureADVal >> 8) & 255;
            buf1[8] = contactPressureADVal & 255; // 两个字节用来描述接触传感器的压力；
            //   ESP_LOGI("PRESSURE","%f",ref_num);
            //endtime=xTaskGetTickCount();
            //ESP_LOGI("TIMEUSE3", "%lu", pdTICKS_TO_MS(endtime-xLastWakeTime));
            buf1[10] = (send_count >> 8) & 255;
            buf1[11] = send_count & 255;          // 将发送次数作为两个字节进行发送。
            
            // 发送数据
            if (connected&&need_send)
            {
                esp_ble_gatts_set_attr_value(profile_handle_table[IDX_CHAR_VAL_A], 1, (const uint8_t *) buf);
                esp_ble_gatts_send_indicate(heart_rate_profile_tab[0].gatts_if, heart_rate_profile_tab[0].conn_id,
                                            profile_handle_table[IDX_CHAR_VAL_A], sizeof(buf), buf, false);
            }
            memcpy(&buf[13*(send_count%10)],buf1,sizeof(buf1));
            send_count++;
            // send_count%=13;
            need_send=(send_count%10==0);
            // ESP_LOGI("NEEDSEND","%d",send_count);
            // if (send_count>=100){
            //     notify_flag=false;
            // }
        }

        
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(8));
    }
}

void led_control_task(void *pvParam)
{
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xBlinkInterval = pdMS_TO_TICKS(100); // 闪烁周期 50ms
    // bool current_state = false;

    while (1)
    {
        xLastWakeTime = xTaskGetTickCount();

        OLED_DrawBar(led_top,3);
        OLED_Update();

        // 固定周期执行（50ms）
        
        vTaskDelayUntil(&xLastWakeTime, xBlinkInterval);
    }
}

void pressure_detection(void *pvParam)
{
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xBlinkInterval = pdMS_TO_TICKS(100);

    uint16_t const pressureBaseLineADVal = 49152;
    uint16_t const pressureBaseLineADLowLimit = pressureBaseLineADVal - 16000; // 低于下限就是压得太深的情况，3000是目前给定的阈值，可以修改；
    uint16_t const pressureBaseLineADHighLimit = pressureBaseLineADVal - 12000; // 高于上限就是压得太浅的情况，1000是目前给定的阈值，可以修改；

    OLED_DrawLine(127*pressureBaseLineADLowLimit/70000,2);
    OLED_DrawLine(127*pressureBaseLineADHighLimit/70000,2);

    while (1)
    {
        xLastWakeTime = xTaskGetTickCount();

        if (detection_start == 0)
        {
            led_state = 0;
            vTaskDelayUntil(&xLastWakeTime, xBlinkInterval);
            continue;
        }
        // float pressure=get_weight();
        //  uint32_t pressure = get_weightuint32_t();
        uint16_t pressure = getContactPressureAD();

        ESP_LOGI("HX711", "%u", pressure);
        // led_state=1;
        

        

        led_top=MIN(127,127*(pressure)/(70000));
        if (pressure > pressureBaseLineADLowLimit && pressure <= pressureBaseLineADHighLimit)
        {
            led_state = 1;       // 代表接触压力处在合适的状态，灯光常亮；
        }
        else if (pressure <= pressureBaseLineADLowLimit)
        {
            led_state = 2;       // 代表接触压力过大，灯光闪烁；
        }
        else
        {
            led_state = 0;       // 代表接触压力过小，灯光熄灭；
        }
        // ESP_LOGI("TIMEUSE", "%lu", pdTICKS_TO_MS(xTaskGetTickCount()-xLastWakeTime));
        vTaskDelayUntil(&xLastWakeTime, xBlinkInterval);
    }
}

// static void ble_start_task(void *arg)
// {
// }

// static void ble_end_task(void *arg)
// {
// }

void init()
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << SWITCH_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE};
    gpio_config(&io_conf);


}

void app_main(void)
{
    esp_err_t ret;
    // 初始化应变传感器或ADS1115

    init();

    HX711_init();

    i2c_master_init();
    ADS1115_SetGain(GAIN_TWO);
    ADS1115_SetCompQue(COMPQUE_NONE);
    ADS1115_SetCompLat(COMPLAT_NONLAT);
    DADS1115_SetCompPol(COMPPOL_LOW);
    ADS1115_SetCompMode(COMPMODE_TRAD);
    ADS1115_SetRate(RATE_475);

    OLED_Init(OLED_I2C, OLED_ADD, OLED_SCL, OLED_SDA, OLED_SPEED);

    /* Initialize NVS. */
    ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    ESP_ERROR_CHECK(esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT));
    // 初始化蓝牙
    ble_init();
    delay_ms(500);

    relays_init();
    delay_ms(500);
    // 继电器12关,泵开直到检测到压强为-40kpa
    extract();

    // 创建数据发送任务

    xTaskCreate(pressure_detection, "pressure_detection", 8192, NULL, 5, pTask1);
    xTaskCreate(led_control_task, "led_control", 8192, NULL, 5, pTask2);
    xTaskCreate(get_val, "get_val", 8192, NULL, 10, pTask3);

    ESP_LOGE("1", "1");
    while (1)
    {
        switch_state = gpio_get_level(SWITCH_GPIO);
        if (switch_state == 0)
        {
            delay_ms(20);
            if (switch_state == 0)
            {
                detection_start = 1;
                ESP_LOGI("BUTTON", "pressed");
                getPressureHX711BaseLine(); // 按按钮的时候读取称重传感器的值用于校正, 0位置强行对齐到49152。
                esp_ble_gatts_set_attr_value(profile_handle_table[IDX_CHAR_VAL_A], 1,  (const uint8_t *)start_buf);
                esp_ble_gatts_send_indicate(heart_rate_profile_tab[0].gatts_if, heart_rate_profile_tab[0].conn_id,
                                            profile_handle_table[IDX_CHAR_VAL_A], sizeof(start_buf), start_buf, false);
                TickType_t start = xTaskGetTickCount();
                TickType_t end = xTaskGetTickCount();
                while (1)
                {
                    end = xTaskGetTickCount();
                    if ((end - start) * portTICK_PERIOD_MS > 60000)
                    {

                        // detection_start = 0;

                        ESP_LOGE("APPMAIN", "TIMEOUT!");

                        goto task_end;
                    }
                    if (led_state == 1)
                    {
                        delay_ms(20);
                        if (led_state == 1)
                        {
                            break;
                        }
                    }
                    vTaskDelay(pdMS_TO_TICKS(100));
                }
                send_count = 0;
                TickType_t xLastWakeTime = xTaskGetTickCount();
                notify_flag = 1;
                vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(1000));
                xLastWakeTime = xTaskGetTickCount();
                relay_control(1, 0);
                vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(3000));
                xLastWakeTime = xTaskGetTickCount();
                relay_control(1, 1);
                relay_control(2, 0);
                extract2();
                vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(3000));
                relay_control(2, 1);
                notify_flag = 0;
                esp_ble_gatts_set_attr_value(profile_handle_table[IDX_CHAR_VAL_A], 1,  (const uint8_t *)end_buf);
                esp_ble_gatts_send_indicate(heart_rate_profile_tab[0].gatts_if, heart_rate_profile_tab[0].conn_id,
                                            profile_handle_table[IDX_CHAR_VAL_A], sizeof(end_buf), end_buf, false);
            }
        }
    task_end:
        TickType_t xLastWakeTime = xTaskGetTickCount();
        detection_start = 0;
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(500));
        relay_control(1, 1);
        relay_control(2, 1);
        extract();
    }
}
