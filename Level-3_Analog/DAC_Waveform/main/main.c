#include <stdio.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/dac_oneshot.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

#define ADC_KANAL       ADC_CHANNEL_6      // GPIO34
#define ORNEK_SAYISI    64                 // bir periyottaki örnek sayısı
#define DEGER_MIN       30
#define DEGER_MAX       220
#define PI_SAYISI       3.14159265f

static dac_oneshot_handle_t dac;
static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t kalibrasyon;


// DAC kanal 0 = GPIO25
static void dac_kur(void)
{
    dac_oneshot_config_t dac_ayar =
    {
        .chan_id = DAC_CHAN_0,
    };
    ESP_ERROR_CHECK(dac_oneshot_new_channel(&dac_ayar, &dac));
}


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
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc, ADC_KANAL, &kanal_ayar));

    adc_cali_line_fitting_config_t kali_ayar =
    {
        .unit_id = ADC_UNIT_1,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    ESP_ERROR_CHECK(adc_cali_create_scheme_line_fitting(&kali_ayar, &kalibrasyon));
}


// Üçgen dalga: yarıya kadar çıkar, sonra iner
static int ucgen_degeri(int i)
{
    int yarim = ORNEK_SAYISI / 2;
    int adim = (i < yarim) ? i : (ORNEK_SAYISI - i);

    return DEGER_MIN + (DEGER_MAX - DEGER_MIN) * adim / yarim;
}


// Sinüs dalga
static int sinus_degeri(int i)
{
    float orta = (DEGER_MAX + DEGER_MIN) / 2.0f;
    float genlik = (DEGER_MAX - DEGER_MIN) / 2.0f;
    float aci = 2.0f * PI_SAYISI * i / ORNEK_SAYISI;

    return (int)(orta + genlik * sinf(aci));
}


// Bir örneği üretir, geri okur ve yazdırır
static void ornek_isle(int deger)
{
    ESP_ERROR_CHECK(dac_oneshot_output_voltage(dac, deger));
    vTaskDelay(pdMS_TO_TICKS(20));

    int ham = 0;
    int okunan_mv = 0;
    ESP_ERROR_CHECK(adc_oneshot_read(adc, ADC_KANAL, &ham));
    ESP_ERROR_CHECK(adc_cali_raw_to_voltage(kalibrasyon, ham, &okunan_mv));

    int beklenen_mv = deger * 3300 / 255;

    printf("%d,%d\n", beklenen_mv, okunan_mv);
}


void app_main(void)
{
    dac_kur();
    adc_kur();

    while (1)
    {
        printf("--- UCGEN (beklenen,okunan) ---\n");
        for (int i = 0; i < ORNEK_SAYISI; i++)
        {
            ornek_isle(ucgen_degeri(i));
        }

        printf("--- SINUS (beklenen,okunan) ---\n");
        for (int i = 0; i < ORNEK_SAYISI; i++)
        {
            ornek_isle(sinus_degeri(i));
        }
    }
}