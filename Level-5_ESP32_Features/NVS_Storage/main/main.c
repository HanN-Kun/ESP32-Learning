#include <stdio.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "nvs_flash.h"
#include "nvs.h"

#define LED_PIN      GPIO_NUM_26
#define BUTON_PIN    GPIO_NUM_0

static nvs_handle_t depo;


static void gpio_kur(void)
{
    gpio_config_t led_ayar =
    {
        .pin_bit_mask = 1ULL << LED_PIN,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&led_ayar));

    gpio_config_t buton_ayar =
    {
        .pin_bit_mask = 1ULL << BUTON_PIN,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&buton_ayar));
}


static void nvs_kur(void)
{
    esp_err_t sonuc = nvs_flash_init();

    // Bölüm dolu ya da eski sürümse silip yeniden kur
    if (sonuc == ESP_ERR_NVS_NO_FREE_PAGES || sonuc == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        sonuc = nvs_flash_init();
    }
    ESP_ERROR_CHECK(sonuc);

    ESP_ERROR_CHECK(nvs_open("ayarlar", NVS_READWRITE, &depo));
}


// Kayıt yoksa varsayılan değeri döndürür
static int32_t deger_oku(const char *anahtar, int32_t varsayilan)
{
    int32_t deger = varsayilan;
    esp_err_t sonuc = nvs_get_i32(depo, anahtar, &deger);

    if (sonuc != ESP_ERR_NVS_NOT_FOUND)
    {
        ESP_ERROR_CHECK(sonuc);
    }

    return deger;
}


static void deger_yaz(const char *anahtar, int32_t deger)
{
    ESP_ERROR_CHECK(nvs_set_i32(depo, anahtar, deger));
    ESP_ERROR_CHECK(nvs_commit(depo));     // flash'a kalıcı yazar
}


void app_main(void)
{
    gpio_kur();
    nvs_kur();

    int32_t acilis = deger_oku("acilis", 0) + 1;
    deger_yaz("acilis", acilis);

    int32_t led = deger_oku("led", 0);
    gpio_set_level(LED_PIN, led);

    printf("Kart %ld. kez acildi. LED: %s\n", (long)acilis, led ? "ACIK" : "KAPALI");

    int onceki = 1;

    while (1)
    {
        int simdi = gpio_get_level(BUTON_PIN);

        // Sadece basılma anını yakala
        if (onceki == 1 && simdi == 0)
        {
            led = !led;
            gpio_set_level(LED_PIN, led);
            deger_yaz("led", led);
            printf("LED kaydedildi: %s\n", led ? "ACIK" : "KAPALI");
        }

        onceki = simdi;
        vTaskDelay(pdMS_TO_TICKS(50));     // debounce
    }
}