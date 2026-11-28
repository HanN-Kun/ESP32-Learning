#include <stdio.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

#define LDR_KANAL       ADC_CHANNEL_6      // GPIO34
#define LED_PIN         GPIO_NUM_26

#define KARANLIK_MV     1000    // bunun altında LED yanar
#define AYDINLIK_MV     1400    // bunun üstünde LED söner

static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t kalibrasyon;


// LED pinini çıkış yapar
static void led_kur(void)
{
    gpio_config_t led_ayar =
    {
        .pin_bit_mask = 1ULL << LED_PIN,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&led_ayar));
}


// ADC ve kalibrasyonu kurar
static void adc_kur(void)
{
    adc_oneshot_unit_init_cfg_t birim_ayar =
    {
        .unit_id = ADC_UNIT_1,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&birim_ayar, &adc));

    adc_oneshot_chan_cfg_t kanal_ayar =
    {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc, LDR_KANAL, &kanal_ayar));

    adc_cali_line_fitting_config_t kali_ayar =
    {
        .unit_id = ADC_UNIT_1,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    ESP_ERROR_CHECK(adc_cali_create_scheme_line_fitting(&kali_ayar, &kalibrasyon));
}


// 16 okumanın ortalamasını mV olarak döndürür
static int isik_oku_mv(void)
{
    int toplam = 0;

    for (int i = 0; i < 16; i++)
    {
        int ham = 0;
        ESP_ERROR_CHECK(adc_oneshot_read(adc, LDR_KANAL, &ham));
        toplam += ham;
    }

    int mv = 0;
    ESP_ERROR_CHECK(adc_cali_raw_to_voltage(kalibrasyon, toplam / 16, &mv));

    return mv;
}


void app_main(void)
{
    led_kur();
    adc_kur();

    bool led_yaniyor = false;

    while (1)
    {
        int mv = isik_oku_mv();

        if (mv < KARANLIK_MV)
        {
            led_yaniyor = true;
        }
        else if (mv > AYDINLIK_MV)
        {
            led_yaniyor = false;
        }

        gpio_set_level(LED_PIN, led_yaniyor);
        printf("LDR: %4d mV   LED: %s\n", mv, led_yaniyor ? "ACIK" : "KAPALI");

        vTaskDelay(pdMS_TO_TICKS(500));
    }
}