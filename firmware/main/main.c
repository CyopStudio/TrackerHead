// TrackerHead: a Bluetooth keyboard types into the Tracker over MIDI.
// Keyboard -> hid_input -> key_typing (key_map) -> midi_out -> Tracker.
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "hid_input.h"
#include "key_typing.h"
#include "midi_out.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#define POLL_MS 20
#define FORGET_HOLD_MS 3000

static const char *TAG = "trackerhead";

typedef struct {
    bool connected;
    hid_keys_t keys;
} key_event_t;

static QueueHandle_t s_keys;

static uint32_t now_ms(void)
{
    return pdTICKS_TO_MS(xTaskGetTickCount());
}

static void send_key(key_cc_t msg)
{
    const char *kind = msg.cc == CC_CHAR ? "char" : msg.cc == CC_NAV ? "nav" : "modifiers";
    const bool printable = msg.cc == CC_CHAR && msg.value > ' ' && msg.value < 127;
    ESP_LOGI(TAG, "MIDI ch %d CC %u = %u (%s %c)", TYPING_CHANNEL, msg.cc, msg.value, kind,
             printable ? msg.value : ' ');
    midi_out_cc(TYPING_CHANNEL, msg.cc, msg.value);
}

static void on_keys(const hid_keys_t *keys)
{
    key_event_t event = { .connected = keys != NULL };
    if (keys) {
        event.keys = *keys;
    }
    if (xQueueSend(s_keys, &event, pdMS_TO_TICKS(50)) != pdTRUE) {
        ESP_LOGW(TAG, "key queue full");
    }
}

static void typing_task(void *arg)
{
    static typing_t typing;
    typing_init(&typing, send_key, CONFIG_TH_REPEAT_DELAY_MS, CONFIG_TH_REPEAT_INTERVAL_MS);
    typing.num_changed = hid_input_num_light;
    for (;;) {
        const uint32_t wait = typing_poll(&typing, now_ms());
        key_event_t event;
        if (xQueueReceive(s_keys, &event,
                          wait == TYPING_IDLE ? portMAX_DELAY : pdMS_TO_TICKS(wait)) != pdTRUE) {
            continue;
        }
        if (event.connected) {
            typing_keys(&typing, &event.keys, now_ms());
        } else {
            typing_release_all(&typing);
        }
    }
}

// Types "test" without a keyboard, to check the MIDI cable.
static void send_test(void)
{
    ESP_LOGI(TAG, "test message");
    for (const char *c = "test"; *c; c++) {
        send_key((key_cc_t) { CC_CHAR, (uint8_t)*c });
    }
}

static bool led_on(uint32_t ms)
{
    switch (hid_input_status()) {
    case HID_INPUT_CONNECTED: return true;
    case HID_INPUT_PAIRING: return ms / 125 % 2;       // fast
    default: return ms % 2000 < 100;                   // a short flash
    }
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    gpio_reset_pin(CONFIG_TH_LED_GPIO);
    gpio_set_direction(CONFIG_TH_LED_GPIO, GPIO_MODE_OUTPUT);
    gpio_reset_pin(CONFIG_TH_BUTTON_GPIO); // input with pull-up
    gpio_set_direction(CONFIG_TH_BUTTON_GPIO, GPIO_MODE_INPUT);

    midi_out_init();
    s_keys = xQueueCreate(16, sizeof(key_event_t));
    configASSERT(s_keys);
    configASSERT(xTaskCreate(typing_task, "typing", 4096, NULL, 5, NULL) == pdPASS);
    hid_input_start(on_keys);

    // The BOOT button: press = test message, hold = forget the keyboard.
    uint32_t held = 0;
    for (;;) {
        if (gpio_get_level(CONFIG_TH_BUTTON_GPIO) == 0) {
            held += POLL_MS;
            if (held >= FORGET_HOLD_MS) {
                hid_input_forget();
            }
        } else {
            if (held >= 2 * POLL_MS) {
                send_test();
            }
            held = 0;
        }
        gpio_set_level(CONFIG_TH_LED_GPIO, led_on(now_ms()));
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
    }
}
