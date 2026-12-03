#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"

#define LED_PIN       GPIO_NUM_26
#define POT_KANAL     ADC_CHANNEL_6     // GPIO34
#define ESIK          2048
#define KUYRUK_BOYU   5

// Kuyrukta taşınan paket
typedef struct
{
    int sira;
    int deger;
    int cekirdek;
} olcum_t;

static QueueHandle_t kuyruk;
static adc_oneshot_unit_handle_t adc;


static void donanim_kur(void)
{
    gpio_config_t led_ayar =
    {
        .pin_bit_mask = 1ULL << LED_PIN,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&led_ayar));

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
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc, POT_KANAL, &kanal_ayar));
}


// Üretici: ölçer ve kuyruğa koyar
static void okuma_gorevi(void *arg)
{
    olcum_t olcum = {0};

    while (1)
    {
        ESP_ERROR_CHECK(adc_oneshot_read(adc, POT_KANAL, &olcum.deger));
        olcum.sira++;
        olcum.cekirdek = xPortGetCoreID();

        if (xQueueSend(kuyruk, &olcum, 0) != pdTRUE)
        {
            printf("Kuyruk dolu, %d numarali olcum atildi\n", olcum.sira);
        }

        vTaskDelay(pdMS_TO_TICKS(200));
    }
}


// Tüketici: kuyruktan alır ve işler
static void isleme_gorevi(void *arg)
{
    olcum_t gelen;

    while (1)
    {
        // Veri gelene kadar uyur
        if (xQueueReceive(kuyruk, &gelen, portMAX_DELAY) == pdTRUE)
        {
            gpio_set_level(LED_PIN, gelen.deger > ESIK);

            printf("No: %d  Deger: %4d  Okuyan cekirdek: %d  Isleyen cekirdek: %d\n",
                   gelen.sira, gelen.deger, gelen.cekirdek, (int)xPortGetCoreID());
        }
    }
}


void app_main(void)
{
    donanim_kur();

    kuyruk = xQueueCreate(KUYRUK_BOYU, sizeof(olcum_t));

    if (kuyruk == NULL)
    {
        printf("Kuyruk olusturulamadi\n");
        return;
    }

    // Son parametre görevin çalışacağı çekirdek
    xTaskCreatePinnedToCore(okuma_gorevi, "okuma", 4096, NULL, 5, NULL, 0);
    xTaskCreatePinnedToCore(isleme_gorevi, "isleme", 4096, NULL, 5, NULL, 1);
}