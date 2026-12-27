#include "hid_scan.h"

#include <string.h>

#include "esp_bt.h"
#include "esp_bt_device.h"
#include "esp_bt_main.h"
#include "esp_check.h"
#include "esp_gap_ble_api.h"
#include "esp_gap_bt_api.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

#define SCAN_SECONDS 5
#define UUID_HID_SERVICE 0x1812

#define BIT_BLE_READY BIT0
#define BIT_BLE_DONE BIT1
#define BIT_BT_DONE BIT2

static const char *TAG = "hid_scan";
static EventGroupHandle_t s_events;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static hid_peer_t s_best;
static int s_best_score;

static void offer(uint8_t transport, const uint8_t *bda, uint8_t addr_type, int rssi,
                  const char *name, int name_len)
{
    ESP_LOGI(TAG, "keyboard: %s " ESP_BD_ADDR_STR " rssi %d '%.*s'",
             transport == ESP_HID_TRANSPORT_BLE ? "BLE" : "Classic", ESP_BD_ADDR_HEX(bda), rssi,
             name_len, name);
    const int score = rssi + (transport == ESP_HID_TRANSPORT_BLE ? 2000 : 1000);
    portENTER_CRITICAL(&s_lock);
    if (score > s_best_score) {
        s_best_score = score;
        memcpy(s_best.bda, bda, sizeof(s_best.bda));
        s_best.addr_type = addr_type;
        s_best.transport = transport;
    }
    portEXIT_CRITICAL(&s_lock);
}

// ---------------------------------------------------------------- BLE

static bool has_hid_service(uint8_t *adv, uint16_t len)
{
    const uint8_t types[] = { ESP_BLE_AD_TYPE_16SRV_CMPL, ESP_BLE_AD_TYPE_16SRV_PART };
    for (size_t t = 0; t < sizeof(types); t++) {
        uint8_t n = 0;
        const uint8_t *d = esp_ble_resolve_adv_data_by_type(adv, len, types[t], &n);
        for (int i = 0; d && i + 1 < n; i += 2) {
            if ((d[i] | d[i + 1] << 8) == UUID_HID_SERVICE) {
                return true;
            }
        }
    }
    return false;
}

static void on_ble_result(struct ble_scan_result_evt_param *r)
{
    const uint16_t len = r->adv_data_len + r->scan_rsp_len;
    uint8_t n = 0;
    const uint8_t *d =
        esp_ble_resolve_adv_data_by_type(r->ble_adv, len, ESP_BLE_AD_TYPE_APPEARANCE, &n);
    const uint16_t appearance = d && n >= 2 ? d[0] | d[1] << 8 : 0;
    if (appearance > ESP_HID_APPEARANCE_KEYBOARD && appearance <= ESP_HID_APPEARANCE_GAMEPAD) {
        return; // a mouse, joystick or gamepad
    }
    if (appearance != ESP_HID_APPEARANCE_KEYBOARD && !has_hid_service(r->ble_adv, len)) {
        return;
    }
    uint8_t name_len = 0;
    const uint8_t *name =
        esp_ble_resolve_adv_data_by_type(r->ble_adv, len, ESP_BLE_AD_TYPE_NAME_CMPL, &name_len);
    if (name == NULL) {
        name = esp_ble_resolve_adv_data_by_type(r->ble_adv, len, ESP_BLE_AD_TYPE_NAME_SHORT,
                                                &name_len);
    }
    offer(ESP_HID_TRANSPORT_BLE, r->bda, r->ble_addr_type, r->rssi, name ? (const char *)name : "",
          name ? name_len : 0);
}

static void ble_gap_cb(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *p)
{
    switch (event) {
    case ESP_GAP_BLE_SCAN_PARAM_SET_COMPLETE_EVT:
        xEventGroupSetBits(s_events, BIT_BLE_READY);
        break;
    case ESP_GAP_BLE_SCAN_START_COMPLETE_EVT:
        if (p->scan_start_cmpl.status != ESP_BT_STATUS_SUCCESS) {
            xEventGroupSetBits(s_events, BIT_BLE_DONE);
        }
        break;
    case ESP_GAP_BLE_SCAN_RESULT_EVT:
        if (p->scan_rst.search_evt == ESP_GAP_SEARCH_INQ_RES_EVT) {
            on_ble_result(&p->scan_rst);
        } else if (p->scan_rst.search_evt == ESP_GAP_SEARCH_INQ_CMPL_EVT) {
            xEventGroupSetBits(s_events, BIT_BLE_DONE);
        }
        break;
    case ESP_GAP_BLE_SEC_REQ_EVT:
        esp_ble_gap_security_rsp(p->ble_security.ble_req.bd_addr, true);
        break;
    case ESP_GAP_BLE_NC_REQ_EVT:
        esp_ble_confirm_reply(p->ble_security.key_notif.bd_addr, true);
        break;
    case ESP_GAP_BLE_AUTH_CMPL_EVT:
        if (p->ble_security.auth_cmpl.success) {
            ESP_LOGI(TAG, "BLE paired");
        } else {
            // The keyboard has forgotten us (or its key changed): drop our key
            // too, so that the next connection pairs from the start.
            ESP_LOGW(TAG, "BLE pairing failed: 0x%x", p->ble_security.auth_cmpl.fail_reason);
            esp_ble_remove_bond_device(p->ble_security.auth_cmpl.bd_addr);
        }
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------- Classic

static void on_bt_result(struct disc_res_param *r)
{
    uint32_t cod = 0;
    int rssi = -100;
    const uint8_t *name = NULL;
    uint8_t name_len = 0;
    for (int i = 0; i < r->num_prop; i++) {
        const esp_bt_gap_dev_prop_t *p = &r->prop[i];
        if (p->type == ESP_BT_GAP_DEV_PROP_COD) {
            memcpy(&cod, p->val, sizeof(cod));
        } else if (p->type == ESP_BT_GAP_DEV_PROP_RSSI) {
            rssi = *(int8_t *)p->val;
        } else if (p->type == ESP_BT_GAP_DEV_PROP_EIR) {
            name = esp_bt_gap_resolve_eir_data(p->val, ESP_BT_EIR_TYPE_CMPL_LOCAL_NAME, &name_len);
        }
    }
    // Class of device: major class "peripheral", with the keyboard bit.
    if ((cod >> 8 & 0x1F) == 5 && (cod & 0x40)) {
        offer(ESP_HID_TRANSPORT_BT, r->bda, 0, rssi, name ? (const char *)name : "",
              name ? name_len : 0);
    }
}

static void bt_gap_cb(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *p)
{
    switch (event) {
    case ESP_BT_GAP_DISC_RES_EVT:
        on_bt_result(&p->disc_res);
        break;
    case ESP_BT_GAP_DISC_STATE_CHANGED_EVT:
        if (p->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STOPPED) {
            xEventGroupSetBits(s_events, BIT_BT_DONE);
        }
        break;
    case ESP_BT_GAP_CFM_REQ_EVT:
        esp_bt_gap_ssp_confirm_reply(p->cfm_req.bda, true);
        break;
    case ESP_BT_GAP_PIN_REQ_EVT: {
        esp_bt_pin_code_t pin = { '0', '0', '0', '0' };
        ESP_LOGW(TAG, "the keyboard wants a PIN: type 0000 and Enter on it");
        esp_bt_gap_pin_reply(p->pin_req.bda, true, 4, pin);
        break;
    }
    case ESP_BT_GAP_AUTH_CMPL_EVT:
        ESP_LOGI(TAG, "Classic pairing: %s",
                 p->auth_cmpl.stat == ESP_BT_STATUS_SUCCESS ? "ok" : "failed");
        break;
    default:
        break;
    }
}

// ----------------------------------------------------------------

void hid_scan_init(void)
{
    s_events = xEventGroupCreate();
    configASSERT(s_events);

    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_bt_controller_init(&bt_cfg));
    ESP_ERROR_CHECK(esp_bt_controller_enable(ESP_BT_MODE_BTDM));
    ESP_ERROR_CHECK(esp_bluedroid_init());
    ESP_ERROR_CHECK(esp_bluedroid_enable());

    // No screen and no keys on this side: both kinds pair without a code.
    ESP_ERROR_CHECK(esp_ble_gap_register_callback(ble_gap_cb));
    uint8_t auth = ESP_LE_AUTH_REQ_SC_BOND;
    uint8_t io = ESP_IO_CAP_NONE;
    uint8_t keys = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
    uint8_t key_size = 16;
    ESP_ERROR_CHECK(esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE, &auth, 1));
    ESP_ERROR_CHECK(esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &io, 1));
    ESP_ERROR_CHECK(esp_ble_gap_set_security_param(ESP_BLE_SM_SET_INIT_KEY, &keys, 1));
    ESP_ERROR_CHECK(esp_ble_gap_set_security_param(ESP_BLE_SM_SET_RSP_KEY, &keys, 1));
    ESP_ERROR_CHECK(esp_ble_gap_set_security_param(ESP_BLE_SM_MAX_KEY_SIZE, &key_size, 1));

    ESP_ERROR_CHECK(esp_bt_gap_register_callback(bt_gap_cb));
    esp_bt_io_cap_t bt_io = ESP_BT_IO_CAP_NONE;
    ESP_ERROR_CHECK(esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE, &bt_io, sizeof(uint8_t)));
    esp_bt_pin_code_t no_pin = { 0 };
    ESP_ERROR_CHECK(esp_bt_gap_set_pin(ESP_BT_PIN_TYPE_VARIABLE, 0, no_pin));
    // A paired Classic keyboard calls us back when a key wakes it.
    ESP_ERROR_CHECK(esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_NON_DISCOVERABLE));
}

bool hid_scan_find(hid_peer_t *peer)
{
    static esp_ble_scan_params_t params = {
        .scan_type = BLE_SCAN_TYPE_ACTIVE,
        .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
        .scan_filter_policy = BLE_SCAN_FILTER_ALLOW_ALL,
        .scan_interval = 0x50,
        .scan_window = 0x30,
        .scan_duplicate = BLE_SCAN_DUPLICATE_ENABLE,
    };
    const TickType_t limit = pdMS_TO_TICKS((SCAN_SECONDS + 5) * 1000);
    s_best_score = 0;
    xEventGroupClearBits(s_events, BIT_BLE_READY | BIT_BLE_DONE | BIT_BT_DONE);

    EventBits_t wait = 0;
    if (esp_ble_gap_set_scan_params(&params) == ESP_OK &&
        (xEventGroupWaitBits(s_events, BIT_BLE_READY, pdTRUE, pdTRUE, limit) & BIT_BLE_READY) &&
        esp_ble_gap_start_scanning(SCAN_SECONDS) == ESP_OK) {
        wait |= BIT_BLE_DONE;
    }
    // The inquiry length is in units of 1.28 s.
    if (esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY, SCAN_SECONDS * 100 / 128, 0) ==
        ESP_OK) {
        wait |= BIT_BT_DONE;
    }
    if (wait == 0) {
        ESP_LOGE(TAG, "the search didn't start");
        vTaskDelay(pdMS_TO_TICKS(1000));
        return false;
    }
    xEventGroupWaitBits(s_events, wait, pdTRUE, pdTRUE, limit);
    *peer = s_best;
    return s_best_score > 0;
}
