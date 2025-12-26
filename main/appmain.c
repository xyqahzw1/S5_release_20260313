#include "freertos/FreeRTOS.h" // 引入FreeRTOS；
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"    // 引入FreeRTOS队列；
#include "esp_system.h"        // 引入ESP系统；
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_bt.h"

#include "esp_gap_ble_api.h"   // 引入低功耗蓝牙API；
#include "esp_gatts_api.h"
#include "esp_gatt_defs.h"     // 引入ESP Gatt的定义；
#include "esp_bt_main.h"
#include "gatts_table_creat_demo.h"
#include "mybluetooth.h"

#include <stdio.h>
#include <string.h>
#include <inttypes.h>
#include "driver/i2c.h" // 引入I2C通信协议；

#include "HX711.h"
#include "ADS1115.h"

#include "relay.h"
#include "bump.h"
#include "OLED.h"
#include "mydelay.h"
#include "Uint32DataQueue.h"

#define APPMAIN_TAG "MAIN"
#define SWITCH_GPIO 40
#define HALL_SWITCH_GPIO 11

//----------------------------  设置一些蓝牙相关参数 ---------------------------
#define SAMPLE_QUEUE_LEN 1024                 // 根据能接受的缓冲长度调整;
#define BLE_TX_INTERVAL_MS 50                 // 每 50ms 发送一个大包，可按需调整;
#define BLE_RETRY_DELAY_MS 10
#define BLE_ACCMU_ITEMS 5                     // 5帧放在一起形成一个大包；
#define SINGLE_FRAME_LEN 13                   // 单条数据的长度；
#define MIN_CONTACT_PRESSURE_QUEUE_LEN 3      // 最小能支持的接触压力数据的长度；
#define OLED_PRESSURE_RANGE_ROW1 0            // 用于显示压力范围的列：第1列；
#define OLED_PRESSURE_RANGE_ROW2 4            // 用于显示压力范围的列：第1列；
#define OLED_PRESSURE_STATUS_ROW1 1           // 用于显示当前压力水平的列：第2列；
#define OLED_PRESSURE_STATUS_ROW2 3           // 用于显示当前压力水平的另外一列：第3列；

#ifndef MIN
#define MIN(a, b) (((a) < (b)) ? (a) : (b))
#endif

typedef struct
{
    uint8_t payload[SINGLE_FRAME_LEN];
} sample_frame_t; // 1帧的数据;

typedef struct
{
    uint8_t payload[SINGLE_FRAME_LEN * BLE_ACCMU_ITEMS];
} accmu_frame_t; // 1个大包的数据;

static QueueHandle_t g_sample_queue; // 用于存储数据的队列；

TaskHandle_t *pTask1 = NULL;
TaskHandle_t *pTask2 = NULL;
TaskHandle_t *pTask3 = NULL;
TaskHandle_t *pTask4 = NULL;

// ----------------------------- 设置一些全局信号变量 ------------------------
volatile bool contact_detect_running = 0; // 信号量：接触压力检测在运行中；
volatile bool getval_running = 0;         // 信号量；正式采集正在运行中；
bool notify_flag = false;
bool ble_working = 0;               // 信号量：蓝牙正在工作；
volatile int switch_state = 0;      // 信号量：单纯用来描述按钮是否按下；
volatile int contact_state = 0;     // 0表示接触弱，1表示接触中，2表示接触强；
volatile int hall_switch_state = 0; // 信号量：表示手柄是否安放在手柄托中；
volatile int extract_ready = 0;     // 信号量，为1表示刚刚充完气；

// ----------------------------- 定义一次数据任务的起始包和结束包 -------------
uint8_t start_buf[SINGLE_FRAME_LEN] = {0xFF, 0, 0, 0xFA, 0, 0, 0xFA, 0, 0, 0xFA, 0, 0, 0xFE};
uint8_t end_buf[SINGLE_FRAME_LEN] = {0xFF, 0, 0, 0xFC, 0, 0, 0xFC, 0, 0, 0xFC, 0, 0, 0xFE};
// uint8_t inter_buf[SINGLE_FRAME_LEN] = {0xFF, 0, 1,  0xFB, 0, 1,  0xFB, 0, 1, 0xFB, 0, 0, 0xFE};  // 只有条目序号是0，其他AD值都设为1。避免包头包尾部影响。

int ledBarLength = 0;                                  // 定义手柄bar的显示范围；
volatile uint16_t send_count = 0;                      // 发送数据计数器；
static volatile bool reset_send_count_request = false; // 请求重置发送计数
uint32_t threshold = 1000;                             // 修改这个值以判断触摸传感器有没有接触到皮肤；
uint32_t pressureHX711BaseLine = 0;                    // 用于校准压力传感器的示数；
uint16_t heart_rate_handle_table[HRS_IDX_NB];          // 放置一个表用于存储的蓝牙参数；
uint16_t contactPressureADVal;                         // get_val中用于采集接触压力传感的数值；
int extractLoopCount = 0;                              // 循环计数器。每10次Loop就弹出一个压力传感值;

// ----------------------------- RTOS任务：进行AD采样 ------------------------
static void get_val(void *arg)
{
    sample_frame_t frame;
    memset(frame.payload, 0, SINGLE_FRAME_LEN);
    // 包头+1个气压传感器数值+光学位移传感器数值+接触压力传感器数值+数据发送次数+包尾
    frame.payload[0] = 0xFF;
    frame.payload[3] = 0xFB;
    frame.payload[6] = 0xFB;
    frame.payload[9] = 0xFB;
    frame.payload[12] = 0xFE;

    uint16_t temp = 0;
    TickType_t xLastWakeTime;
    const TickType_t sample_delay_ticks = pdMS_TO_TICKS(8);
    configASSERT(sample_delay_ticks > 0); // ensure config tick rate supports 8 ms

    while (1)
    {
        xLastWakeTime = xTaskGetTickCount();
        if (getval_running == true)
        {
            if (reset_send_count_request)
            {
                reset_send_count_request = false;
                // xQueueReset(g_sample_queue);
                send_count = 0;
            }

            bump_temp = ADS1115_ReadVoltage(3);
            frame.payload[1] = (bump_temp >> 8) & 255;
            frame.payload[2] = bump_temp & 255; // 两个字节用来描述气泵的压力；

            temp = ADS1115_ReadVoltage(0);
            frame.payload[4] = (temp >> 8) & 255;
            frame.payload[5] = temp & 255; // 两个字节用来描述光学传感器的位置；

            if ((send_count & 1u) == 0)
            {
                uint16_t pressure_sample = 0;
                if (getContactPressureAD(&pressure_sample))
                {
                    contactPressureADVal = pressure_sample;
                }
                else
                {
                    ESP_LOGW(APPMAIN_TAG, "HX711 read timeout during sampling; reusing last contact pressure");
                }
                // ESP_LOGI("HX711G", "%u", contactPressureADVal);
            }

            frame.payload[7] = (contactPressureADVal >> 8) & 255;
            frame.payload[8] = contactPressureADVal & 255; // 两个字节用来描述接触传感器的压力；

            frame.payload[10] = (send_count >> 8) & 255;
            frame.payload[11] = send_count & 255; // 将发送次数作为两个字节进行发送。

            // 发送数据
            /*
            if (connected&&need_send)
            {
                esp_ble_gatts_set_attr_value(profile_handle_table[IDX_CHAR_VAL_A], 1, (const uint8_t *) buf);
                esp_ble_gatts_send_indicate(heart_rate_profile_tab[0].gatts_if, heart_rate_profile_tab[0].conn_id,
                                            profile_handle_table[IDX_CHAR_VAL_A], sizeof(buf), buf, false);
            }*/
            send_count++;
            if (xQueueSendToBack(g_sample_queue, &frame, pdMS_TO_TICKS(2)) != pdPASS)
            {
                ESP_LOGW(APPMAIN_TAG, "sample queue full");
            }
            // ESP_LOGI(APPMAIN_TAG, "ID:%u", send_count);
            // ESP_LOGI(APPMAIN_TAG, "queued frames: %u",
            //         (unsigned)uxQueueMessagesWaiting(g_sample_queue));
        }
        vTaskDelayUntil(&xLastWakeTime, sample_delay_ticks);
    }
}

// -------------------------- freeRTOS任务：led灯条控制任务 ---------------------
static void ledBar_control_task(void *pvParam)
{
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xBlinkInterval = pdMS_TO_TICKS(100); // 闪烁周期 50ms
    // bool current_state = false;

    while (1)
    {
        xLastWakeTime = xTaskGetTickCount();
        if(contact_detect_running){
            //OLED_DrawBar(ledBarLength, OLED_PRESSURE_STATUS_ROW1);
            OLED_DrawBar2(ledBarLength, OLED_PRESSURE_STATUS_ROW1);
            OLED_Update();
        }
        vTaskDelayUntil(&xLastWakeTime, xBlinkInterval);
    }
}

// -------------------------- freeRTOS任务：ble数据收发任务 ---------------------
static void ble_tx_task(void *arg)
{
    sample_frame_t frame;
    accmu_frame_t accmu_frame;
    TickType_t next_wake = xTaskGetTickCount();

    while (1)
    {
        next_wake = xTaskGetTickCount();
        unsigned queueLen = (unsigned)uxQueueMessagesWaiting(g_sample_queue);
        esp_err_t ret;
        if ((queueLen < BLE_ACCMU_ITEMS) && (getval_running))
        {
            goto ble_task_end;
        } // 如果数据不够一个大包但是采集还在开始，那就先等着数据累积到大包再干；
        else if (queueLen >= BLE_ACCMU_ITEMS) // 任何时候，如果数据本身是够长度的，那么该发送就发送；
        {
            for (int i = 0; i < BLE_ACCMU_ITEMS; i++)
            {
                if (xQueueReceive(g_sample_queue, &frame, portMAX_DELAY) != pdPASS)
                {
                    continue;
                }
                memcpy(&(accmu_frame.payload[i * SINGLE_FRAME_LEN]), frame.payload, SINGLE_FRAME_LEN);
            }

            /*ret = esp_ble_gatts_set_attr_value(profile_handle_table[IDX_CHAR_VAL_A],
                                                         BLE_ACCMU_ITEMS * SINGLE_FRAME_LEN,
                                                         accmu_frame.payload);
            */
            ret = esp_ble_gatts_set_attr_value(
                heart_rate_handle_table[IDX_CHAR_VAL_A],
                BLE_ACCMU_ITEMS * SINGLE_FRAME_LEN,
                accmu_frame.payload);

            if (ret != ESP_OK)
            {
                ESP_LOGW(APPMAIN_TAG, "notify ret=%s", esp_err_to_name(ret));
            }

            if (ret == ESP_OK && connected)
            {
                /*ret = esp_ble_gatts_send_indicate(
                    heart_rate_profile_tab[0].gatts_if,
                    heart_rate_profile_tab[0].conn_id,
                    profile_handle_table[IDX_CHAR_VAL_A],
                    SINGLE_FRAME_LEN * BLE_ACCMU_ITEMS, accmu_frame.payload, false);
                */
                ret = esp_ble_gatts_send_indicate(
                    heart_rate_profile_tab[0].gatts_if,
                    heart_rate_profile_tab[0].conn_id,
                    heart_rate_handle_table[IDX_CHAR_VAL_A],
                    BLE_ACCMU_ITEMS * SINGLE_FRAME_LEN,
                    accmu_frame.payload,
                    false);
                // ESP_LOGI(APPMAIN_TAG, "QUEUED frames: %u",
                //          (unsigned)uxQueueMessagesWaiting(g_sample_queue));
            }

            // 如果发生拥堵就将数据逐条返回。
            if (ret == ESP_GATT_CONGESTED || ret == ESP_GATT_BUSY)
            {
                for (int i = BLE_ACCMU_ITEMS - 1; i >= 0; i--)
                {
                    memcpy(frame.payload, &(accmu_frame.payload[i * SINGLE_FRAME_LEN]), SINGLE_FRAME_LEN);
                    xQueueSendToFront(g_sample_queue, &frame, 0);
                }
                vTaskDelay(pdMS_TO_TICKS(BLE_RETRY_DELAY_MS));
                continue;
            }
        }
        else
        { // 数据本身量不够，而且也不堆积了，那就只能一条一条发了；
            xQueueReceive(g_sample_queue, &frame, portMAX_DELAY);
            /*ret = esp_ble_gatts_set_attr_value(profile_handle_table[IDX_CHAR_VAL_A],
                                               SINGLE_FRAME_LEN,
                                               frame.payload);*/
            ret = esp_ble_gatts_set_attr_value(
                heart_rate_handle_table[IDX_CHAR_VAL_A],
                SINGLE_FRAME_LEN,
                frame.payload);

            if (ret != ESP_OK)
            {
                ESP_LOGW(APPMAIN_TAG, "notify ret=%s", esp_err_to_name(ret));
            }

            if (ret == ESP_OK && connected)
            {
                /*ret = esp_ble_gatts_send_indicate(
                    heart_rate_profile_tab[0].gatts_if,
                    heart_rate_profile_tab[0].conn_id,
                    profile_handle_table[IDX_CHAR_VAL_A],
                    SINGLE_FRAME_LEN, frame.payload, false);*/
                ret = esp_ble_gatts_send_indicate(
                    heart_rate_profile_tab[0].gatts_if,
                    heart_rate_profile_tab[0].conn_id,
                    heart_rate_handle_table[IDX_CHAR_VAL_A],
                    SINGLE_FRAME_LEN,
                    frame.payload,
                    false);
                // ESP_LOGI(APPMAIN_TAG, "QUEUED frames: %u",
                //          (unsigned)uxQueueMessagesWaiting(g_sample_queue));
            }

            // 如果发生拥堵就把本条数据返回；
            if (ret == ESP_GATT_CONGESTED || ret == ESP_GATT_BUSY)
            {
                xQueueSendToFront(g_sample_queue, &frame, 0);
                vTaskDelay(pdMS_TO_TICKS(BLE_RETRY_DELAY_MS));
                continue;
            }
        }

        if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE)
        {
            ESP_LOGE(APPMAIN_TAG, "BLE send failed: %s", esp_err_to_name(ret));
        }

    ble_task_end:
        vTaskDelayUntil(&next_wake, pdMS_TO_TICKS(BLE_TX_INTERVAL_MS));
    }
}

// ------------------------ freeRTOS任务：Contact_Detection ---------------------
void contact_detection(void *pvParam)
{
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xBlinkInterval = pdMS_TO_TICKS(100);

    uint16_t const pressureBaseLineADVal = 49152;
    uint16_t const pressureBaseLineADLowLimit = pressureBaseLineADVal - 16000;  // 低于下限就是压得太深的情况，16000是目前给定的阈值，可以修改；
    uint16_t const pressureBaseLineADHighLimit = pressureBaseLineADVal - 12000; // 高于上限就是压得太浅的情况，12000是目前给定的阈值，可以修改；
    int const gainFactor1 = 127;
    int const gainFactor2 = 70000;
    static int curBarPos = 0;
    int const maxBarPos = 50;

    while (1)
    {
        xLastWakeTime = xTaskGetTickCount();

        if (contact_detect_running == 0)
        {
            contact_state = 0;

            // 如果没有在检测压力数据，那第二行的条就用来显示是否可以进行测试；
            unsigned queueLen = (unsigned)queue_count();
            if (queueLen > MIN_CONTACT_PRESSURE_QUEUE_LEN)
            {
                //OLED_Draw_Symmetric_Line(curBarPos, OLED_PRESSURE_RANGE_ROW1);
                /*OLED_Draw_Symmetric_Line2(curBarPos, OLED_PRESSURE_RANGE_ROW1);
                curBarPos += 2;
                if (curBarPos > maxBarPos)
                {
                    curBarPos = 0;
                }*/
                OLED_DrawPressButtonFigure();
            }
            else
            {
                //OLED_ClearLine2(OLED_PRESSURE_RANGE_ROW1);
                //OLED_ClearLine(OLED_PRESSURE_RANGE_ROW1);
                OLED_DrawHandleOnSlotFigure();
            }
            OLED_Update();
            vTaskDelayUntil(&xLastWakeTime, xBlinkInterval);
            continue;
        }

        // 如果进入了压力检测阶段，那两个竖条就要归位了，用来显示合适的压力区间；
        //OLED_ClearLine(OLED_PRESSURE_RANGE_ROW1);
        OLED_ClearLine2(OLED_PRESSURE_RANGE_ROW1);
        //OLED_DrawLine(gainFactor1 - gainFactor1 * pressureBaseLineADLowLimit / gainFactor2, OLED_PRESSURE_RANGE_ROW1);
        OLED_DrawLine2(gainFactor1 - gainFactor1 * pressureBaseLineADLowLimit / gainFactor2, OLED_PRESSURE_RANGE_ROW1);
        //OLED_DrawLine(gainFactor1 - gainFactor1 * pressureBaseLineADHighLimit / gainFactor2, OLED_PRESSURE_RANGE_ROW1);
        OLED_DrawLine2(gainFactor1 - gainFactor1 * pressureBaseLineADHighLimit / gainFactor2, OLED_PRESSURE_RANGE_ROW1);

        if (!getval_running)
        {
            uint16_t pressure_sample = 0;
            if (getContactPressureAD(&pressure_sample))
            {
                contactPressureADVal = pressure_sample;
            }
            else
            {
                ESP_LOGW(APPMAIN_TAG, "HX711 read timeout during contact detection");
                vTaskDelayUntil(&xLastWakeTime, xBlinkInterval);
                continue;
            }
        }

        // ESP_LOGI("HX711C", "%u", contactPressureADVal);

        // 反转整个的条码显示体系；
        ledBarLength = MIN(gainFactor1, gainFactor1 - gainFactor1 * (contactPressureADVal) / gainFactor2);
        if (contactPressureADVal > pressureBaseLineADLowLimit && contactPressureADVal <= pressureBaseLineADHighLimit)
        {
            contact_state = 1;
        } // 代表接触压力处在合适的状态;
        else if (contactPressureADVal <= pressureBaseLineADLowLimit)
        {
            contact_state = 2;
        } // 代表接触压力过大;
        else
        {
            contact_state = 0;
        } // 代表接触压力过小;
        vTaskDelayUntil(&xLastWakeTime, xBlinkInterval);
    }
}

void init()
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << SWITCH_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE};
    gpio_config(&io_conf);

    gpio_config_t io_conf2 = {
        .pin_bit_mask = (1ULL << HALL_SWITCH_GPIO),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE};
    gpio_config(&io_conf2);
}

void app_main(void)
{
    esp_err_t ret;

    init();
    HX711_init();

    i2c_master_init();
    delay_ms(1000);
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
    ESP_ERROR_CHECK(esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT)); // 初始化蓝牙
    ble_init();
    delay_ms(1000);

    relays_init();
    delay_ms(1000); // 继电器12关,泵开直到检测到压强为-40kpa
    extract();

    // 创建数据发送任务
    g_sample_queue = xQueueCreate(SAMPLE_QUEUE_LEN, sizeof(sample_frame_t));
    configASSERT(g_sample_queue);

    // 创建用于存储接触压力的数据队列；
    queue_init();

    // 创建数据发送任务
    xTaskCreate(contact_detection, "contact_detection", 8192, NULL, 5, pTask1);
    xTaskCreate(ledBar_control_task, "led_control", 8192, NULL, 5, pTask2);
    xTaskCreate(get_val, "get_val", 8192, NULL, 10, pTask3);
    xTaskCreate(ble_tx_task, "ble_tx", 8192, NULL, 6, pTask4);

    ESP_LOGI(APPMAIN_TAG, "Version:2300202511210000");
    // 给出一个版本信息：版本：2.3.0.0，时间：2025年11月21日，尾号：0000；
    // ESP_LOGE("1", "1");
    while (1)
    {
        if (!extract_ready)
        {
            goto task_end;
        } // 压力没有到达合适位置，不合格；
        if (queue_count() <= MIN_CONTACT_PRESSURE_QUEUE_LEN)
        {
            goto task_end;
        } // 压力校正值没有累计足够的数据，不合格；

        switch_state = gpio_get_level(SWITCH_GPIO);
        if (switch_state == 0)
        {
            delay_ms(20);
            switch_state = gpio_get_level(SWITCH_GPIO);
            if (switch_state == 0)
            {
                contact_detect_running = 1;
                ESP_LOGI("BUTTON", "pressed");
                // getPressureHX711BaseLine(); // 按按钮的时候读取称重传感器的值用于校正, 0位置强行对齐到49152。
                // pressureHX711BaseLine = queue_average();
                pressureHX711BaseLine = queue_median();

                // 将采集数据开始包压入栈；
                sample_frame_t frame;
                memcpy(frame.payload, start_buf, SINGLE_FRAME_LEN);
                xQueueSendToBack(g_sample_queue, &frame, pdMS_TO_TICKS(2));

                TickType_t start = xTaskGetTickCount();
                TickType_t end = xTaskGetTickCount();
                while (1)
                {
                    end = xTaskGetTickCount();
                    if ((end - start) * portTICK_PERIOD_MS > 60000)
                    {
                        // contact_detect_running = 0;
                        ESP_LOGE("APPMAIN", "TIMEOUT!");
                        goto task_end;
                    }
                    if (contact_state == 1)
                    {
                        delay_ms(20);
                        if (contact_state == 1)
                        {
                            break;
                        }
                    }
                    vTaskDelay(pdMS_TO_TICKS(100));
                }
                send_count = 0;
                TickType_t xLastWakeTime = xTaskGetTickCount();
                getval_running = 1;
                notify_flag = 1;
                vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(1000));
                xLastWakeTime = xTaskGetTickCount();

                relay_control(1, 0);
                reset_send_count_request = true;
                vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(3000));
                xLastWakeTime = xTaskGetTickCount();

                relay_control(1, 1);
                relay_control(2, 0);
                reset_send_count_request = true;
                // extract2();

                vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(3000));
                getval_running = 0;
                notify_flag = 0;
                relay_control(2, 1);

                // 将结束包压入栈中。
                vTaskDelay(pdMS_TO_TICKS(40));
                memcpy(frame.payload, end_buf, SINGLE_FRAME_LEN);
                xQueueSendToBack(g_sample_queue, &frame, pdMS_TO_TICKS(2));
            }
        }
    task_end:
        TickType_t xLastWakeTime = xTaskGetTickCount();
        contact_detect_running = 0;
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(500));
        relay_control(1, 1);
        relay_control(2, 1);

        hall_switch_state = gpio_get_level(HALL_SWITCH_GPIO);
        if (hall_switch_state == 0)
        {
            uint32_t raw_contact = 0;
            if (getContactPressureUint32T(&raw_contact))
            {
                queue_push(raw_contact, pdMS_TO_TICKS(2));
            }
            else
            {
                ESP_LOGW(APPMAIN_TAG, "HX711 read timeout while refreshing contact baseline");
            }
            extract_ready = 0;
            // ESP_LOGI(APPMAIN_TAG, "queuelen:%u", queue_count());
            // ESP_LOGI(APPMAIN_TAG, "curContact:%" PRIu32, queue_median());
        }
        else
        {
            extract();
            extract_ready = 1;
            extractLoopCount++;
            if (extractLoopCount == 10)
            {
                queue_drop_oldest(pdMS_TO_TICKS(2));
                extractLoopCount = 0;
            }
        }
    }
}
