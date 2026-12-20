#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/rmt_tx.h"
#include "driver/rmt_encoder.h"

static const char *TAG = "ws2812";

#define WS_GPIO 10          /* LED_WS2812 net -> U6 pad16 = IO10 */
#define RMT_RES_HZ 10000000 /* 0.1 us per tick */

typedef struct
{
    rmt_encoder_t base;
    rmt_encoder_t *bytes_encoder;
    rmt_encoder_t *copy_encoder;
    int state;
    rmt_symbol_word_t reset_code;
} ws_encoder_t;

static size_t ws_encode(rmt_encoder_t *encoder, rmt_channel_handle_t channel, const void *data,
                        size_t size, rmt_encode_state_t *ret_state)
{
    ws_encoder_t *e = __containerof(encoder, ws_encoder_t, base);
    rmt_encode_state_t session = RMT_ENCODING_RESET;
    rmt_encode_state_t state = RMT_ENCODING_RESET;
    size_t encoded = 0;
    switch (e->state)
    {
    case 0:
        encoded += e->bytes_encoder->encode(e->bytes_encoder, channel, data, size, &session);
        if (session & RMT_ENCODING_COMPLETE)
            e->state = 1;
        if (session & RMT_ENCODING_MEM_FULL)
        {
            state |= RMT_ENCODING_MEM_FULL;
            goto out;
        }
        /* fall through */
    case 1:
        encoded += e->copy_encoder->encode(e->copy_encoder, channel, &e->reset_code,
                                           sizeof(e->reset_code), &session);
        if (session & RMT_ENCODING_COMPLETE)
        {
            e->state = 0;
            state |= RMT_ENCODING_COMPLETE;
        }
        if (session & RMT_ENCODING_MEM_FULL)
        {
            state |= RMT_ENCODING_MEM_FULL;
            goto out;
        }
    }
out:
    *ret_state = state;
    return encoded;
}

static esp_err_t ws_del(rmt_encoder_t *encoder)
{
    ws_encoder_t *e = __containerof(encoder, ws_encoder_t, base);
    rmt_del_encoder(e->bytes_encoder);
    rmt_del_encoder(e->copy_encoder);
    free(e);
    return ESP_OK;
}

static esp_err_t ws_reset(rmt_encoder_t *encoder)
{
    ws_encoder_t *e = __containerof(encoder, ws_encoder_t, base);
    rmt_encoder_reset(e->bytes_encoder);
    rmt_encoder_reset(e->copy_encoder);
    e->state = 0;
    return ESP_OK;
}

static rmt_encoder_handle_t ws_encoder_new(void)
{
    ws_encoder_t *e = calloc(1, sizeof(ws_encoder_t));
    e->base.encode = ws_encode;
    e->base.del = ws_del;
    e->base.reset = ws_reset;
    rmt_bytes_encoder_config_t bcfg = {
        .bit0 = {.level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9}, /* 0.3us / 0.9us */
        .bit1 = {.level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3}, /* 0.9us / 0.3us */
        .flags.msb_first = 1,
    };
    rmt_new_bytes_encoder(&bcfg, &e->bytes_encoder);
    rmt_copy_encoder_config_t ccfg = {};
    rmt_new_copy_encoder(&ccfg, &e->copy_encoder);
    e->reset_code = (rmt_symbol_word_t){
        .level0 = 0, .duration0 = 300, .level1 = 0, .duration1 = 300}; /* 60us low */
    return &e->base;
}

void app_main(void)
{
    rmt_channel_handle_t ch = NULL;
    rmt_tx_channel_config_t tx_cfg = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .gpio_num = WS_GPIO,
        .mem_block_symbols = 48,
        .resolution_hz = RMT_RES_HZ,
        .trans_queue_depth = 4,
    };
    ESP_ERROR_CHECK(rmt_new_tx_channel(&tx_cfg, &ch));
    rmt_encoder_handle_t enc = ws_encoder_new();
    ESP_ERROR_CHECK(rmt_enable(ch));
    rmt_transmit_config_t tx = {.loop_count = 0};

    /* WS2812 byte order is G, R, B. Low brightness (0x20) to avoid glare. */
    const uint8_t colors[][3] = {
        {0x00, 0x20, 0x00}, /* red   */
        {0x20, 0x00, 0x00}, /* green */
        {0x00, 0x00, 0x20}, /* blue  */
        {0x20, 0x20, 0x20}, /* white */
    };
    const char *names[] = {"RED", "GREEN", "BLUE", "WHITE"};
    int i = 0;
    while (1)
    {
        ESP_ERROR_CHECK(rmt_transmit(ch, enc, colors[i], 3, &tx));
        ESP_ERROR_CHECK(rmt_tx_wait_all_done(ch, 1000));
        ESP_LOGI(TAG, "GPIO%d -> %s", WS_GPIO, names[i]);
        i = (i + 1) % 4;
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
