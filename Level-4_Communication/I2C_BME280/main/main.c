#include <stdio.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"

#define SDA_PIN     21
#define SCL_PIN     22
#define SURE_MS     100

static i2c_master_bus_handle_t hat;
static i2c_master_dev_handle_t sensor;

// Fabrika kalibrasyon sayıları
static uint16_t T1, P1;
static int16_t T2, T3, P2, P3, P4, P5, P6, P7, P8, P9;


static void oku(uint8_t adres, uint8_t *veri, int boy)
{
    ESP_ERROR_CHECK(i2c_master_transmit_receive(sensor, &adres, 1, veri, boy, SURE_MS));
}


static void yaz(uint8_t adres, uint8_t deger)
{
    uint8_t paket[2] = {adres, deger};
    ESP_ERROR_CHECK(i2c_master_transmit(sensor, paket, 2, SURE_MS));
}


// İki baytı birleştirir (önce düşük bayt)
static uint16_t birlestir(const uint8_t *b)
{
    return (uint16_t)(b[0] | (b[1] << 8));
}


// I2C hattını kurar, sensörü bulur ve ekler
static bool sensor_bul(void)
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
    printf("Sensor bulundu, adres: 0x%02X\n", adres);

    return true;
}


static void sensor_kur(void)
{
    uint8_t kimlik = 0;
    oku(0xD0, &kimlik, 1);
    printf("Kimlik: 0x%02X (0x58 = BMP280, 0x60 = BME280)\n", kimlik);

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

    // Sürekli ölçüm modunu başlat
    yaz(0xF4, 0x27);
}


// Ham değerleri okuyup veri sayfasındaki formülle çevirir
static void olc(double *sicaklik, double *basinc_hpa)
{
    uint8_t d[6];
    oku(0xF7, d, 6);

    int32_t ham_p = (d[0] << 12) | (d[1] << 4) | (d[2] >> 4);
    int32_t ham_t = (d[3] << 12) | (d[4] << 4) | (d[5] >> 4);

    // Sıcaklık
    double v1 = (ham_t / 16384.0 - T1 / 1024.0) * T2;
    double fark = ham_t / 131072.0 - T1 / 8192.0;
    double t_ince = v1 + fark * fark * T3;
    *sicaklik = t_ince / 5120.0;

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

    *basinc_hpa = p / 100.0;
}


void app_main(void)
{
    if (!sensor_bul())
    {
        printf("Sensor bulunamadi. Kablolari ve lehimi kontrol et.\n");
        return;
    }

    sensor_kur();

    while (1)
    {
        vTaskDelay(pdMS_TO_TICKS(1000));

        double sicaklik = 0;
        double basinc = 0;
        olc(&sicaklik, &basinc);

        printf("Sicaklik: %.2f C   Basinc: %.2f hPa\n", sicaklik, basinc);
    }
}