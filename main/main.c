#include <stdbool.h>
#include <string.h>
#include <unistd.h>
#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "Telemeter";
static const uart_port_t radio = UART_NUM_2;

// Consume complete lines only. A truncated line must never count as +OK.
static bool probe(void)
{
    char line[160];
    size_t used = 0;
    bool overflow = false;
    ESP_ERROR_CHECK(uart_flush_input(radio));
    if (uart_write_bytes(radio, "AT\r\n", 4) != 4) {
        ESP_LOGE(TAG, "Fallo de escritura UART2");
        return false;
    }
    TickType_t start = xTaskGetTickCount();
    while (xTaskGetTickCount() - start < pdMS_TO_TICKS(1500)) {
        unsigned char c;
        if (uart_read_bytes(radio, &c, 1, pdMS_TO_TICKS(50)) != 1) {
            continue;
        }
        if (c == '\r' || c == '\n') {
            if (overflow) {
                ESP_LOGW(TAG, "Linea demasiado larga");
            } else if (used) {
                line[used] = 0;
                ESP_LOGI(TAG, "RX: %s", line);
                if (used == 3 && memcmp(line, "+OK", 3) == 0) {
                    return true;
                }
            }
            used = 0;
            overflow = false;
        } else if (used < sizeof(line) - 1) {
            line[used++] = c;
        } else {
            overflow = true;
        }
    }
    return false;
}

void app_main(void)
{
    const uart_config_t config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(radio, 2048, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(radio, &config));
    ESP_ERROR_CHECK(uart_set_pin(radio, 17, 16, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_LOGI(TAG, "UART2 115200 8N1 | TX GPIO17 | RX GPIO16");
    vTaskDelay(pdMS_TO_TICKS(1000));
    for (int attempt = 1; attempt <= 3; ++attempt) {
        ESP_LOGI(TAG, "AT (%d/3)", attempt);
        if (probe()) {
            ESP_LOGI(TAG, "UART OK");
            break;
        }
        ESP_LOGW(TAG, "Sin +OK. Revisa alimentacion, GND, TX/RX y velocidad");
    }
    ESP_LOGI(TAG, "Puente USB-UART2 activo. Pulsa EN para repetir la prueba");
    bool after_cr = false;
    while (true) {
        unsigned char buffer[128];
        int n = uart_read_bytes(radio, buffer, sizeof(buffer), pdMS_TO_TICKS(10));
        if (n > 0) {
            write(STDOUT_FILENO, buffer, n);
        }
        // The default ESP-IDF UART console uses nonblocking reads.
        ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
        for (ssize_t i = 0; i < count; ++i) {
            unsigned char c = buffer[i];
            if (c == '\r' || c == '\n') {
                if (!(after_cr && c == '\n')) {
                    uart_write_bytes(radio, "\r\n", 2);
                }
            } else {
                uart_write_bytes(radio, &c, 1);
            }
            after_cr = c == '\r';
        }
        vTaskDelay(1);
    }
}
