#include <stdio.h>
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"
#include "esp_timer.h"

#define SDA_PIN             21
#define SCL_PIN             22
#define MPU_ADRES           0x68
#define SURE_MS             100

#define DONGU_MS            10          // 100 Hz ölçüm
#define YAZDIRMA_HER        10          // her 10 ölçümde bir yazdır (10 Hz)
#define ALFA                0.98f       // jiroskop payı
#define KALIBRASYON_ORNEK   300         // jiroskop sıfır ayarı için ölçüm sayısı
#define RAD_DERECE          57.2957795f
#define ISARET_AX   -1.0f
#define ISARET_AY   -1.0f
#define ISARET_AZ   -1.0f
#define ISARET_GX    1.0f
#define ISARET_GY    1.0f
#define ISARET_GZ   -1.0f

static i2c_master_bus_handle_t hat;
static i2c_master_dev_handle_t mpu;


/* ---------------- MPU6050 ---------------- */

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

    uint8_t kimlik = 0;
    oku(0x75, &kimlik, 1);
    printf("MPU6050 kimlik: 0x%02X (genelde 0x68)\n", kimlik);

    yaz(0x6B, 0x00);        // uykudan uyandır
    vTaskDelay(pdMS_TO_TICKS(100));
    yaz(0x1A, 0x03);        // dijital alçak geçiren filtre, yaklaşık 44 Hz
    yaz(0x1B, 0x00);        // jiroskop: ±250 °/s  (131 LSB per °/s)
    yaz(0x1C, 0x00);        // ivmeölçer: ±2 g     (16384 LSB per g)

    return true;
}


// Ivme (g) ve dönme hızı (°/s) okur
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
    // ham[3] sıcaklık, kullanmıyoruz
    *gx = ISARET_GX * ham[4] / 131.0f;
    *gy = ISARET_GY * ham[5] / 131.0f;
    *gz = ISARET_GZ * ham[6] / 131.0f;

    return true;
}


void app_main(void)
{
    printf("\n");

    if (!mpu_baslat())
    {
        printf("MPU6050 bulunamadi. Kablolari kontrol et.\n");
        return;
    }

    // 1) Jiroskop sıfır ayarı: kart hareketsizken ortalamasını al
    printf("Kalibrasyon basliyor, karti HAREKETSIZ tut...\n");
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
        printf("Sensor okunamadi.\n");
        return;
    }
    gx_ofset /= basarili;
    gy_ofset /= basarili;
    printf("Kalibrasyon bitti. Ofset: gx=%.2f  gy=%.2f (derece/sn)\n", gx_ofset, gy_ofset);

    // 2) Başlangıç açısını ivmeölçerden al, filtre doğru yerden başlasın
    float roll = 0, pitch = 0;
    {
        float ax, ay, az, gx, gy, gz;

        if (mpu_olc(&ax, &ay, &az, &gx, &gy, &gz))
        {
            roll = atan2f(ay, az) * RAD_DERECE;
            pitch = atan2f(-ax, sqrtf(ay * ay + az * az)) * RAD_DERECE;
        }
    }

    // 3) Ana döngü: tam 100 Hz
    TickType_t son_uyanis = xTaskGetTickCount();
    int64_t onceki_us = esp_timer_get_time();
    int sayac = 0;
    int hata = 0;

    while (1)
    {
        vTaskDelayUntil(&son_uyanis, pdMS_TO_TICKS(DONGU_MS));

        int64_t simdi_us = esp_timer_get_time();
        float dt = (simdi_us - onceki_us) / 1000000.0f;
        onceki_us = simdi_us;

        if (dt > 0.1f)
        {
            dt = 0.1f;      // uzun bir aksama olursa jiroskop sıçramasın
        }

        float ax, ay, az, gx, gy, gz;

        if (!mpu_olc(&ax, &ay, &az, &gx, &gy, &gz))
        {
            hata++;
            printf("Okuma hatasi (%d)\n", hata);
            continue;
        }

        gx -= gx_ofset;
        gy -= gy_ofset;

        // Sadece ivmeölçerden açı
        float roll_ivme = atan2f(ay, az) * RAD_DERECE;
        float pitch_ivme = atan2f(-ax, sqrtf(ay * ay + az * az)) * RAD_DERECE;

        // Complementary filter
        roll = ALFA * (roll + gx * dt) + (1.0f - ALFA) * roll_ivme;
        pitch = ALFA * (pitch + gy * dt) + (1.0f - ALFA) * pitch_ivme;

        sayac++;
        if (sayac >= YAZDIRMA_HER)
        {
            sayac = 0;
            printf("Roll: %6.1f   Pitch: %6.1f     (sadece ivme: %6.1f  %6.1f)\n",
                   roll, pitch, roll_ivme, pitch_ivme);
        }
    }
}