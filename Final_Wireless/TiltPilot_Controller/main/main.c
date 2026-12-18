#include <stdio.h>
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_timer.h"

#define SDA_PIN             21
#define SCL_PIN             22
#define MPU_ADRES           0x68
#define SURE_MS             100
#define BUTON               GPIO_NUM_0      // BOOT butonu = ateş

#define DONGU_MS            10              // 100 Hz ölçüm
#define GONDERME_HER        2               // her 2 ölçümde bir gönder (50 Hz)
#define ALFA                0.98f           // complementary filter, jiroskop payı
#define KALIBRASYON_ORNEK   300
#define RAD_DERECE          57.2957795f

#define OLU_BOLGE_DERECE    3.0f            // bu kadar eğim yok sayılır
#define MAKS_DERECE         30.0f           // bu ve üstü = tam yatış (1.0)

// Sensör ters monte edildi: eksenleri yazılımda çeviriyoruz
#define ISARET_AX   -1.0f
#define ISARET_AY   -1.0f
#define ISARET_AZ   -1.0f
#define ISARET_GX    1.0f
#define ISARET_GY    1.0f
#define ISARET_GZ   -1.0f

static i2c_master_bus_handle_t hat;
static i2c_master_dev_handle_t mpu;


/* ---------------- MPU6050 (C1'deki kod) ---------------- */

static esp_err_t yaz(uint8_t adres, uint8_t deger)
{
    uint8_t paket[2] = {adres, deger};
    return i2c_master_transmit(mpu, paket, 2, SURE_MS);
}


static esp_err_t oku(uint8_t adres, uint8_t *veri, int boy)
{
    return i2c_master_transmit_receive(mpu, &adres, 1, veri, boy, SURE_MS);
}


static bool mpu_baslat(void)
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

    if (i2c_master_probe(hat, MPU_ADRES, SURE_MS) != ESP_OK)
    {
        return false;
    }

    i2c_device_config_t cihaz_ayar =
    {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = MPU_ADRES,
        .scl_speed_hz = 400000,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(hat, &cihaz_ayar, &mpu));

    yaz(0x6B, 0x00);        // uykudan uyandır
    vTaskDelay(pdMS_TO_TICKS(100));
    yaz(0x1A, 0x03);        // dijital alçak geçiren filtre, yaklaşık 44 Hz
    yaz(0x1B, 0x00);        // jiroskop: ±250 °/s
    yaz(0x1C, 0x00);        // ivmeölçer: ±2 g

    return true;
}


static bool mpu_olc(float *ax, float *ay, float *az, float *gx, float *gy, float *gz)
{
    uint8_t d[14];

    if (oku(0x3B, d, 14) != ESP_OK)
    {
        return false;
    }

    int16_t ham[7];

    for (int i = 0; i < 7; i++)
    {
        ham[i] = (int16_t)((d[2 * i] << 8) | d[2 * i + 1]);
    }

    *ax = ISARET_AX * ham[0] / 16384.0f;
    *ay = ISARET_AY * ham[1] / 16384.0f;
    *az = ISARET_AZ * ham[2] / 16384.0f;
    *gx = ISARET_GX * ham[4] / 131.0f;
    *gy = ISARET_GY * ham[5] / 131.0f;
    *gz = ISARET_GZ * ham[6] / 131.0f;

    return true;
}


/* ---------------- Kontrolcü ---------------- */

// Derece farkını -1..+1 aralığına çevirir (ölü bölge dışarıda kalır)
static float normalle(float fark)
{
    float mutlak = fabsf(fark);

    if (mutlak <= OLU_BOLGE_DERECE)
    {
        return 0.0f;
    }

    float deger = (mutlak - OLU_BOLGE_DERECE) / (MAKS_DERECE - OLU_BOLGE_DERECE);

    if (deger > 1.0f)
    {
        deger = 1.0f;
    }

    return (fark < 0) ? -deger : deger;
}


static void uart_ve_buton_kur(void)
{
    // Bilgisayardan komut (z) okuyabilmek için sürücüyü kuruyoruz
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 256, 0, 0, NULL, 0));

    gpio_config_t buton_ayar =
    {
        .pin_bit_mask = 1ULL << BUTON,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&buton_ayar));
}


void app_main(void)
{
    uart_ve_buton_kur();
    printf("\n");

    if (!mpu_baslat())
    {
        printf("M,MPU6050 bulunamadi. Kablolari kontrol et.\n");
        return;
    }

    // Jiroskop sıfır ayarı
    printf("M,Kalibrasyon basliyor, karti HAREKETSIZ tut...\n");
    vTaskDelay(pdMS_TO_TICKS(1000));

    float gx_ofset = 0, gy_ofset = 0;
    int basarili = 0;

    for (int i = 0; i < KALIBRASYON_ORNEK; i++)
    {
        float ax, ay, az, gx, gy, gz;

        if (mpu_olc(&ax, &ay, &az, &gx, &gy, &gz))
        {
            gx_ofset += gx;
            gy_ofset += gy;
            basarili++;
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }

    if (basarili == 0)
    {
        printf("M,Sensor okunamadi.\n");
        return;
    }
    gx_ofset /= basarili;
    gy_ofset /= basarili;

    // Başlangıç açısı ve merkez (düz uçuş) = şu anki duruş
    float roll = 0, pitch = 0;
    {
        float ax, ay, az, gx, gy, gz;

        if (mpu_olc(&ax, &ay, &az, &gx, &gy, &gz))
        {
            roll = atan2f(ay, az) * RAD_DERECE;
            pitch = atan2f(-ax, sqrtf(ay * ay + az * az)) * RAD_DERECE;
        }
    }
    float merkez_roll = roll;
    float merkez_pitch = pitch;

    printf("M,Hazir. Merkez ayarlandi. Yeniden merkezlemek icin 'z' yaz.\n");

    TickType_t son_uyanis = xTaskGetTickCount();
    int64_t onceki_us = esp_timer_get_time();
    int sayac = 0;

    while (1)
    {
        vTaskDelayUntil(&son_uyanis, pdMS_TO_TICKS(DONGU_MS));

        // Bilgisayardan gelen komutlar
        uint8_t komut;

        while (uart_read_bytes(UART_NUM_0, &komut, 1, 0) > 0)
        {
            if (komut == 'z' || komut == 'Z')
            {
                merkez_roll = roll;
                merkez_pitch = pitch;
                printf("M,Merkez yeniden ayarlandi.\n");
            }
        }

        int64_t simdi_us = esp_timer_get_time();
        float dt = (simdi_us - onceki_us) / 1000000.0f;
        onceki_us = simdi_us;

        if (dt > 0.1f)
        {
            dt = 0.1f;
        }

        float ax, ay, az, gx, gy, gz;

        if (!mpu_olc(&ax, &ay, &az, &gx, &gy, &gz))
        {
            continue;
        }

        gx -= gx_ofset;
        gy -= gy_ofset;

        float roll_ivme = atan2f(ay, az) * RAD_DERECE;
        float pitch_ivme = atan2f(-ax, sqrtf(ay * ay + az * az)) * RAD_DERECE;

        roll = ALFA * (roll + gx * dt) + (1.0f - ALFA) * roll_ivme;
        pitch = ALFA * (pitch + gy * dt) + (1.0f - ALFA) * pitch_ivme;

        sayac++;
        if (sayac >= GONDERME_HER)
        {
            sayac = 0;

            float roll_n = normalle(roll - merkez_roll);
            float pitch_n = normalle(pitch - merkez_pitch);
            int ates = (gpio_get_level(BUTON) == 0) ? 1 : 0;

            printf("T,%.3f,%.3f,%d\n", roll_n, pitch_n, ates);
        }
    }
}