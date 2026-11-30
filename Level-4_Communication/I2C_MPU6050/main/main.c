#include <stdio.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"

#define SDA_PIN        21
#define SCL_PIN        22
#define MPU_ADRES      0x68
#define SURE_MS        100

#define IVME_BOLEN     16384.0f     // ±2 g aralığı
#define JIRO_BOLEN     131.0f       // ±250 derece/s aralığı

static i2c_master_dev_handle_t mpu;


static void i2c_kur(void)
{
    i2c_master_bus_handle_t hat;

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
    ESP_ERROR_CHECK(i2c_master_probe(hat, MPU_ADRES, SURE_MS));

    i2c_device_config_t cihaz_ayar =
    {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = MPU_ADRES,
        .scl_speed_hz = 400000,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(hat, &cihaz_ayar, &mpu));
}


// Sensörü uyku modundan çıkarır
static void mpu_uyandir(void)
{
    uint8_t paket[2] = {0x6B, 0x00};
    ESP_ERROR_CHECK(i2c_master_transmit(mpu, paket, 2, SURE_MS));
}


// İki baytı işaretli sayıya çevirir (önce yüksek bayt)
static int16_t birlestir(const uint8_t *b)
{
    return (int16_t)((b[0] << 8) | b[1]);
}


void app_main(void)
{
    i2c_kur();
    mpu_uyandir();
    vTaskDelay(pdMS_TO_TICKS(100));

    while (1)
    {
        uint8_t baslangic = 0x3B;
        uint8_t d[14];
        ESP_ERROR_CHECK(i2c_master_transmit_receive(mpu, &baslangic, 1, d, 14, SURE_MS));

        float ax = birlestir(&d[0]) / IVME_BOLEN;
        float ay = birlestir(&d[2]) / IVME_BOLEN;
        float az = birlestir(&d[4]) / IVME_BOLEN;

        float gx = birlestir(&d[8]) / JIRO_BOLEN;
        float gy = birlestir(&d[10]) / JIRO_BOLEN;
        float gz = birlestir(&d[12]) / JIRO_BOLEN;

        printf("Ivme (g): %6.2f %6.2f %6.2f   Jiro (d/s): %7.1f %7.1f %7.1f\n",
               ax, ay, az, gx, gy, gz);

        vTaskDelay(pdMS_TO_TICKS(200));
    }
}