#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_sleep.h"
#include "esp_attr.h"
#include "esp_bit_defs.h"

#define LED_PIN        GPIO_NUM_26
#define PIR_PIN        GPIO_NUM_33
#define UYKU_SN        30

// Deep sleep boyunca korunur
static RTC_DATA_ATTR int uyanma_sayisi = 0;


static void gpio_kur(void)
{
    gpio_config_t led_ayar =
    {
        .pin_bit_mask = 1ULL << LED_PIN,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&led_ayar));

    // Uykudan kalan RTC ayarını bırak, normal giriş yap
    rtc_gpio_deinit(PIR_PIN);

    gpio_config_t pir_ayar =
    {
        .pin_bit_mask = 1ULL << PIR_PIN,
        .mode = GPIO_MODE_INPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&pir_ayar));
}


static void nedeni_yaz(void)
{
    uint32_t nedenler = esp_sleep_get_wakeup_causes();

    if (nedenler & BIT(ESP_SLEEP_WAKEUP_EXT0))
    {
        printf("Uyanma nedeni: HAREKET\n");
    }
    else if (nedenler & BIT(ESP_SLEEP_WAKEUP_TIMER))
    {
        printf("Uyanma nedeni: TIMER\n");
    }
    else
    {
        printf("Normal acilis (guc ya da reset)\n");
    }
}


void app_main(void)
{
    gpio_kur();

    uyanma_sayisi++;
    printf("\nCalisma sayisi: %d\n", uyanma_sayisi);
    nedeni_yaz();

    gpio_set_level(LED_PIN, 1);
    vTaskDelay(pdMS_TO_TICKS(3000));
    gpio_set_level(LED_PIN, 0);

    // PIR hala HIGH ise uyur uyumaz uyanmamak icin bekle
    while (gpio_get_level(PIR_PIN) == 1)
    {
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    // Uyandirma kaynaklari
    ESP_ERROR_CHECK(rtc_gpio_pullup_dis(PIR_PIN));
    ESP_ERROR_CHECK(rtc_gpio_pulldown_en(PIR_PIN));
    ESP_ERROR_CHECK(esp_sleep_enable_ext0_wakeup(PIR_PIN, 1));
    ESP_ERROR_CHECK(esp_sleep_enable_timer_wakeup(UYKU_SN * 1000000ULL));

    printf("Uyuyorum...\n");
    esp_deep_sleep_start();
}