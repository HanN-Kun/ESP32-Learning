#include <stdio.h>
#include <stdbool.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/touch_sens.h"

#define LED_PIN         GPIO_NUM_26
#define TOUCH_KANAL     0           // T0 = GPIO4

static touch_sensor_handle_t sensor;
static touch_channel_handle_t kanal;


static void led_kur(void)
{
    gpio_config_t led_ayar =
    {
        .pin_bit_mask = 1ULL << LED_PIN,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&led_ayar));
}


static void touch_kur(void)
{
    // Ölçüm ayarı
    touch_sensor_sample_config_t ornek_ayar[] =
    {
        TOUCH_SENSOR_V1_DEFAULT_SAMPLE_CONFIG(5.0, TOUCH_VOLT_LIM_L_0V5, TOUCH_VOLT_LIM_H_1V7),
    };
    touch_sensor_config_t sensor_ayar = TOUCH_SENSOR_DEFAULT_BASIC_CONFIG(1, ornek_ayar);
    ESP_ERROR_CHECK(touch_sensor_new_controller(&sensor_ayar, &sensor));

    // Kanal
    touch_channel_config_t kanal_ayar =
    {
        .abs_active_thresh = {1000},
        .charge_speed = TOUCH_CHARGE_SPEED_7,
        .init_charge_volt = TOUCH_INIT_CHARGE_VOLT_DEFAULT,
        .group = TOUCH_CHAN_TRIG_GROUP_BOTH,
    };
    ESP_ERROR_CHECK(touch_sensor_new_channel(sensor, TOUCH_KANAL, &kanal_ayar, &kanal));

    // Gürültü filtresi
    touch_sensor_filter_config_t filtre_ayar = TOUCH_SENSOR_DEFAULT_FILTER_CONFIG();
    ESP_ERROR_CHECK(touch_sensor_config_filter(sensor, &filtre_ayar));

    ESP_ERROR_CHECK(touch_sensor_enable(sensor));

    // İlk okumalar otursun
    for (int i = 0; i < 3; i++)
    {
        ESP_ERROR_CHECK(touch_sensor_trigger_oneshot_scanning(sensor, 2000));
    }
}


static uint32_t touch_oku(void)
{
    uint32_t deger[1] = {0};
    ESP_ERROR_CHECK(touch_channel_read_data(kanal, TOUCH_CHAN_DATA_TYPE_SMOOTH, deger));

    return deger[0];
}


void app_main(void)
{
    led_kur();
    touch_kur();

    // Açılışta jumper'a dokunma
    uint32_t referans = touch_oku();
    uint32_t esik = referans * 80 / 100;

    ESP_ERROR_CHECK(touch_sensor_start_continuous_scanning(sensor));

    bool led_durumu = false;
    bool onceki_dokunma = false;
    int sayac = 0;

    while (1)
    {
        uint32_t deger = touch_oku();
        bool dokunma = deger < esik;

        // Yalnızca dokunmanın başladığı anda LED'i değiştir
        if (dokunma && !onceki_dokunma)
        {
            led_durumu = !led_durumu;
            gpio_set_level(LED_PIN, led_durumu);
        }
        onceki_dokunma = dokunma;

        // Her 500 ms'de bir değerleri yazdır
        if (++sayac >= 10)
        {
            sayac = 0;
            printf("Deger: %" PRIu32 "   Esik: %" PRIu32 "\n", deger, esik);
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }
}