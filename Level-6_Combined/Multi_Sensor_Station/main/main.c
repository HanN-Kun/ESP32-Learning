#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_rom_sys.h"

#define SDA_PIN        21
#define SCL_PIN        22
#define DS_PIN         GPIO_NUM_4
#define MPU_ADRES      0x68
#define SURE_MS        100
#define RAPOR_MS       2000
#define KUYRUK_BOYU    10

// Paketi kimin gönderdiğini belirtir
typedef enum
{
    KAYNAK_BME,
    KAYNAK_MPU,
    KAYNAK_DS,
    KAYNAK_SAYISI
} kaynak_t;

// Kuyrukta taşınan paket
typedef struct
{
    kaynak_t kaynak;
    bool gecerli;       // false ise ölçüm başarısız
    float d[2];         // BME: sıcaklık, basınç | MPU: roll, pitch | DS: sıcaklık
} paket_t;

static QueueHandle_t kuyruk;

static i2c_master_bus_handle_t hat;
static i2c_master_dev_handle_t bme;
static i2c_master_dev_handle_t mpu;

static portMUX_TYPE kilit = portMUX_INITIALIZER_UNLOCKED;

// BME280 kalibrasyon sayıları
static uint16_t T1, P1;
static int16_t T2, T3, P2, P3, P4, P5, P6, P7, P8, P9;


/* ---------------- I2C ortak işlevler ---------------- */

static esp_err_t i2c_oku(i2c_master_dev_handle_t cihaz, uint8_t adres, uint8_t *veri, int boy)
{
    return i2c_master_transmit_receive(cihaz, &adres, 1, veri, boy, SURE_MS);
}


static esp_err_t i2c_yaz(i2c_master_dev_handle_t cihaz, uint8_t adres, uint8_t deger)
{
    uint8_t paket[2] = {adres, deger};
    return i2c_master_transmit(cihaz, paket, 2, SURE_MS);
}


static void hat_kur(void)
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
}


// Adreste cihaz varsa hatta ekler
static bool cihaz_ekle(uint8_t adres, i2c_master_dev_handle_t *cihaz)
{
    if (i2c_master_probe(hat, adres, SURE_MS) != ESP_OK)
    {
        return false;
    }

    i2c_device_config_t ayar =
    {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = adres,
        .scl_speed_hz = 100000,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(hat, &ayar, cihaz));

    return true;
}


static uint16_t birlestir_dusuk_once(const uint8_t *b)
{
    return (uint16_t)(b[0] | (b[1] << 8));
}


static int16_t birlestir_yuksek_once(const uint8_t *b)
{
    return (int16_t)((b[0] << 8) | b[1]);
}


/* ---------------- BME280 ---------------- */

static bool bme_baslat(void)
{
    if (!cihaz_ekle(0x76, &bme) && !cihaz_ekle(0x77, &bme))
    {
        return false;
    }

    uint8_t k[24];

    if (i2c_oku(bme, 0x88, k, 24) != ESP_OK)
    {
        return false;
    }

    T1 = birlestir_dusuk_once(&k[0]);
    T2 = (int16_t)birlestir_dusuk_once(&k[2]);
    T3 = (int16_t)birlestir_dusuk_once(&k[4]);
    P1 = birlestir_dusuk_once(&k[6]);
    P2 = (int16_t)birlestir_dusuk_once(&k[8]);
    P3 = (int16_t)birlestir_dusuk_once(&k[10]);
    P4 = (int16_t)birlestir_dusuk_once(&k[12]);
    P5 = (int16_t)birlestir_dusuk_once(&k[14]);
    P6 = (int16_t)birlestir_dusuk_once(&k[16]);
    P7 = (int16_t)birlestir_dusuk_once(&k[18]);
    P8 = (int16_t)birlestir_dusuk_once(&k[20]);
    P9 = (int16_t)birlestir_dusuk_once(&k[22]);

    return true;
}


// Tek seferlik ölçüm yapar, başarılıysa true döner
static bool bme_olc(float *sicaklik, float *basinc_hpa)
{
    if (i2c_yaz(bme, 0xF4, 0x25) != ESP_OK)
    {
        return false;
    }

    vTaskDelay(pdMS_TO_TICKS(30));

    uint8_t d[6];

    if (i2c_oku(bme, 0xF7, d, 6) != ESP_OK)
    {
        return false;
    }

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

    return true;
}


/* ---------------- MPU6050 ---------------- */

static bool mpu_baslat(void)
{
    if (!cihaz_ekle(MPU_ADRES, &mpu))
    {
        return false;
    }

    // Uyku modundan çıkar
    return i2c_yaz(mpu, 0x6B, 0x00) == ESP_OK;
}


// İvmeölçerden roll ve pitch açısını hesaplar (derece)
static bool mpu_egim(float *roll, float *pitch)
{
    uint8_t d[6];

    if (i2c_oku(mpu, 0x3B, d, 6) != ESP_OK)
    {
        return false;
    }

    float ax = birlestir_yuksek_once(&d[0]) / 16384.0f;
    float ay = birlestir_yuksek_once(&d[2]) / 16384.0f;
    float az = birlestir_yuksek_once(&d[4]) / 16384.0f;

    *roll = atan2f(ay, az) * 57.29578f;
    *pitch = atan2f(-ax, sqrtf(ay * ay + az * az)) * 57.29578f;

    return true;
}


/* ---------------- DS18B20 (1-Wire) ---------------- */

static void ds_hat_kur(void)
{
    gpio_config_t ayar =
    {
        .pin_bit_mask = 1ULL << DS_PIN,
        .mode = GPIO_MODE_INPUT_OUTPUT_OD,
    };
    ESP_ERROR_CHECK(gpio_config(&ayar));
    gpio_set_level(DS_PIN, 1);
}


static bool ds_sifirla(void)
{
    gpio_set_level(DS_PIN, 0);
    esp_rom_delay_us(480);

    portENTER_CRITICAL(&kilit);
    gpio_set_level(DS_PIN, 1);
    esp_rom_delay_us(70);
    bool var = (gpio_get_level(DS_PIN) == 0);
    portEXIT_CRITICAL(&kilit);

    esp_rom_delay_us(410);

    return var;
}


static void ds_bit_yaz(int bit)
{
    portENTER_CRITICAL(&kilit);
    gpio_set_level(DS_PIN, 0);
    esp_rom_delay_us(bit ? 6 : 60);
    gpio_set_level(DS_PIN, 1);
    esp_rom_delay_us(bit ? 64 : 10);
    portEXIT_CRITICAL(&kilit);
}


static int ds_bit_oku(void)
{
    portENTER_CRITICAL(&kilit);
    gpio_set_level(DS_PIN, 0);
    esp_rom_delay_us(3);
    gpio_set_level(DS_PIN, 1);
    esp_rom_delay_us(9);
    int bit = gpio_get_level(DS_PIN);
    portEXIT_CRITICAL(&kilit);

    esp_rom_delay_us(55);

    return bit;
}


static void ds_bayt_yaz(uint8_t bayt)
{
    for (int i = 0; i < 8; i++)
    {
        ds_bit_yaz((bayt >> i) & 1);
    }
}


static uint8_t ds_bayt_oku(void)
{
    uint8_t bayt = 0;

    for (int i = 0; i < 8; i++)
    {
        bayt |= ds_bit_oku() << i;
    }

    return bayt;
}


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


static bool ds_olc(float *sicaklik)
{
    if (!ds_sifirla())
    {
        return false;
    }

    ds_bayt_yaz(0xCC);                  // hatta tek sensör var
    ds_bayt_yaz(0x44);                  // ölçümü başlat
    vTaskDelay(pdMS_TO_TICKS(800));     // bu sırada diğer görevler çalışır

    if (!ds_sifirla())
    {
        return false;
    }

    ds_bayt_yaz(0xCC);
    ds_bayt_yaz(0xBE);                  // sonucu oku

    uint8_t veri[9];

    for (int i = 0; i < 9; i++)
    {
        veri[i] = ds_bayt_oku();
    }

    if (crc8(veri, 8) != veri[8])
    {
        return false;
    }

    int16_t ham = (int16_t)((veri[1] << 8) | veri[0]);
    *sicaklik = ham / 16.0f;

    return true;
}


/* ---------------- Görevler ---------------- */

static void paket_gonder(const paket_t *paket)
{
    // Kuyruk doluysa beklemeden vazgeç, sensör görevi takılmasın
    xQueueSend(kuyruk, paket, 0);
}


static void bme_gorevi(void *arg)
{
    while (1)
    {
        paket_t p = {.kaynak = KAYNAK_BME};
        p.gecerli = bme_olc(&p.d[0], &p.d[1]);
        paket_gonder(&p);

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}


static void mpu_gorevi(void *arg)
{
    while (1)
    {
        paket_t p = {.kaynak = KAYNAK_MPU};
        p.gecerli = mpu_egim(&p.d[0], &p.d[1]);
        paket_gonder(&p);

        vTaskDelay(pdMS_TO_TICKS(100));
    }
}


static void ds_gorevi(void *arg)
{
    while (1)
    {
        paket_t p = {.kaynak = KAYNAK_DS};
        p.gecerli = ds_olc(&p.d[0]);
        paket_gonder(&p);

        vTaskDelay(pdMS_TO_TICKS(200));
    }
}


// Kuyruğu boşaltır, her sensörün son değerini tutar, belli aralıkla yazar
static void rapor_gorevi(void *arg)
{
    paket_t son[KAYNAK_SAYISI] = {0};
    TickType_t son_rapor = xTaskGetTickCount();

    while (1)
    {
        paket_t gelen;

        if (xQueueReceive(kuyruk, &gelen, pdMS_TO_TICKS(100)) == pdTRUE)
        {
            son[gelen.kaynak] = gelen;
        }

        if (xTaskGetTickCount() - son_rapor < pdMS_TO_TICKS(RAPOR_MS))
        {
            continue;
        }
        son_rapor = xTaskGetTickCount();

        if (son[KAYNAK_BME].gecerli)
        {
            printf("BME280: %6.2f C %7.2f hPa", son[KAYNAK_BME].d[0], son[KAYNAK_BME].d[1]);
        }
        else
        {
            printf("BME280: ---");
        }

        if (son[KAYNAK_DS].gecerli)
        {
            printf(" | DS18B20: %6.2f C", son[KAYNAK_DS].d[0]);
        }
        else
        {
            printf(" | DS18B20: ---");
        }

        if (son[KAYNAK_MPU].gecerli)
        {
            printf(" | Roll: %6.1f  Pitch: %6.1f\n", son[KAYNAK_MPU].d[0], son[KAYNAK_MPU].d[1]);
        }
        else
        {
            printf(" | MPU6050: ---\n");
        }
    }
}


void app_main(void)
{
    kuyruk = xQueueCreate(KUYRUK_BOYU, sizeof(paket_t));

    if (kuyruk == NULL)
    {
        printf("Kuyruk olusturulamadi\n");
        return;
    }

    hat_kur();
    ds_hat_kur();

    bool bme_var = bme_baslat();
    bool mpu_var = mpu_baslat();

    printf("BME280: %s, MPU6050: %s\n",
           bme_var ? "bulundu" : "YOK",
           mpu_var ? "bulundu" : "YOK");

    // I2C sensörleri çekirdek 0'da, DS18B20 ve rapor çekirdek 1'de
    if (bme_var)
    {
        xTaskCreatePinnedToCore(bme_gorevi, "bme", 4096, NULL, 5, NULL, 0);
    }

    if (mpu_var)
    {
        xTaskCreatePinnedToCore(mpu_gorevi, "mpu", 4096, NULL, 5, NULL, 0);
    }

    xTaskCreatePinnedToCore(ds_gorevi, "ds18b20", 4096, NULL, 5, NULL, 1);
    xTaskCreatePinnedToCore(rapor_gorevi, "rapor", 4096, NULL, 4, NULL, 1);
}