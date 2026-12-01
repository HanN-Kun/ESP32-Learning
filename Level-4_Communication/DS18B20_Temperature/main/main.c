#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"

#define VERI_PIN    GPIO_NUM_4

static portMUX_TYPE kilit = portMUX_INITIALIZER_UNLOCKED;


// Pin açık drenaj: 0 yazınca hattı çeker, 1 yazınca bırakır
static void hat_kur(void)
{
    gpio_config_t ayar =
    {
        .pin_bit_mask = 1ULL << VERI_PIN,
        .mode = GPIO_MODE_INPUT_OUTPUT_OD,
    };
    ESP_ERROR_CHECK(gpio_config(&ayar));
    gpio_set_level(VERI_PIN, 1);
}


// Hattı sıfırlar; sensör cevap verirse true döner
static bool hat_sifirla(void)
{
    gpio_set_level(VERI_PIN, 0);
    esp_rom_delay_us(480);

    portENTER_CRITICAL(&kilit);
    gpio_set_level(VERI_PIN, 1);
    esp_rom_delay_us(70);
    bool var = (gpio_get_level(VERI_PIN) == 0);
    portEXIT_CRITICAL(&kilit);

    esp_rom_delay_us(410);

    return var;
}


static void bit_yaz(int bit)
{
    portENTER_CRITICAL(&kilit);
    gpio_set_level(VERI_PIN, 0);
    esp_rom_delay_us(bit ? 6 : 60);
    gpio_set_level(VERI_PIN, 1);
    esp_rom_delay_us(bit ? 64 : 10);
    portEXIT_CRITICAL(&kilit);
}


static int bit_oku(void)
{
    portENTER_CRITICAL(&kilit);
    gpio_set_level(VERI_PIN, 0);
    esp_rom_delay_us(3);
    gpio_set_level(VERI_PIN, 1);
    esp_rom_delay_us(9);
    int bit = gpio_get_level(VERI_PIN);
    portEXIT_CRITICAL(&kilit);

    esp_rom_delay_us(55);

    return bit;
}


// Baytlar en düşük bitten başlayarak gönderilir
static void bayt_yaz(uint8_t bayt)
{
    for (int i = 0; i < 8; i++)
    {
        bit_yaz((bayt >> i) & 1);
    }
}


static uint8_t bayt_oku(void)
{
    uint8_t bayt = 0;

    for (int i = 0; i < 8; i++)
    {
        bayt |= bit_oku() << i;
    }

    return bayt;
}


// Verinin bozulup bozulmadığını kontrol eder
static uint8_t crc8(const uint8_t *veri, int boy)
{
    uint8_t crc = 0;

    for (int i = 0; i < boy; i++)
    {
        uint8_t bayt = veri[i];

        for (int j = 0; j < 8; j++)
        {
            uint8_t karisim = (crc ^ bayt) & 1;
            crc >>= 1;

            if (karisim)
            {
                crc ^= 0x8C;
            }

            bayt >>= 1;
        }
    }

    return crc;
}


static bool sicaklik_oku(float *sicaklik)
{
    if (!hat_sifirla())
    {
        return false;
    }

    bayt_yaz(0xCC);                     // hatta tek sensör var
    bayt_yaz(0x44);                     // ölçümü başlat
    vTaskDelay(pdMS_TO_TICKS(800));     // ölçüm süresi

    if (!hat_sifirla())
    {
        return false;
    }

    bayt_yaz(0xCC);
    bayt_yaz(0xBE);                     // sonucu oku

    uint8_t veri[9];

    for (int i = 0; i < 9; i++)
    {
        veri[i] = bayt_oku();
    }

    if (crc8(veri, 8) != veri[8])
    {
        return false;
    }

    int16_t ham = (int16_t)((veri[1] << 8) | veri[0]);
    *sicaklik = ham / 16.0f;

    return true;
}


void app_main(void)
{
    hat_kur();

    while (1)
    {
        float sicaklik = 0;

        if (sicaklik_oku(&sicaklik))
        {
            printf("Sicaklik: %.2f C\n", sicaklik);
        }
        else
        {
            printf("Sensor okunamadi. Kablolari ve 4.7k direnci kontrol et.\n");
        }

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}