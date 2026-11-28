#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

#define POT_KANAL    ADC_CHANNEL_6      // GPIO34

static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t kalibrasyon;


// ADC birimini, kanalı ve kalibrasyonu kurar
static void adc_kur(void)
{
    adc_oneshot_unit_init_cfg_t birim_ayar =
    {
        .unit_id = ADC_UNIT_1,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&birim_ayar, &adc));

    // 12 dB zayıflatma: yaklaşık 3 V'a kadar ölçüm
    adc_oneshot_chan_cfg_t kanal_ayar =
    {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc, POT_KANAL, &kanal_ayar));

    adc_cali_line_fitting_config_t kali_ayar =
    {
        .unit_id = ADC_UNIT_1,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    ESP_ERROR_CHECK(adc_cali_create_scheme_line_fitting(&kali_ayar, &kalibrasyon));
}


void app_main(void)
{
    adc_kur();

    while (1)
    {
        int ham = 0;
        int mv = 0;

        ESP_ERROR_CHECK(adc_oneshot_read(adc, POT_KANAL, &ham));
        ESP_ERROR_CHECK(adc_cali_raw_to_voltage(kalibrasyon, ham, &mv));

        printf("Ham: %4d   Gerilim: %4d mV\n", ham, mv);

        vTaskDelay(pdMS_TO_TICKS(500));
    }
}