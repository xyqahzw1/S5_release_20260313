#include "mybluetooth.h"
#include "esp_log.h"



uint16_t profile_handle_table[HRS_IDX_NB]={};
uint8_t ext_adv_raw_data[] = {
        0x02, 0x01, 0x06,
        0x02, 0x0a, 0xeb, 0x03, 0x03, 0xab, 0xcd,
        0x11, 0X09, 'E', 'S', 'P', '_', 'B', 'L', 'E', '5', '0', '_', 'S', 'E', 'R', 'V', 'E', 'R',
};

esp_ble_gap_ext_adv_t ext_adv[1] = {
    [0] = {EXT_ADV_HANDLE, EXT_ADV_DURATION, EXT_ADV_MAX_EVENTS},
};

esp_ble_gap_ext_adv_params_t ext_adv_params_2M = {
    .type = ESP_BLE_GAP_SET_EXT_ADV_PROP_CONNECTABLE,
    .interval_min = 0x20,
    .interval_max = 0x20,
    .channel_map = ADV_CHNL_ALL,
    .filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
    .primary_phy = ESP_BLE_GAP_PHY_1M,
    .max_skip = 0,
    .secondary_phy = ESP_BLE_GAP_PHY_2M,
    .sid = 0,
    .scan_req_notif = false,
    .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .tx_power = EXT_ADV_TX_PWR_NO_PREFERENCE,
};


// esp_ble_gap_ext_adv_params_t ext_adv_params_2M = {
//     .type = ESP_BLE_GAP_SET_EXT_ADV_PROP_CONNECTABLE | ESP_BLE_GAP_SET_EXT_ADV_PROP_LEGACY,
//     .interval_min = 0x100,
//     .interval_max = 0x200,
//     .channel_map = ADV_CHNL_ALL,
//     .filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
//     .primary_phy = ESP_BLE_GAP_PHY_1M,
//     .max_skip = 0,
//     .secondary_phy = ESP_BLE_GAP_PHY_2M,
//     .sid = 1,
//     .scan_req_notif = false,
//     .own_addr_type = BLE_ADDR_TYPE_PUBLIC,  // ← 关键修改
//     .tx_power = EXT_ADV_TX_PWR_NO_PREFERENCE,
// };



// One gatt-based profile one app_id and one gatts_if, this array will store the gatts_if returned by ESP_GATTS_REG_EVT 
gatts_profile_inst heart_rate_profile_tab[HEART_PROFILE_NUM] = {
    [HEART_PROFILE_APP_IDX] = {
        .gatts_cb = gatts_profile_event_handler,
        .gatts_if = ESP_GATT_IF_NONE,       // Not get the gatt_if, so initial is ESP_GATT_IF_NONE 
    },

};

// Service 
const uint16_t GATTS_SERVICE_UUID_TEST      = 0x00FF;
const uint16_t GATTS_CHAR_UUID_TEST_A       = 0xFF01;
const uint16_t GATTS_CHAR_UUID_TEST_B       = 0xFF02;
const uint16_t GATTS_CHAR_UUID_TEST_C       = 0xFF03;

const uint16_t primary_service_uuid         = ESP_GATT_UUID_PRI_SERVICE;
const uint16_t character_declaration_uuid   = ESP_GATT_UUID_CHAR_DECLARE;
const uint16_t character_client_config_uuid = ESP_GATT_UUID_CHAR_CLIENT_CONFIG;
const uint8_t char_prop_read                =  ESP_GATT_CHAR_PROP_BIT_READ;
const uint8_t char_prop_write               = ESP_GATT_CHAR_PROP_BIT_WRITE;
const uint8_t char_prop_read_write_notify   = ESP_GATT_CHAR_PROP_BIT_WRITE | ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_NOTIFY;
const uint8_t heart_measurement_ccc[2]      = {0x00, 0x00};
const uint8_t char_value[4]                 = {0x11, 0x22, 0x33, 0x44};
#define CHAR_DECLARATION_SIZE       (sizeof(uint8_t))
#define SVC_INST_ID                 0
bool connected =0;

// Full Database Description - Used to add attributes into the database 
const esp_gatts_attr_db_t gatt_db[HRS_IDX_NB] =
{
    // Service Declaration
    [IDX_SVC]        =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&primary_service_uuid, ESP_GATT_PERM_READ,
      sizeof(uint16_t), sizeof(GATTS_SERVICE_UUID_TEST), (uint8_t *)&GATTS_SERVICE_UUID_TEST}},

    // Characteristic Declaration 
    [IDX_CHAR_A]     =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_declaration_uuid, ESP_GATT_PERM_READ,
      CHAR_DECLARATION_SIZE, CHAR_DECLARATION_SIZE, (uint8_t *)&char_prop_read_write_notify}},

    // Characteristic Value 
    [IDX_CHAR_VAL_A] =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&GATTS_CHAR_UUID_TEST_A, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
      GATTS_DEMO_CHAR_VAL_LEN_MAX, sizeof(char_value), (uint8_t *)char_value}},

    // Client Characteristic Configuration Descriptor 
    [IDX_CHAR_CFG_A]  =
    {{ESP_GATT_AUTO_RSP}, {ESP_UUID_LEN_16, (uint8_t *)&character_client_config_uuid, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
      sizeof(uint16_t), sizeof(heart_measurement_ccc), (uint8_t *)heart_measurement_ccc}},

    

};

char *esp_key_type_to_str(esp_ble_key_type_t key_type)
{
   char *key_str = NULL;
   switch(key_type) {
    case ESP_LE_KEY_NONE:
        key_str = "ESP_LE_KEY_NONE";
        break;
    case ESP_LE_KEY_PENC:
        key_str = "ESP_LE_KEY_PENC";
        break;
    case ESP_LE_KEY_PID:
        key_str = "ESP_LE_KEY_PID";
        break;
    case ESP_LE_KEY_PCSRK:
        key_str = "ESP_LE_KEY_PCSRK";
        break;
    case ESP_LE_KEY_PLK:
        key_str = "ESP_LE_KEY_PLK";
        break;
    case ESP_LE_KEY_LLK:
        key_str = "ESP_LE_KEY_LLK";
        break;
    case ESP_LE_KEY_LENC:
        key_str = "ESP_LE_KEY_LENC";
        break;
    case ESP_LE_KEY_LID:
        key_str = "ESP_LE_KEY_LID";
        break;
    case ESP_LE_KEY_LCSRK:
        key_str = "ESP_LE_KEY_LCSRK";
        break;
    default:
        key_str = "INVALID BLE KEY TYPE";
        break;

   }

   return key_str;
};

char *esp_auth_req_to_str(esp_ble_auth_req_t auth_req)
{
   char *auth_str = NULL;
   switch(auth_req) {
    case ESP_LE_AUTH_NO_BOND:
        auth_str = "ESP_LE_AUTH_NO_BOND";
        break;
    case ESP_LE_AUTH_BOND:
        auth_str = "ESP_LE_AUTH_BOND";
        break;
    case ESP_LE_AUTH_REQ_MITM:
        auth_str = "ESP_LE_AUTH_REQ_MITM";
        break;
    case ESP_LE_AUTH_REQ_BOND_MITM:
        auth_str = "ESP_LE_AUTH_REQ_BOND_MITM";
        break;
    case ESP_LE_AUTH_REQ_SC_ONLY:
        auth_str = "ESP_LE_AUTH_REQ_SC_ONLY";
        break;
    case ESP_LE_AUTH_REQ_SC_BOND:
        auth_str = "ESP_LE_AUTH_REQ_SC_BOND";
        break;
    case ESP_LE_AUTH_REQ_SC_MITM:
        auth_str = "ESP_LE_AUTH_REQ_SC_MITM";
        break;
    case ESP_LE_AUTH_REQ_SC_MITM_BOND:
        auth_str = "ESP_LE_AUTH_REQ_SC_MITM_BOND";
        break;
    default:
        auth_str = "INVALID BLE AUTH REQ";
        break;
   }

   return auth_str;
};

void show_bonded_devices(void)
{
    int dev_num = esp_ble_get_bond_device_num();
    if (dev_num == 0) {
        ESP_LOGI(GATTS_TABLE_TAG, "Bonded devices number zero\n");
        return;
    }

    esp_ble_bond_dev_t *dev_list = (esp_ble_bond_dev_t *)malloc(sizeof(esp_ble_bond_dev_t) * dev_num);
    if (!dev_list) {
        ESP_LOGE(GATTS_TABLE_TAG, "malloc failed\n");
        return;
    }
    esp_ble_get_bond_device_list(&dev_num, dev_list);
    ESP_LOGI(GATTS_TABLE_TAG, "Bonded devices number %d", dev_num);
    for (int i = 0; i < dev_num; i++) {
        ESP_LOGI(GATTS_TABLE_TAG, "[%u] addr_type %u, addr "ESP_BD_ADDR_STR"",
                 i, dev_list[i].bd_addr_type, ESP_BD_ADDR_HEX(dev_list[i].bd_addr));
    }

    free(dev_list);
};

void __attribute__((unused)) remove_all_bonded_devices(void)
{
    int dev_num = esp_ble_get_bond_device_num();
    if (dev_num == 0) {
        ESP_LOGI(GATTS_TABLE_TAG, "Bonded devices number zero\n");
        return;
    }

    esp_ble_bond_dev_t *dev_list = (esp_ble_bond_dev_t *)malloc(sizeof(esp_ble_bond_dev_t) * dev_num);
    if (!dev_list) {
        ESP_LOGE(GATTS_TABLE_TAG, "malloc failed\n");
        return;
    }
    esp_ble_get_bond_device_list(&dev_num, dev_list);
    for (int i = 0; i < dev_num; i++) {
        esp_ble_remove_bond_device(dev_list[i].bd_addr);
    }

    free(dev_list);
};



void gatts_profile_event_handler(esp_gatts_cb_event_t event,
                                        esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param)
{
    switch (event) {
        case ESP_GATTS_REG_EVT:
            ESP_LOGI(GATTS_TABLE_TAG, "GATT server register, status %d", param->reg.status);
            //generate a resolvable random address
            esp_ble_gap_config_local_privacy(true);
            esp_ble_gatts_create_attr_tab(gatt_db, gatts_if, HRS_IDX_NB, SVC_INST_ID);

            esp_err_t ret = esp_ble_gap_ext_adv_set_params(EXT_ADV_HANDLE, &ext_adv_params_2M);
            if (ret != ESP_OK) {
                ESP_LOGE(BLE_TAG, "ext_adv_set_params failed: %s", esp_err_to_name(ret));
            }
            
            // 设置扩展广播数据
            // ret = esp_ble_gap_ext_adv_set_rand_addr(EXT_ADV_HANDLE, NULL); // 使用随机地址
            // if (ret != ESP_OK) {
            //     ESP_LOGE(BLE_TAG, "ext_adv_set_rand_addr failed: %s", esp_err_to_name(ret));
            // }
        
            // 设置广播数据
            esp_ble_gap_config_ext_adv_data_raw(EXT_ADV_HANDLE, sizeof(ext_adv_raw_data), ext_adv_raw_data);


            break;
        case ESP_GATTS_READ_EVT:
            ESP_LOGI(GATTS_TABLE_TAG, "Characteristic read");
            break;
        case ESP_GATTS_WRITE_EVT:
            if (!param->write.is_prep){
                // 输出写入操作的详细信息
                ESP_LOGI(BLE_TAG, "GATT_WRITE_EVT, handle = %d, value len = %d, value :", param->write.handle, param->write.len);
                ESP_LOG_BUFFER_HEX(BLE_TAG, param->write.value, param->write.len);

                // 判断数据内容，如果数据长度大于等于5，并且首位为0xFF，尾位为0xFE
                if (param->write.len>=5){
                    if (param->write.value[0]==0xFF && param->write.value[param->write.len-1]==0xFE){
                        //send_count=0;  // 重置发送计数
                        //notify_flag=true;  // 启用通知标志
                    }
                }

                // 检查是否是手柄服务配置的特征值
                if (profile_handle_table[IDX_CHAR_CFG_A] == param->write.handle && param->write.len == 2){
                    uint16_t descr_value = param->write.value[1]<<8 | param->write.value[0];

                    // 开启通知
                    if (descr_value == 0x0001){
                        ESP_LOGI(BLE_TAG, "notify enable");
                        //send_count=0;
                        //notify_flag=true;
                    }
                    // 开启指示
                    else if (descr_value == 0x0002){
                        ESP_LOGI(BLE_TAG, "indicate enable");
                        uint8_t indicate_data[15];
                        for (int i = 0; i < sizeof(indicate_data); ++i)
                        {
                            indicate_data[i] = i % 0xff;
                        }
                        // 发送指示
                        esp_ble_gatts_send_indicate(gatts_if, param->write.conn_id, profile_handle_table[IDX_CHAR_VAL_A],
                                            sizeof(indicate_data), indicate_data, true);
                    }
                    // 关闭通知/指示
                    else if (descr_value == 0x0000){
                        ESP_LOGI(BLE_TAG, "notify/indicate disable ");
                        // notify_flag=false;
                    }else{
                        ESP_LOGE(BLE_TAG, "unknown descr value");
                        ESP_LOG_BUFFER_HEX(BLE_TAG, param->write.value, param->write.len);
                    }
                }

                // 如果需要响应写操作，发送响应
                if (param->write.need_rsp){
                    esp_ble_gatts_send_response(gatts_if, param->write.conn_id, param->write.trans_id, ESP_GATT_OK, NULL);
                }
            }
            else 
                // 处理预备写事件
                // example_prepare_write_event_env(gatts_if, &prepare_write_env, param);
            break;
        case ESP_GATTS_EXEC_WRITE_EVT:
            break;
        case ESP_GATTS_MTU_EVT:
            ESP_LOGI(BLE_TAG, "ESP_GATTS_MTU_EVT, MTU = %d", param->mtu.mtu);
            if (param->mtu.mtu > 23) {
                ESP_LOGI(BLE_TAG, " MTU extended to %d bytes, can send up to %d bytes per packet", 
                        param->mtu.mtu, param->mtu.mtu - 3);
            } else {
                ESP_LOGW(BLE_TAG, "MTU is only %d bytes, large data will be fragmented", param->mtu.mtu);
            }
            break;
        case ESP_GATTS_CONF_EVT:
            break;
        case ESP_GATTS_UNREG_EVT:
            break;
        case ESP_GATTS_DELETE_EVT:
            break;
        case ESP_GATTS_START_EVT:
            break;
        case ESP_GATTS_STOP_EVT:
            break;
        case ESP_GATTS_CONNECT_EVT:
            ESP_LOGI(GATTS_TABLE_TAG, "Connected, conn_id %u, remote "ESP_BD_ADDR_STR"",
                     param->connect.conn_id, ESP_BD_ADDR_HEX(param->connect.remote_bda));
            // start security connect with peer device when receive the connect event sent by the master 
            esp_ble_set_encryption(param->connect.remote_bda, ESP_BLE_SEC_ENCRYPT_MITM);
            connected=1;

            // 配置连接参数以支持大数据传输
            esp_ble_conn_update_params_t conn_params = {
                .bda = {0},
                .min_int = 0x10,    // 16 * 1.25ms = 20ms
                .max_int = 0x20,    // 32 * 1.25ms = 40ms  
                .latency = 0,
                .timeout = 400,     // 400 * 10ms = 4000ms
            };
            memcpy(conn_params.bda, param->connect.remote_bda, sizeof(esp_bd_addr_t));
            esp_ble_gap_update_conn_params(&conn_params);
            
            ESP_LOGI(BLE_TAG, "Connection established, ready for large data transfer");


            break;
        case ESP_GATTS_DISCONNECT_EVT:
            ESP_LOGI(GATTS_TABLE_TAG, "Disconnected, remote "ESP_BD_ADDR_STR", reason 0x%x",
                     ESP_BD_ADDR_HEX(param->disconnect.remote_bda), param->disconnect.reason);
            // start advertising again when missing the connect 
            esp_ble_gap_ext_adv_start(NUM_EXT_ADV_SET, &ext_adv[0]);
            connected=0;
            break;
        case ESP_GATTS_OPEN_EVT:
            break;
        case ESP_GATTS_CANCEL_OPEN_EVT:
            break;
        case ESP_GATTS_CLOSE_EVT:
            break;
        case ESP_GATTS_LISTEN_EVT:
            break;
        case ESP_GATTS_CONGEST_EVT:
            break;
        case ESP_GATTS_CREAT_ATTR_TAB_EVT: {
            if (param->create.status == ESP_GATT_OK){
                if(param->add_attr_tab.num_handle == HRS_IDX_NB) {
                    ESP_LOGI(GATTS_TABLE_TAG, "Attribute table create successfully, num_handle %x", param->add_attr_tab.num_handle);
                    memcpy(profile_handle_table, param->add_attr_tab.handles,
                    sizeof(profile_handle_table));
                    esp_ble_gatts_start_service(profile_handle_table[IDX_SVC]);

                    
                    esp_err_t ret = esp_ble_gap_ext_adv_start(NUM_EXT_ADV_SET, ext_adv);
                    if (ret != ESP_OK) {
                        ESP_LOGE(BLE_TAG, "ext_adv_start failed: %s", esp_err_to_name(ret));
                    } else {
                        ESP_LOGI(BLE_TAG, "Extended advertising started");
                    }

                }else{
                    ESP_LOGE(GATTS_TABLE_TAG, "Attribute table create abnormally, num_handle (%d) doesn't equal to HRS_IDX_NB(%d)",
                         param->add_attr_tab.num_handle, HRS_IDX_NB);
                }
            }else{
                ESP_LOGE(GATTS_TABLE_TAG, "Attribute table create failed, status %x", param->create.status);
            }
            break;
        }
        default:
           break;
    }
};

void gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param)
{
    switch (event) {
        
        case ESP_GAP_BLE_EXT_ADV_SET_RAND_ADDR_COMPLETE_EVT:
            ESP_LOGI(BLE_TAG, "EXT_ADV_SET_RAND_ADDR_COMPLETE");
            break;
            
        case ESP_GAP_BLE_EXT_ADV_SET_PARAMS_COMPLETE_EVT:
            ESP_LOGI(BLE_TAG, "EXT_ADV_SET_PARAMS_COMPLETE, status=%d", param->ext_adv_set_params.status);
            break;
            
        case ESP_GAP_BLE_EXT_ADV_DATA_SET_COMPLETE_EVT:
            ESP_LOGI(BLE_TAG, "EXT_ADV_DATA_SET_COMPLETE, status=%d", param->ext_adv_data_set.status);
            break;
            
        case ESP_GAP_BLE_EXT_SCAN_RSP_DATA_SET_COMPLETE_EVT:
            ESP_LOGI(BLE_TAG, "EXT_SCAN_RSP_DATA_SET_COMPLETE, status=%d", param->scan_rsp_set.status);
            break;
        // 处理广告启动完成事件，指示广告是否启动成功
        case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
            if (param->adv_start_cmpl.status != ESP_BT_STATUS_SUCCESS) {
                ESP_LOGE(BLE_TAG, "advertising start failed"); // 如果启动广告失败，输出错误日志
            } else {
                ESP_LOGI(BLE_TAG, "advertising start successfully"); // 如果启动广告成功，输出日志
            }
            break;
        
        // 处理广告停止完成事件，指示广告是否停止成功
        case ESP_GAP_BLE_ADV_STOP_COMPLETE_EVT:
            if (param->adv_stop_cmpl.status != ESP_BT_STATUS_SUCCESS) {
                ESP_LOGE(BLE_TAG, "Advertising stop failed"); // 如果停止广告失败，输出错误日志
            } else {
                ESP_LOGI(BLE_TAG, "Stop adv successfully"); // 如果停止广告成功，输出日志
            }
            break;
        
        // 处理连接参数更新事件，打印连接参数更新的状态信息
        case ESP_GAP_BLE_UPDATE_CONN_PARAMS_EVT:
            ESP_LOGI(BLE_TAG, "update connection params status = %d, min_int = %d, max_int = %d,conn_int = %d,latency = %d, timeout = %d",
                  param->update_conn_params.status, // 更新连接状态
                  param->update_conn_params.min_int, // 最小连接间隔
                  param->update_conn_params.max_int, // 最大连接间隔
                  param->update_conn_params.conn_int, // 当前连接间隔
                  param->update_conn_params.latency, // 延迟
                  param->update_conn_params.timeout); // 超时
            break;
        
        default:
            ESP_LOGI(BLE_TAG, "Unhandled GAP event: %d", event);
            break; // 其他事件不处理
    }
}

void gatts_event_handler(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param)
{
    // If event is register event, store the gatts_if for each profile 
    if (event == ESP_GATTS_REG_EVT) {
        if (param->reg.status == ESP_GATT_OK) {
            heart_rate_profile_tab[HEART_PROFILE_APP_IDX].gatts_if = gatts_if;
        } else {
            ESP_LOGI(GATTS_TABLE_TAG, "Reg app failed, app_id %04x, status %d",
                    param->reg.app_id,
                    param->reg.status);
            return;
        }
    }

    do {
        int idx;
        for (idx = 0; idx < HEART_PROFILE_NUM; idx++) {
            if (gatts_if == ESP_GATT_IF_NONE || // ESP_GATT_IF_NONE, not specify a certain gatt_if, need to call every profile cb function 
                    gatts_if == heart_rate_profile_tab[idx].gatts_if) {
                if (heart_rate_profile_tab[idx].gatts_cb) {
                    heart_rate_profile_tab[idx].gatts_cb(event, gatts_if, param);
                }
            }
        }
    } while (0);
}

void ble_init(){
    ESP_ERROR_CHECK(esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT));

    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    esp_err_t ret = esp_bt_controller_init(&bt_cfg);
    if (ret) {
        ESP_LOGE(GATTS_TABLE_TAG, "%s init controller failed: %s", __func__, esp_err_to_name(ret));
        return;
    }
    ret = esp_bt_controller_enable(ESP_BT_MODE_BLE);
    if (ret) {
        ESP_LOGE(GATTS_TABLE_TAG, "%s enable controller failed: %s", __func__, esp_err_to_name(ret));
        return;
    }

    ESP_LOGI(GATTS_TABLE_TAG, "%s init bluetooth", __func__);

    ret = esp_bluedroid_init();
    if (ret) {
        ESP_LOGE(GATTS_TABLE_TAG, "%s init bluetooth failed: %s", __func__, esp_err_to_name(ret));
        return;
    }
    ret = esp_bluedroid_enable();
    if (ret) {
        ESP_LOGE(GATTS_TABLE_TAG, "%s enable bluetooth failed: %s", __func__, esp_err_to_name(ret));
        return;
    }

    ret = esp_ble_gatts_register_callback(gatts_event_handler);
    if (ret){
        ESP_LOGE(GATTS_TABLE_TAG, "gatts register error, error code = %x", ret);
        return;
    }
    ret = esp_ble_gap_register_callback(gap_event_handler);
    if (ret){
        ESP_LOGE(GATTS_TABLE_TAG, "gap register error, error code = %x", ret);
        return;
    }
    ret = esp_ble_gatts_app_register(ESP_HEART_RATE_APP_ID);
    if (ret){
        ESP_LOGE(GATTS_TABLE_TAG, "gatts app register error, error code = %x", ret);
        return;
    }

    // ret= esp_ble_gatt_set_local_mtu(247);
    // if (ret) {
    //     ESP_LOGE(GATTS_TABLE_TAG, "set local MTU failed, error code = %x", ret);

    // // set the security iocap & auth_req & key size & init key response key parameters to the stack
    // esp_ble_auth_req_t auth_req = ESP_LE_AUTH_REQ_SC_MITM_BOND;     //bonding with peer device after authentication
    // esp_ble_io_cap_t iocap = ESP_IO_CAP_NONE;           //set the IO capability to No output No input
    // uint8_t key_size = 16;      //the key size should be 7~16 bytes
    // uint8_t init_key = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
    // uint8_t rsp_key = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
    // //set static passkey
    // uint32_t passkey = 123456;
    // uint8_t auth_option = ESP_BLE_ONLY_ACCEPT_SPECIFIED_AUTH_DISABLE;
    // uint8_t oob_support = ESP_BLE_OOB_DISABLE;
    // esp_ble_gap_set_security_param(ESP_BLE_SM_SET_STATIC_PASSKEY, &passkey, sizeof(uint32_t));
    // esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE, &auth_req, sizeof(uint8_t));
    // esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &iocap, sizeof(uint8_t));
    // esp_ble_gap_set_security_param(ESP_BLE_SM_MAX_KEY_SIZE, &key_size, sizeof(uint8_t));
    // esp_ble_gap_set_security_param(ESP_BLE_SM_ONLY_ACCEPT_SPECIFIED_SEC_AUTH, &auth_option, sizeof(uint8_t));
    // esp_ble_gap_set_security_param(ESP_BLE_SM_OOB_SUPPORT, &oob_support, sizeof(uint8_t));
    // // If your BLE device acts as a Slave, the init_key means you hope which types of key of the master should distribute to you,
    // //and the response key means which key you can distribute to the master;
    // //If your BLE device acts as a master, the response key means you hope which types of key of the slave should distribute to you,
    // //and the init key means which key you can distribute to the slave. 
    // esp_ble_gap_set_security_param(ESP_BLE_SM_SET_INIT_KEY, &init_key, sizeof(uint8_t));
    // esp_ble_gap_set_security_param(ESP_BLE_SM_SET_RSP_KEY, &rsp_key, sizeof(uint8_t));
}









/************************************************************* */

/*


uint8_t adv_config_done = 0;// 用于标记广告数据配置是否完成，初始值为 0

prepare_type_env_t prepare_write_env;// 用于保存写入请求相关的环境数据
#ifdef CONFIG_SET_RAW_ADV_DATA
// 如果启用了 CONFIG_SET_RAW_ADV_DATA 配置，定义原始广告数据
uint8_t raw_adv_data[] = {
        
        0x02, 0x01, 0x06, // 广告标志，0x06 表示支持 LE 和 BR/EDR 并行工作
        
        0x02, 0x0a, 0xeb, // 传输功率，0xEB 表示大约 -21dBm
        
        0x03, 0x03, 0xFF, 0x00, // 服务 UUID，0xFF00 是一个自定义的服务 UUID
        
        0x0f, 0x09, 'E', 'S', 'P', '_', 'G', 'A', 'T', 'T', 'S', '_', 'D','E', 'M', 'O' //在这里修改名称，这一行第一位0x0f表示名称长度，修改时要同步修改
};
uint8_t raw_scan_rsp_data[] = {
        
        0x02, 0x01, 0x06, // 广告标志
        
        0x02, 0x0a, 0xeb, // 传输功率
        
        0x03, 0x03, 0xFF,0x00 // 服务 UUID
};


#endif 

esp_ble_adv_params_t adv_params = {
    .adv_int_min         = 0x20, // 最小广告间隔（单位为 0.625ms），0x20 即 32 * 0.625ms = 20ms
    .adv_int_max         = 0x40, // 最大广告间隔，0x40 即 64 * 0.625ms = 40ms
    .adv_type            = ADV_TYPE_IND, // 广告类型，指示性广告
    .own_addr_type       = BLE_ADDR_TYPE_PUBLIC, // 公共地址类型
    .channel_map         = ADV_CHNL_ALL, // 广告信道，使用所有信道
    .adv_filter_policy   = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY, // 广告过滤策略，允许任何扫描和连接
};


struct gatts_profile_inst heart_rate_profile_tab[PROFILE_NUM] = {
    [PROFILE_APP_IDX] = {
        .gatts_cb = gatts_profile_event_handler, // GATT 服务事件处理回调函数
        .gatts_if = ESP_GATT_IF_NONE,       // 未获取 gatt_if，初始值为 ESP_GATT_IF_NONE
    },
};



const uint16_t GATTS_SERVICE_UUID_TEST      = 0x00FF; // 服务 UUID
const uint16_t GATTS_CHAR_UUID_TEST_A       = 0xFF01; // 特征 UUID


const uint16_t primary_service_uuid         = ESP_GATT_UUID_PRI_SERVICE;        // 服务声明 UUID
const uint16_t character_declaration_uuid   = ESP_GATT_UUID_CHAR_DECLARE;       // 特征声明 UUID
const uint16_t character_client_config_uuid = ESP_GATT_UUID_CHAR_CLIENT_CONFIG; // 客户端配置描述符 UUID

const uint8_t char_prop_read_write_notify   = ESP_GATT_CHAR_PROP_BIT_WRITE | ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_NOTIFY; // 特征属性设置，支持读、写和通知功能
const uint8_t heart_measurement_ccc[2]      = {0x00, 0x00};// 客户端配置描述符初始值，表示通知未启用
const uint8_t char_value[10]                 = {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}; // 

bool connected=0;


const esp_gatts_attr_db_t gatt_db[HRS_IDX_NB] =
{
    // 服务声明
    [IDX_SVC]        =
    {{ESP_GATT_AUTO_RSP},  // 响应类型：自动响应
     {ESP_UUID_LEN_16, (uint8_t *)&primary_service_uuid, ESP_GATT_PERM_READ,
      sizeof(uint16_t), sizeof(GATTS_SERVICE_UUID_TEST), (uint8_t *)&GATTS_SERVICE_UUID_TEST}},
    // 这个属性描述了一个服务，服务的 UUID 为 `GATTS_SERVICE_UUID_TEST`
    // 属性权限为 `ESP_GATT_PERM_READ`，即此服务可以被读取
    // 服务的大小由 `GATTS_SERVICE_UUID_TEST` 的大小决定

    // 特征声明 
    [IDX_CHAR_A]     =
    {{ESP_GATT_AUTO_RSP},  // 响应类型：自动响应
     {ESP_UUID_LEN_16, (uint8_t *)&character_declaration_uuid, ESP_GATT_PERM_READ,
      CHAR_DECLARATION_SIZE, CHAR_DECLARATION_SIZE, (uint8_t *)&char_prop_read_write_notify}},
    // 这个属性描述了一个特征声明，特征的 UUID 为 `character_declaration_uuid`
    // 特征的权限为 `ESP_GATT_PERM_READ`，即可以读取该特征的声明
    // `CHAR_DECLARATION_SIZE` 表示特征声明的大小，通常是 1 字节

    // 特征值 
    [IDX_CHAR_VAL_A] =
    {{ESP_GATT_AUTO_RSP},  // 响应类型：自动响应
     {ESP_UUID_LEN_16, (uint8_t *)&GATTS_CHAR_UUID_TEST_A, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
      GATTS_DEMO_CHAR_VAL_LEN_MAX, sizeof(char_value), (uint8_t *)char_value}},
    // 这个属性描述了特征的值，特征值的 UUID 为 `GATTS_CHAR_UUID_TEST_A`
    // 特征值权限为 `ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE`，即既可以读取也可以写入
    // `GATTS_DEMO_CHAR_VAL_LEN_MAX` 表示特征值的最大长度，`char_value` 存储特征的当前值

    // 客户端特征配置描述符 
    [IDX_CHAR_CFG_A]  =
    {{ESP_GATT_AUTO_RSP},  // 响应类型：自动响应
     {ESP_UUID_LEN_16, (uint8_t *)&character_client_config_uuid, ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
      sizeof(uint16_t), sizeof(heart_measurement_ccc), (uint8_t *)heart_measurement_ccc}},
    // 这个属性描述了一个客户端特征配置描述符，UUID 为 `character_client_config_uuid`
    // 该描述符具有读写权限，大小为 2 字节，存储在 `heart_measurement_ccc` 中
    // 该描述符用于控制通知和指示的启用/禁用
};


void gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param)
{
    switch (event) {
    #ifdef CONFIG_SET_RAW_ADV_DATA
        // 处理广告数据设置完成事件，当原始广告数据设置完成时触发
        case ESP_GAP_BLE_ADV_DATA_RAW_SET_COMPLETE_EVT:
            adv_config_done &= (~ADV_CONFIG_FLAG); // 清除广告配置完成标志
            if (adv_config_done == 0) {
                esp_ble_gap_start_advertising(&adv_params); // 如果所有广告配置完成，则开始广告
            }
            break;
        
        // 处理扫描响应数据设置完成事件，当原始扫描响应数据设置完成时触发
        case ESP_GAP_BLE_SCAN_RSP_DATA_RAW_SET_COMPLETE_EVT:
            adv_config_done &= (~SCAN_RSP_CONFIG_FLAG); // 清除扫描响应配置完成标志
            if (adv_config_done == 0) {
                esp_ble_gap_start_advertising(&adv_params); // 如果所有配置完成，则开始广告
            }
            break;
    #else
    // 以下部分已注释掉，涉及使用标准广告数据和扫描响应数据的设置
    //     case ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT:
    //         adv_config_done &= (~ADV_CONFIG_FLAG); // 清除广告数据配置标志
    //         if (adv_config_done == 0) {
    //             esp_ble_gap_start_advertising(&adv_params); // 启动广告
    //         }
    //         break;
    //     case ESP_GAP_BLE_SCAN_RSP_DATA_SET_COMPLETE_EVT:
    //         adv_config_done &= (~SCAN_RSP_CONFIG_FLAG); // 清除扫描响应数据配置标志
    //         if (adv_config_done == 0) {
    //             esp_ble_gap_start_advertising(&adv_params); // 启动广告
    //         }
    //         break;
    #endif
        
        // 处理广告启动完成事件，指示广告是否启动成功
        case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
            if (param->adv_start_cmpl.status != ESP_BT_STATUS_SUCCESS) {
                ESP_LOGE(BLE_TAG, "advertising start failed"); // 如果启动广告失败，输出错误日志
            } else {
                ESP_LOGI(BLE_TAG, "advertising start successfully"); // 如果启动广告成功，输出日志
            }
            break;
        
        // 处理广告停止完成事件，指示广告是否停止成功
        case ESP_GAP_BLE_ADV_STOP_COMPLETE_EVT:
            if (param->adv_stop_cmpl.status != ESP_BT_STATUS_SUCCESS) {
                ESP_LOGE(BLE_TAG, "Advertising stop failed"); // 如果停止广告失败，输出错误日志
            } else {
                ESP_LOGI(BLE_TAG, "Stop adv successfully"); // 如果停止广告成功，输出日志
            }
            break;
        
        // 处理连接参数更新事件，打印连接参数更新的状态信息
        case ESP_GAP_BLE_UPDATE_CONN_PARAMS_EVT:
            ESP_LOGI(BLE_TAG, "update connection params status = %d, min_int = %d, max_int = %d,conn_int = %d,latency = %d, timeout = %d",
                  param->update_conn_params.status, // 更新连接状态
                  param->update_conn_params.min_int, // 最小连接间隔
                  param->update_conn_params.max_int, // 最大连接间隔
                  param->update_conn_params.conn_int, // 当前连接间隔
                  param->update_conn_params.latency, // 延迟
                  param->update_conn_params.timeout); // 超时
            break;
        
        default:
            break; // 其他事件不处理
    }
}


//暂时用不到
void example_prepare_write_event_env(esp_gatt_if_t gatts_if, prepare_type_env_t *prepare_write_env, esp_ble_gatts_cb_param_t *param)
{
    ESP_LOGI(BLE_TAG, "prepare write, handle = %d, value len = %d", param->write.handle, param->write.len);
    esp_gatt_status_t status = ESP_GATT_OK;
    if (param->write.offset > PREPARE_BUF_MAX_SIZE) {
        status = ESP_GATT_INVALID_OFFSET;
    } else if ((param->write.offset + param->write.len) > PREPARE_BUF_MAX_SIZE) {
        status = ESP_GATT_INVALID_ATTR_LEN;
    }
    if (status == ESP_GATT_OK && prepare_write_env->prepare_buf == NULL) {
        prepare_write_env->prepare_buf = (uint8_t *)malloc(PREPARE_BUF_MAX_SIZE * sizeof(uint8_t));
        prepare_write_env->prepare_len = 0;
        if (prepare_write_env->prepare_buf == NULL) {
            ESP_LOGE(BLE_TAG, "%s, Gatt_server prep no mem", __func__);
            status = ESP_GATT_NO_RESOURCES;
        }
    }

    //send response when param->write.need_rsp is true 
    if (param->write.need_rsp){
        esp_gatt_rsp_t *gatt_rsp = (esp_gatt_rsp_t *)malloc(sizeof(esp_gatt_rsp_t));
        if (gatt_rsp != NULL){
            gatt_rsp->attr_value.len = param->write.len;
            gatt_rsp->attr_value.handle = param->write.handle;
            gatt_rsp->attr_value.offset = param->write.offset;
            gatt_rsp->attr_value.auth_req = ESP_GATT_AUTH_REQ_NONE;
            memcpy(gatt_rsp->attr_value.value, param->write.value, param->write.len);
            esp_err_t response_err = esp_ble_gatts_send_response(gatts_if, param->write.conn_id, param->write.trans_id, status, gatt_rsp);
            if (response_err != ESP_OK) {
               ESP_LOGE(BLE_TAG, "Send response error");
            }
            free(gatt_rsp);
        }else{
            ESP_LOGE(BLE_TAG, "%s, malloc failed", __func__);
            status = ESP_GATT_NO_RESOURCES;
        }
    }
    if (status != ESP_GATT_OK){
        return;
    }
    memcpy(prepare_write_env->prepare_buf + param->write.offset,
           param->write.value,
           param->write.len);
    prepare_write_env->prepare_len += param->write.len;

}
//暂时用不到
void example_exec_write_event_env(prepare_type_env_t *prepare_write_env, esp_ble_gatts_cb_param_t *param){
    if (param->exec_write.exec_write_flag == ESP_GATT_PREP_WRITE_EXEC && prepare_write_env->prepare_buf){
        esp_log_buffer_hex(BLE_TAG, prepare_write_env->prepare_buf, prepare_write_env->prepare_len);
    }else{
        ESP_LOGI(BLE_TAG,"ESP_GATT_PREP_WRITE_CANCEL");
    }
    if (prepare_write_env->prepare_buf) {
        free(prepare_write_env->prepare_buf);
        prepare_write_env->prepare_buf = NULL;
    }
    prepare_write_env->prepare_len = 0;
}



// GATT 服务器事件处理函数
// 用于处理与 GATT 服务器相关的各类事件，如连接、读写操作等
void gatts_profile_event_handler(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param)
{
    switch (event) {
        // 处理注册事件，ESP_GATTS_REG_EVT
        case ESP_GATTS_REG_EVT:{
            // 设置设备名称
            esp_err_t set_dev_name_ret = esp_ble_gap_set_device_name(SAMPLE_DEVICE_NAME);
            if (set_dev_name_ret){
                ESP_LOGE(BLE_TAG, "set device name failed, error code = %x", set_dev_name_ret);
            }

    #ifdef CONFIG_SET_RAW_ADV_DATA
            // 配置原始广告数据
            esp_err_t raw_adv_ret = esp_ble_gap_config_adv_data_raw(raw_adv_data, sizeof(raw_adv_data));
            if (raw_adv_ret){
                ESP_LOGE(BLE_TAG, "config raw adv data failed, error code = %x ", raw_adv_ret);
            }
            adv_config_done |= ADV_CONFIG_FLAG;  // 设置广告数据配置完成标志

            // 配置扫描响应数据
            esp_err_t raw_scan_ret = esp_ble_gap_config_scan_rsp_data_raw(raw_scan_rsp_data, sizeof(raw_scan_rsp_data));
            if (raw_scan_ret){
                ESP_LOGE(BLE_TAG, "config raw scan rsp data failed, error code = %x", raw_scan_ret);
            }
            adv_config_done |= SCAN_RSP_CONFIG_FLAG;  // 设置扫描响应数据配置完成标志
    // #else
    //         //config adv data
    //         esp_err_t ret = esp_ble_gap_config_adv_data(&adv_data);
    //         if (ret){
    //             ESP_LOGE(BLE_TAG, "config adv data failed, error code = %x", ret);
    //         }
    //         adv_config_done |= ADV_CONFIG_FLAG;
    //         //config scan response data
    //         ret = esp_ble_gap_config_adv_data(&scan_rsp_data);
    //         if (ret){
    //             ESP_LOGE(BLE_TAG, "config scan response data failed, error code = %x", ret);
    //         }
    //         adv_config_done |= SCAN_RSP_CONFIG_FLAG;
    #endif

            // 创建 GATT 属性表
            esp_err_t create_attr_ret = esp_ble_gatts_create_attr_tab(gatt_db, gatts_if, HRS_IDX_NB, SVC_INST_ID);
            if (create_attr_ret){
                ESP_LOGE(BLE_TAG, "create attr table failed, error code = %x", create_attr_ret);
            }
        }
        break;

        // 处理读取事件，ESP_GATTS_READ_EVT
        case ESP_GATTS_READ_EVT:
            ESP_LOGI(BLE_TAG, "ESP_GATTS_READ_EVT");
        break;

        // 处理写入事件，ESP_GATTS_WRITE_EVT
        case ESP_GATTS_WRITE_EVT:
            // 如果不是预备写事件
            if (!param->write.is_prep){
                // 输出写入操作的详细信息
                ESP_LOGI(BLE_TAG, "GATT_WRITE_EVT, handle = %d, value len = %d, value :", param->write.handle, param->write.len);
                esp_log_buffer_hex(BLE_TAG, param->write.value, param->write.len);

                // 判断数据内容，如果数据长度大于等于5，并且首位为0xFF，尾位为0xFE
                if (param->write.len>=5){
                    if (param->write.value[0]==0xFF && param->write.value[param->write.len-1]==0xFE){
                        //send_count=0;  // 重置发送计数
                        //notify_flag=true;  // 启用通知标志
                    }
                }

                // 检查是否是手柄服务配置的特征值
                if (heart_rate_handle_table[IDX_CHAR_CFG_A] == param->write.handle && param->write.len == 2){
                    uint16_t descr_value = param->write.value[1]<<8 | param->write.value[0];

                    // 开启通知
                    if (descr_value == 0x0001){
                        ESP_LOGI(BLE_TAG, "notify enable");
                        //send_count=0;
                        //notify_flag=true;
                    }
                    // 开启指示
                    else if (descr_value == 0x0002){
                        ESP_LOGI(BLE_TAG, "indicate enable");
                        uint8_t indicate_data[15];
                        for (int i = 0; i < sizeof(indicate_data); ++i)
                        {
                            indicate_data[i] = i % 0xff;
                        }
                        // 发送指示
                        esp_ble_gatts_send_indicate(gatts_if, param->write.conn_id, heart_rate_handle_table[IDX_CHAR_VAL_A],
                                            sizeof(indicate_data), indicate_data, true);
                    }
                    // 关闭通知/指示
                    else if (descr_value == 0x0000){
                        ESP_LOGI(BLE_TAG, "notify/indicate disable ");
                        // notify_flag=false;
                    }else{
                        ESP_LOGE(BLE_TAG, "unknown descr value");
                        esp_log_buffer_hex(BLE_TAG, param->write.value, param->write.len);
                    }
                }

                // 如果需要响应写操作，发送响应
                if (param->write.need_rsp){
                    esp_ble_gatts_send_response(gatts_if, param->write.conn_id, param->write.trans_id, ESP_GATT_OK, NULL);
                }
            }
            else {
                // 处理预备写事件
                example_prepare_write_event_env(gatts_if, &prepare_write_env, param);
            }
        break;

        // 处理执行写操作事件，ESP_GATTS_EXEC_WRITE_EVT
        case ESP_GATTS_EXEC_WRITE_EVT:
            ESP_LOGI(BLE_TAG, "ESP_GATTS_EXEC_WRITE_EVT");
            example_exec_write_event_env(&prepare_write_env, param);
        break;

        // 处理 MTU 设置事件，ESP_GATTS_MTU_EVT
        case ESP_GATTS_MTU_EVT:
            ESP_LOGI(BLE_TAG, "ESP_GATTS_MTU_EVT, MTU %d", param->mtu.mtu);
        break;

        // 处理确认事件，ESP_GATTS_CONF_EVT
        case ESP_GATTS_CONF_EVT:
            //ESP_LOGI(BLE_TAG, "ESP_GATTS_CONF_EVT, status = %d, attr_handle %d", param->conf.status, param->conf.handle);
        break;

        // 处理服务启动事件，ESP_GATTS_START_EVT
        case ESP_GATTS_START_EVT:
            ESP_LOGI(BLE_TAG, "SERVICE_START_EVT, status %d, service_handle %d", param->start.status, param->start.service_handle);
        break;

        // 处理连接事件，ESP_GATTS_CONNECT_EVT
        case ESP_GATTS_CONNECT_EVT:
            ESP_LOGI(BLE_TAG, "ESP_GATTS_CONNECT_EVT, conn_id = %d", param->connect.conn_id);
            esp_log_buffer_hex(BLE_TAG, param->connect.remote_bda, 6);

            // 更新连接参数
            esp_ble_conn_update_params_t conn_params = {0};
            memcpy(conn_params.bda, param->connect.remote_bda, sizeof(esp_bd_addr_t));
            conn_params.latency = 0;
            conn_params.max_int = 0x20;    // max_int = 0x20*1.25ms = 40ms
            conn_params.min_int = 0x10;    // min_int = 0x10*1.25ms = 20ms
            conn_params.timeout = 400;     // timeout = 400*10ms = 4000ms
            esp_ble_gap_update_conn_params(&conn_params);
            connected=1;
        break;

        // 处理断开连接事件，ESP_GATTS_DISCONNECT_EVT
        case ESP_GATTS_DISCONNECT_EVT:
            ESP_LOGI(BLE_TAG, "ESP_GATTS_DISCONNECT_EVT, reason = 0x%x", param->disconnect.reason);
            // 重新开始广告
            esp_ble_gap_start_advertising(&adv_params);
            connected=0;
        break;

        // 处理创建属性表事件，ESP_GATTS_CREAT_ATTR_TAB_EVT
        case ESP_GATTS_CREAT_ATTR_TAB_EVT:{
            if (param->add_attr_tab.status != ESP_GATT_OK){
                ESP_LOGE(BLE_TAG, "create attribute table failed, error code=0x%x", param->add_attr_tab.status);
            }
            else if (param->add_attr_tab.num_handle != HRS_IDX_NB){
                ESP_LOGE(BLE_TAG, "create attribute table abnormally, num_handle (%d) \
                        doesn't equal to HRS_IDX_NB(%d)", param->add_attr_tab.num_handle, HRS_IDX_NB);
            }
            else {
                ESP_LOGI(BLE_TAG, "create attribute table successfully, the number handle = %d", param->add_attr_tab.num_handle);
                memcpy(heart_rate_handle_table, param->add_attr_tab.handles, sizeof(heart_rate_handle_table));
                esp_ble_gatts_start_service(heart_rate_handle_table[IDX_SVC]);
            }
            break;
        }

        // 默认事件
        case ESP_GATTS_STOP_EVT:
        case ESP_GATTS_OPEN_EVT:
        case ESP_GATTS_CANCEL_OPEN_EVT:
        case ESP_GATTS_CLOSE_EVT:
        case ESP_GATTS_LISTEN_EVT:
        case ESP_GATTS_CONGEST_EVT:
        case ESP_GATTS_UNREG_EVT:
        case ESP_GATTS_DELETE_EVT:
        default:
            break;
    }
}

// GATT 事件处理回调函数
// 该函数用于处理来自 GATT 服务器的各种事件
void gatts_event_handler(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param)
{
    // 如果事件是注册事件（ESP_GATTS_REG_EVT），即应用程序初始化时的注册过程
    if (event == ESP_GATTS_REG_EVT) {
        // 检查应用程序是否注册成功
        if (param->reg.status == ESP_GATT_OK) {
            // 如果注册成功，保存对应的 gatts_if（GATT 接口）到配置文件中
            heart_rate_profile_tab[PROFILE_APP_IDX].gatts_if = gatts_if;
        } else {
            // 如果注册失败，打印错误信息，包括应用程序 ID 和状态码
            ESP_LOGE(BLE_TAG, "reg app failed, app_id %04x, status %d",
                    param->reg.app_id,
                    param->reg.status);
            return;  // 注册失败，直接返回
        }
    }

    do {
        int idx;
        // 遍历所有的配置文件（PROFILE_NUM 是配置文件数量的常量）
        for (idx = 0; idx < PROFILE_NUM; idx++) {
            // ESP_GATT_IF_NONE：表示没有指定特定的 gatt_if，需要调用每个配置文件的回调函数 
            if (gatts_if == ESP_GATT_IF_NONE || gatts_if == heart_rate_profile_tab[idx].gatts_if) {
                // 如果该配置文件有注册回调函数，则调用回调函数处理事件
                if (heart_rate_profile_tab[idx].gatts_cb) {
                    // 调用指定的回调函数，传入事件类型、GATT 接口、参数
                    heart_rate_profile_tab[idx].gatts_cb(event, gatts_if, param);
                }
            }
        }
    } while (0); 
}


void ble_init(){
    // 初始化蓝牙控制器配置，使用默认配置
    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();

    // 初始化蓝牙控制器，传入配置结构体
    esp_err_t ret = esp_bt_controller_init(&bt_cfg);
    if (ret) {
        // 如果初始化失败，打印错误信息并返回
        ESP_LOGE(BLE_TAG, "%s enable controller failed: %s", __func__, esp_err_to_name(ret));
        return;
    }

    // 启动蓝牙控制器，设置为 BLE 模式
    ret = esp_bt_controller_enable(ESP_BT_MODE_BLE);
    if (ret) {
        // 如果启动失败，打印错误信息并返回
        ESP_LOGE(BLE_TAG, "%s enable controller failed: %s", __func__, esp_err_to_name(ret));
        return;
    }

    // 初始化蓝牙堆栈（Bluedroid）
    ret = esp_bluedroid_init();
    if (ret) {
        // 如果初始化失败，打印错误信息并返回
        ESP_LOGE(BLE_TAG, "%s init bluetooth failed: %s", __func__, esp_err_to_name(ret));
        return;
    }

    // 启动蓝牙堆栈（Bluedroid）
    ret = esp_bluedroid_enable();
    if (ret) {
        // 如果启用失败，打印错误信息并返回
        ESP_LOGE(BLE_TAG, "%s enable bluetooth failed: %s", __func__, esp_err_to_name(ret));
        return;
    }

    // 注册 GATT 服务事件回调函数
    ret = esp_ble_gatts_register_callback(gatts_event_handler);
    if (ret) {
        // 如果注册失败，打印错误信息并返回
        ESP_LOGE(BLE_TAG, "gatts register error, error code = %x", ret);
        return;
    }

    // 注册 GAP（蓝牙设备间通信）事件回调函数
    ret = esp_ble_gap_register_callback(gap_event_handler);
    if (ret) {
        // 如果注册失败，打印错误信息并返回
        ESP_LOGE(BLE_TAG, "gap register error, error code = %x", ret);
        return;
    }

    // 注册 GATT 应用程序，指定应用程序 ID
    ret = esp_ble_gatts_app_register(ESP_APP_ID);
    if (ret) {
        // 如果注册失败，打印错误信息并返回
        ESP_LOGE(BLE_TAG, "gatts app register error, error code = %x", ret);
        return;
    }

    // 设置本地设备的最大传输单元（MTU）为500字节
    esp_err_t local_mtu_ret = esp_ble_gatt_set_local_mtu(150);
    if (local_mtu_ret) {
        // 如果设置失败，打印错误信息
        ESP_LOGE(BLE_TAG, "set local MTU failed, error code = %x", local_mtu_ret);
    }
}
    
*/