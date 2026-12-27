#include "midi_out.h"

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#define MIDI_UART UART_NUM_2
#define QUEUE_LENGTH 64

typedef struct {
    uint8_t bytes[3];
} midi_msg_t;

static const char *TAG = "midi_out";
static QueueHandle_t s_queue;

static void midi_task(void *arg)
{
    midi_msg_t msg;
    for (;;) {
        xQueueReceive(s_queue, &msg, portMAX_DELAY);
        // Always the full 3 bytes: no running status.
        uart_write_bytes(MIDI_UART, msg.bytes, sizeof(msg.bytes));
    }
}

void midi_out_init(void)
{
    const uart_config_t config = {
        .baud_rate = 31250,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(MIDI_UART, 256, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(MIDI_UART, &config));
    ESP_ERROR_CHECK(uart_set_pin(MIDI_UART, CONFIG_TH_MIDI_TX_GPIO, UART_PIN_NO_CHANGE,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    s_queue = xQueueCreate(QUEUE_LENGTH, sizeof(midi_msg_t));
    configASSERT(s_queue);
    configASSERT(xTaskCreate(midi_task, "midi_out", 3072, NULL, 10, NULL) == pdPASS);
}

void midi_out_cc(uint8_t channel, uint8_t cc, uint8_t value)
{
    const midi_msg_t msg = { { (uint8_t)(0xB0 | ((channel - 1) & 0x0F)), cc & 0x7F, value & 0x7F } };
    if (xQueueSend(s_queue, &msg, 0) != pdTRUE) {
        ESP_LOGW(TAG, "queue full, message dropped");
    }
}
