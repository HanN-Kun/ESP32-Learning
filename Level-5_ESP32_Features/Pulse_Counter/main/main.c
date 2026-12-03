#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/pulse_cnt.h"
#include "driver/ledc.h"

#define SINYAL_PIN    25
#define SAYAC_PIN     18
#define FREKANS_HZ    1000

static pcnt_unit_handle_t sayac;


// Test sinyali: %50 doluluklu kare dalga
static void sinyal_kur(void)
{
    ledc_timer_config_t timer_ayar =
    {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .freq_hz = FREKANS_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_ayar));

    ledc_channel_config_t kanal_ayar =
    {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .gpio_num = SINYAL_PIN,
        .duty = 512,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&kanal_ayar));
}


static void sayac_kur(void)
{
    pcnt_unit_config_t birim_ayar =
    {
        .low_limit = -1,
        .high_limit = 32000,
    };
    ESP_ERROR_CHECK(pcnt_new_unit(&birim_ayar, &sayac));

    // 1 us'den kısa parazitleri yok say
    pcnt_glitch_filter_config_t filtre =
    {
        .max_glitch_ns = 1000,
    };
    ESP_ERROR_CHECK(pcnt_unit_set_glitch_filter(sayac, &filtre));

    pcnt_chan_config_t kanal_ayar =
    {
        .edge_gpio_num = SAYAC_PIN,
        .level_gpio_num = -1,       // yön pini yok
    };
    pcnt_channel_handle_t kanal;
    ESP_ERROR_CHECK(pcnt_new_channel(sayac, &kanal_ayar, &kanal));

    // Yükselen kenarda artır, düşen kenarda bir şey yapma
    ESP_ERROR_CHECK(pcnt_channel_set_edge_action(kanal,
                    PCNT_CHANNEL_EDGE_ACTION_INCREASE,
                    PCNT_CHANNEL_EDGE_ACTION_HOLD));

    ESP_ERROR_CHECK(pcnt_unit_enable(sayac));
    ESP_ERROR_CHECK(pcnt_unit_clear_count(sayac));
    ESP_ERROR_CHECK(pcnt_unit_start(sayac));
}


void app_main(void)
{
    sinyal_kur();
    sayac_kur();

    while (1)
    {
        ESP_ERROR_CHECK(pcnt_unit_clear_count(sayac));
        vTaskDelay(pdMS_TO_TICKS(1000));

        int adet = 0;
        ESP_ERROR_CHECK(pcnt_unit_get_count(sayac, &adet));

        printf("1 saniyede sayilan darbe: %d\n", adet);
    }
}