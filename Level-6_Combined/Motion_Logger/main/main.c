#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "driver/i2c_master.h"
#include "esp_sleep.h"
#include "esp_bit_defs.h"
#include "nvs_flash.h"
#include "nvs.h"

#define LED_PIN       GPIO_NUM_26
#define PIR_PIN       GPIO_NUM_33
#define SDA_PIN       21
#define SCL_PIN       22
#define SURE_MS       100
#define KAYIT_SAYISI  5

// Flash'ta saklanan tek bir ölçüm
typedef struct
{
    uint32_t no;
    float sicaklik;
    float basinc;
} kayit_t;

static kayit_t gecmis[KAYIT_SAYISI];
static nvs_handle_t depo;

static i2c_master_bus_handle_t hat;
static i2c_master_dev_handle_t sensor;

// BME280 fabrika kalibrasyon sayıları
static uint16_t T1, P1;
static int16_t T2, T3, P2, P3, P4, P5, P6, P7, P8, P9;


/* ---------------- Başlangıç ayarları ---------------- */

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


static void nvs_kur(void)
{
    esp_err_t sonuc = nvs_flash_init();

    if (sonuc == ESP_ERR_NVS_NO_FREE_PAGES || sonuc == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        sonuc = nvs_flash_init();
    }
    ESP_ERROR_CHECK(sonuc);

    ESP_ERROR_CHECK(nvs_open("kayit", NVS_READWRITE, &depo));
}


/* ---------------- BME280 ---------------- */

static void oku(uint8_t adres, uint8_t *veri, int boy)
{
    ESP_ERROR_CHECK(i2c_master_transmit_receive(sensor, &adres, 1, veri, boy, SURE_MS));
}


static void yaz(uint8_t adres, uint8_t deger)
{
    uint8_t paket[2] = {adres, deger};
    ESP_ERROR_CHECK(i2c_master_transmit(sensor, paket, 2, SURE_MS));
}


static uint16_t birlestir(const uint8_t *b)
{
    return (uint16_t)(b[0] | (b[1] << 8));
}


// I2C hattını kurar, sensörü bulur ve kalibrasyon sayılarını okur
static bool sensor_kur(void)
{
    i2c_master_bus_config_t hat_ayar =
    {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = SDA_PIN,
        .scl_io_num = SCL_PIN,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&hat_ayar, &hat));

    uint8_t adres = 0x76;

    if (i2c_master_probe(hat, adres, SURE_MS) != ESP_OK)
    {
        adres = 0x77;

        if (i2c_master_probe(hat, adres, SURE_MS) != ESP_OK)
        {
            return false;
        }
    }

    i2c_device_config_t cihaz_ayar =
    {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = adres,
        .scl_speed_hz = 100000,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(hat, &cihaz_ayar, &sensor));

    uint8_t k[24];
    oku(0x88, k, 24);

    T1 = birlestir(&k[0]);
    T2 = (int16_t)birlestir(&k[2]);
    T3 = (int16_t)birlestir(&k[4]);
    P1 = birlestir(&k[6]);
    P2 = (int16_t)birlestir(&k[8]);
    P3 = (int16_t)birlestir(&k[10]);
    P4 = (int16_t)birlestir(&k[12]);
    P5 = (int16_t)birlestir(&k[14]);
    P6 = (int16_t)birlestir(&k[16]);
    P7 = (int16_t)birlestir(&k[18]);
    P8 = (int16_t)birlestir(&k[20]);
    P9 = (int16_t)birlestir(&k[22]);

    return true;
}


// Tek seferlik ölçüm yapar (forced mode), ardından sensör kendi uykuya geçer
static void olc(float *sicaklik, float *basinc_hpa)
{
    yaz(0xF4, 0x25);
    vTaskDelay(pdMS_TO_TICKS(30));

    uint8_t d[6];
    oku(0xF7, d, 6);

    int32_t ham_p = (d[0] << 12) | (d[1] << 4) | (d[2] >> 4);
    int32_t ham_t = (d[3] << 12) | (d[4] << 4) | (d[5] >> 4);

    // Sıcaklık
    double v1 = (ham_t / 16384.0 - T1 / 1024.0) * T2;
    double fark = ham_t / 131072.0 - T1 / 8192.0;
    double t_ince = v1 + fark * fark * T3;
    *sicaklik = (float)(t_ince / 5120.0);

    // Basınç
    v1 = t_ince / 2.0 - 64000.0;
    double v2 = v1 * v1 * P6 / 32768.0;
    v2 = v2 + v1 * P5 * 2.0;
    v2 = v2 / 4.0 + P4 * 65536.0;
    v1 = (P3 * v1 * v1 / 524288.0 + P2 * v1) / 524288.0;
    v1 = (1.0 + v1 / 32768.0) * P1;

    double p = 1048576.0 - ham_p;
    p = (p - v2 / 4096.0) * 6250.0 / v1;
    v1 = P9 * p * p / 2147483648.0;
    v2 = p * P8 / 32768.0;
    p = p + (v1 + v2 + P7) / 16.0;

    *basinc_hpa = (float)(p / 100.0);
}


/* ---------------- Kayıt (NVS) ---------------- */

static int32_t toplam_oku(void)
{
    int32_t toplam = 0;
    esp_err_t sonuc = nvs_get_i32(depo, "toplam", &toplam);

    if (sonuc != ESP_ERR_NVS_NOT_FOUND)
    {
        ESP_ERROR_CHECK(sonuc);
    }

    return toplam;
}


// Flash'tan son 5 kaydı okur, hiç kayıt yoksa sıfırlar
static void gecmis_oku(void)
{
    size_t boy = sizeof(gecmis);
    esp_err_t sonuc = nvs_get_blob(depo, "gecmis", gecmis, &boy);

    if (sonuc == ESP_ERR_NVS_NOT_FOUND)
    {
        memset(gecmis, 0, sizeof(gecmis));
    }
    else
    {
        ESP_ERROR_CHECK(sonuc);
    }
}


// Yeni ölçümü halkanın sıradaki yerine yazar, en eski kayıt silinir
static void kayit_ekle(float sicaklik, float basinc)
{
    int32_t toplam = toplam_oku() + 1;

    kayit_t yeni =
    {
        .no = (uint32_t)toplam,
        .sicaklik = sicaklik,
        .basinc = basinc,
    };
    gecmis[(toplam - 1) % KAYIT_SAYISI] = yeni;

    ESP_ERROR_CHECK(nvs_set_blob(depo, "gecmis", gecmis, sizeof(gecmis)));
    ESP_ERROR_CHECK(nvs_set_i32(depo, "toplam", toplam));
    ESP_ERROR_CHECK(nvs_commit(depo));
}


// En yeniden eskiye doğru yazdırır
static void gecmis_yaz(void)
{
    int32_t toplam = toplam_oku();
    int32_t adet = toplam < KAYIT_SAYISI ? toplam : KAYIT_SAYISI;

    printf("\n--- Kayit gecmisi (toplam %ld hareket) ---\n", (long)toplam);

    if (adet == 0)
    {
        printf("Henuz kayit yok.\n");
    }

    for (int32_t i = 0; i < adet; i++)
    {
        const kayit_t *k = &gecmis[(toplam - 1 - i) % KAYIT_SAYISI];
        printf("#%lu  Sicaklik: %.2f C   Basinc: %.2f hPa\n",
               (unsigned long)k->no, k->sicaklik, k->basinc);
    }

    printf("------------------------------------------\n");
}


/* ---------------- Ana akış ---------------- */

void app_main(void)
{
    gpio_kur();
    nvs_kur();
    gecmis_oku();

    uint32_t nedenler = esp_sleep_get_wakeup_causes();
    bool hareket = (nedenler & BIT(ESP_SLEEP_WAKEUP_EXT0)) != 0;

    if (hareket)
    {
        printf("\nUyanma nedeni: HAREKET\n");

        gpio_set_level(LED_PIN, 1);

        if (sensor_kur())
        {
            float sicaklik = 0;
            float basinc = 0;

            olc(&sicaklik, &basinc);
            printf("Olcum: %.2f C   %.2f hPa\n", sicaklik, basinc);
            kayit_ekle(sicaklik, basinc);
        }
        else
        {
            printf("Sensor bulunamadi. Kablolari kontrol et.\n");
        }

        vTaskDelay(pdMS_TO_TICKS(1000));
        gpio_set_level(LED_PIN, 0);
    }
    else
    {
        printf("\nNormal acilis (guc ya da reset). Hareket bekleniyor.\n");
    }

    gecmis_yaz();

    // PIR hala HIGH ise uyur uyumaz uyanmamak icin bekle
    while (gpio_get_level(PIR_PIN) == 1)
    {
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    ESP_ERROR_CHECK(rtc_gpio_pullup_dis(PIR_PIN));
    ESP_ERROR_CHECK(rtc_gpio_pulldown_en(PIR_PIN));
    ESP_ERROR_CHECK(esp_sleep_enable_ext0_wakeup(PIR_PIN, 1));

    printf("Uyuyorum...\n");
    esp_deep_sleep_start();
}