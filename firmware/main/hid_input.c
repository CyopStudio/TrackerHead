#include "hid_input.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_bt_defs.h"
#include "esp_gattc_api.h"
#include "esp_hidh.h"
#include "esp_hidh_gattc.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "hid_scan.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#define BIT_CONNECTED BIT0
#define BIT_CLOSED BIT1
// esp_hidh waits without a time limit for each answer while it opens a BLE
// keyboard. If one drops out half way, only a restart frees it.
#define OPEN_LIMIT_US (45 * 1000 * 1000)
#define CLASSIC_OPEN_MS 15000

static const char *TAG = "hid_input";
static hid_input_cb_t s_cb;
static EventGroupHandle_t s_events;
static volatile hid_input_status_t s_status = HID_INPUT_PAIRING;

// Touched on the HID event task only.
static esp_hidh_dev_t *volatile s_dev; // (send_lights() only reads it)
static hid_layout_t s_layout;
static hid_state_t s_state;

static hid_peer_t s_peer; // the keyboard being opened, or the saved one
static volatile bool s_saved;

// ---------------------------------------------------------------- saved keyboard

static bool load_peer(void)
{
    nvs_handle_t nvs;
    if (nvs_open("trackerhead", NVS_READONLY, &nvs) != ESP_OK) {
        return false;
    }
    size_t size = sizeof(s_peer);
    const bool ok = nvs_get_blob(nvs, "keyboard", &s_peer, &size) == ESP_OK &&
                    size == sizeof(s_peer);
    nvs_close(nvs);
    return ok;
}

static void save_peer(void)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("trackerhead", NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_blob(nvs, "keyboard", &s_peer, sizeof(s_peer));
        if (err == ESP_OK) {
            err = nvs_commit(nvs);
        }
        nvs_close(nvs);
    }
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "keyboard remembered");
        s_saved = true;
    } else {
        ESP_LOGE(TAG, "can't save the keyboard: %s", esp_err_to_name(err));
    }
}

void hid_input_forget(void)
{
    // The Bluetooth stack keeps its pairing keys in NVS as well.
    ESP_LOGW(TAG, "forgetting the keyboard, restarting");
    ESP_ERROR_CHECK(nvs_flash_erase());
    esp_restart();
}

// ---------------------------------------------------------------- the lights

static volatile bool s_num;

static void send_lights(void)
{
    esp_hidh_dev_t *dev = s_dev;
    size_t count = 0;
    esp_hid_report_item_t *reports = NULL;
    if (dev == NULL || esp_hidh_dev_reports_get(dev, &count, &reports) != ESP_OK) {
        return;
    }
    for (size_t i = 0; i < count; i++) {
        if (reports[i].report_type != ESP_HID_REPORT_TYPE_OUTPUT ||
            reports[i].usage != ESP_HID_USAGE_KEYBOARD || reports[i].value_len < 1 ||
            reports[i].protocol_mode != ESP_HID_PROTOCOL_MODE_REPORT) {
            continue;
        }
        uint8_t lights = s_num ? 1 : 0; // bit 0 = Num Lock
        const esp_err_t err =
            esp_hidh_dev_output_set(dev, reports[i].map_index, reports[i].report_id, &lights, 1);
        ESP_LOGI(TAG, "Num light %s: %s", s_num ? "on" : "off", esp_err_to_name(err));
        free(reports);
        return;
    }
    ESP_LOGW(TAG, "the keyboard has no lights to set");
    free(reports);
}

void hid_input_num_light(bool on)
{
    s_num = on;
    send_lights();
}

// ---------------------------------------------------------------- HID events

static void read_layout(esp_hidh_dev_t *dev)
{
    size_t count = 0;
    esp_hid_raw_report_map_t *maps = NULL;
    memset(&s_layout, 0, sizeof(s_layout));
    memset(&s_state, 0, sizeof(s_state));
    if (esp_hidh_dev_report_maps_get(dev, &count, &maps) != ESP_OK) {
        count = 0;
    }
    for (size_t i = 0; i < count; i++) {
        if (maps[i].data == NULL) {
            continue;
        }
        ESP_LOGI(TAG, "report descriptor %u, %u bytes:", (unsigned)i, (unsigned)maps[i].len);
        ESP_LOG_BUFFER_HEX(TAG, maps[i].data, maps[i].len);
        hid_layout_add(&s_layout, (uint8_t)i, maps[i].data, maps[i].len);
    }
    for (size_t i = 0; i < s_layout.count; i++) {
        const hid_key_field_t *f = &s_layout.fields[i];
        ESP_LOGI(TAG, "keys: map %u report %u bit %u, %u x %u bits, %s from usage 0x%02x",
                 f->map_index, f->report_id, f->bit_offset, f->count, f->bit_size,
                 f->is_array ? "list" : "bitmap", f->usage_min);
    }
    if (s_layout.count == 0) {
        ESP_LOGW(TAG, "no keys in the report descriptor: assuming the standard 8-byte report");
    }
}

static void on_input(const esp_hidh_event_data_t *p)
{
    const uint8_t map = p->input.map_index;
    const uint8_t id = (uint8_t)p->input.report_id;
#if CONFIG_TH_LOG_REPORTS
    ESP_LOGI(TAG, "report: map %u id %u, %u bytes", map, id, p->input.length);
    ESP_LOG_BUFFER_HEX(TAG, p->input.data, p->input.length);
#endif
    if (s_layout.count == 0 && p->input.usage == ESP_HID_USAGE_KEYBOARD && p->input.length == 8) {
        s_layout.fields[0] = (hid_key_field_t) {
            .map_index = map, .report_id = id, .bit_size = 1, .count = 8, .usage_min = 0xE0,
        };
        s_layout.fields[1] = (hid_key_field_t) {
            .map_index = map, .report_id = id, .is_array = true, .bit_size = 8,
            .bit_offset = 16, .count = 6,
        };
        s_layout.count = 2;
    }
    hid_keys_t keys;
    if (!hid_state_update(&s_state, &s_layout, map, id, p->input.data, p->input.length, &keys)) {
        return;
    }
    if (!s_saved) {
        save_peer(); // only a keyboard that really types is remembered
    }
    s_cb(&keys);
}

static void hidh_cb(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    const esp_hidh_event_data_t *p = data;
    switch ((esp_hidh_event_t)id) {
    case ESP_HIDH_OPEN_EVENT:
        if (p->open.status != ESP_OK || p->open.dev == NULL) {
            ESP_LOGW(TAG, "connection failed");
            xEventGroupSetBits(s_events, BIT_CLOSED);
            break;
        }
        s_dev = p->open.dev;
        ESP_LOGI(TAG, "connected: %s", esp_hidh_dev_name_get(s_dev) ? esp_hidh_dev_name_get(s_dev) : "?");
        esp_hidh_dev_dump(s_dev, stdout);
        read_layout(s_dev);
        s_status = HID_INPUT_CONNECTED;
        xEventGroupSetBits(s_events, BIT_CONNECTED);
        break;
    case ESP_HIDH_INPUT_EVENT:
        if (p->input.dev == s_dev) {
            on_input(p);
        }
        break;
    case ESP_HIDH_BATTERY_EVENT:
        ESP_LOGI(TAG, "keyboard battery: %u%%", p->battery.level);
        break;
    case ESP_HIDH_CLOSE_EVENT:
        if (s_dev != NULL && p->close.dev != s_dev) {
            break;
        }
        ESP_LOGI(TAG, "disconnected");
        s_dev = NULL;
        s_status = s_saved ? HID_INPUT_WAITING : HID_INPUT_PAIRING;
        s_cb(NULL);
        xEventGroupClearBits(s_events, BIT_CONNECTED);
        xEventGroupSetBits(s_events, BIT_CLOSED);
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------- connecting

static void open_timed_out(void *arg)
{
    ESP_LOGE(TAG, "the connection hangs, restarting");
    esp_restart();
}

static void connect_task(void *arg)
{
    esp_timer_handle_t limit;
    const esp_timer_create_args_t args = { .callback = open_timed_out, .name = "hid_open" };
    ESP_ERROR_CHECK(esp_timer_create(&args, &limit));

    for (;;) {
        // A paired Classic keyboard can also connect by itself.
        if (xEventGroupGetBits(s_events) & BIT_CONNECTED) {
            send_lights(); // as it was before the keyboard went to sleep
            xEventGroupWaitBits(s_events, BIT_CLOSED, pdTRUE, pdTRUE, portMAX_DELAY);
            continue;
        }
        if (!s_saved) {
            ESP_LOGI(TAG, "searching: put the keyboard in Bluetooth pairing mode");
            hid_peer_t found;
            if (!hid_scan_find(&found)) {
                continue;
            }
            s_peer = found;
        }
        xEventGroupClearBits(s_events, BIT_CLOSED);
        if (xEventGroupGetBits(s_events) & BIT_CONNECTED) {
            continue;
        }
        if (s_peer.transport == ESP_HID_TRANSPORT_BLE) {
            // Returns when connected, or after CONFIG_BT_BLE_ESTAB_LINK_CONN_TOUT.
            ESP_ERROR_CHECK(esp_timer_start_once(limit, OPEN_LIMIT_US));
            esp_hidh_dev_t *dev =
                esp_hidh_dev_open(s_peer.bda, ESP_HID_TRANSPORT_BLE, s_peer.addr_type);
            esp_timer_stop(limit);
            if (dev == NULL) {
                vTaskDelay(pdMS_TO_TICKS(200));
                continue;
            }
        } else {
            esp_hidh_dev_open(s_peer.bda, ESP_HID_TRANSPORT_BT, 0);
        }
        const EventBits_t bits =
            xEventGroupWaitBits(s_events, BIT_CONNECTED | BIT_CLOSED, pdFALSE, pdFALSE,
                                pdMS_TO_TICKS(CLASSIC_OPEN_MS));
        if (!(bits & BIT_CONNECTED)) {
            vTaskDelay(pdMS_TO_TICKS(2000)); // leaves the radio free for the keyboard's own call
        }
    }
}

void hid_input_start(hid_input_cb_t cb)
{
    s_cb = cb;
    s_events = xEventGroupCreate();
    configASSERT(s_events);
    s_saved = load_peer();
    s_status = s_saved ? HID_INPUT_WAITING : HID_INPUT_PAIRING;

    hid_scan_init();
    ESP_ERROR_CHECK(esp_ble_gattc_register_callback(esp_hidh_gattc_event_handler));
    const esp_hidh_config_t config = {
        .callback = hidh_cb,
        .event_stack_size = 4096,
    };
    ESP_ERROR_CHECK(esp_hidh_init(&config));
    configASSERT(xTaskCreate(connect_task, "hid_connect", 6 * 1024, NULL, 2, NULL) == pdPASS);
}

hid_input_status_t hid_input_status(void)
{
    return s_status;
}
