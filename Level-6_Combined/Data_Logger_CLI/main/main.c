#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdarg.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "driver/i2c_master.h"
#include "nvs_flash.h"
#include "nvs.h"

#define PC_UART         UART_NUM_0
#define TAMPON          256
#define KOMUT_BOYU      32

#define SDA_PIN         21
#define SCL_PIN         22
#define SURE_MS         100

#define KAYIT_SAYISI    20

// Flash'ta saklanan tek bir ölçüm
typedef struct
{
    uint32_t no;
    float sicaklik;
    float basinc;
} kayit_t;

static kayit_t gecmis[KAYIT_SAYISI];
static int32_t toplam = 0;              // şimdiye kadar kaydedilen toplam ölçüm
static nvs_handle_t depo;

static i2c_master_bus_handle_t hat;
static i2c_master_dev_handle_t bme;
static bool bme_var = false;

// BME280 kalibrasyon sayıları
static uint16_t T1, P1;
static int16_t T2, T3, P2, P3, P4, P5, P6, P7, P8, P9;


/* ---------------- Bilgisayara yazma ---------------- */

// printf gibi biçimli metin gönderir
static void yazf(const char *bicim, ...)
{
    char tampon[128];
    va_list arg;

    va_start(arg, bicim);
    vsnprintf(tampon, sizeof(tampon), bicim, arg);
    va_end(arg);

    uart_write_bytes(PC_UART, tampon, strlen(tampon));
}


static void uart_kur(void)
{
    uart_config_t uart_ayar =
    {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_ERROR_CHECK(uart_driver_install(PC_UART, TAMPON, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(PC_UART, &uart_ayar));
}


/* ---------------- BME280 ---------------- */

static esp_err_t i2c_oku(uint8_t adres, uint8_t *veri, int boy)
{
    return i2c_master_transmit_receive(bme, &adres, 1, veri, boy, SURE_MS);
}


static esp_err_t i2c_yaz(uint8_t adres, uint8_t deger)
{
    uint8_t paket[2] = {adres, deger};
    return i2c_master_transmit(bme, paket, 2, SURE_MS);
}


static uint16_t birlestir(const uint8_t *b)
{
    return (uint16_t)(b[0] | (b[1] << 8));
}


// Sensörü bulur ve kalibrasyon sayılarını okur
static bool bme_baslat(void)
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
    ESP_ERROR_CHECK(i2c_master_bus_add_device(hat, &cihaz_ayar, &bme));

    uint8_t k[24];

    if (i2c_oku(0x88, k, 24) != ESP_OK)
    {
        return false;
    }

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


// Tek seferlik ölçüm yapar, başarılıysa true döner
static bool bme_olc(float *sicaklik, float *basinc_hpa)
{
    if (!bme_var || i2c_yaz(0xF4, 0x25) != ESP_OK)
    {
        return false;
    }

    vTaskDelay(pdMS_TO_TICKS(30));

    uint8_t d[6];

    if (i2c_oku(0xF7, d, 6) != ESP_OK)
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


/* ---------------- Kayıt (NVS) ---------------- */

static void nvs_kur(void)
{
    esp_err_t sonuc = nvs_flash_init();

    if (sonuc == ESP_ERR_NVS_NO_FREE_PAGES || sonuc == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        sonuc = nvs_flash_init();
    }
    ESP_ERROR_CHECK(sonuc);

    ESP_ERROR_CHECK(nvs_open("logger", NVS_READWRITE, &depo));
}


// Flash'taki kayıtları belleğe alır, kayıt yoksa sıfırdan başlar
static void kayitlari_yukle(void)
{
    esp_err_t sonuc = nvs_get_i32(depo, "toplam", &toplam);

    if (sonuc == ESP_ERR_NVS_NOT_FOUND)
    {
        toplam = 0;
    }
    else
    {
        ESP_ERROR_CHECK(sonuc);
    }

    size_t boy = sizeof(gecmis);
    sonuc = nvs_get_blob(depo, "gecmis", gecmis, &boy);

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
    toplam++;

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


static void tumunu_sil(void)
{
    ESP_ERROR_CHECK(nvs_erase_all(depo));
    ESP_ERROR_CHECK(nvs_commit(depo));

    memset(gecmis, 0, sizeof(gecmis));
    toplam = 0;
}


/* ---------------- Komutlar ---------------- */

static void kayitli_sayisi_yaz(void)
{
    int32_t adet = toplam < KAYIT_SAYISI ? toplam : KAYIT_SAYISI;
    yazf("Kayitli olcum: %ld / %d\r\n", (long)adet, KAYIT_SAYISI);
}


// Eskiden yeniye doğru listeler
static void listele(void)
{
    int32_t adet = toplam < KAYIT_SAYISI ? toplam : KAYIT_SAYISI;

    if (adet == 0)
    {
        yazf("Kayit yok.\r\n");
        return;
    }

    kayitli_sayisi_yaz();

    for (int32_t k = toplam - adet; k < toplam; k++)
    {
        const kayit_t *r = &gecmis[k % KAYIT_SAYISI];
        yazf("#%lu   %.2f C   %.2f hPa\r\n", (unsigned long)r->no, r->sicaklik, r->basinc);
    }
}


static void komut_isle(const char *komut)
{
    float sicaklik = 0;
    float basinc = 0;

    if (strcmp(komut, "oku") == 0)
    {
        if (bme_olc(&sicaklik, &basinc))
        {
            yazf("Sicaklik: %.2f C   Basinc: %.2f hPa\r\n", sicaklik, basinc);
        }
        else
        {
            yazf("Sensor okunamadi. Kablolari kontrol et.\r\n");
        }
    }
    else if (strcmp(komut, "kaydet") == 0)
    {
        if (bme_olc(&sicaklik, &basinc))
        {
            kayit_ekle(sicaklik, basinc);
            yazf("Kaydedildi: #%ld   %.2f C   %.2f hPa\r\n", (long)toplam, sicaklik, basinc);
        }
        else
        {
            yazf("Sensor okunamadi, kayit yapilmadi.\r\n");
        }
    }
    else if (strcmp(komut, "listele") == 0)
    {
        listele();
    }
    else if (strcmp(komut, "sil") == 0)
    {
        yazf("Tum kayitlar silinecek. Onaylamak icin: sil evet\r\n");
    }
    else if (strcmp(komut, "sil evet") == 0)
    {
        tumunu_sil();
        yazf("Tum kayitlar silindi.\r\n");
    }
    else
    {
        yazf("Komutlar: oku, kaydet, listele, sil, yardim\r\n");
    }
}


void app_main(void)
{
    uart_kur();
    nvs_kur();
    kayitlari_yukle();
    bme_var = bme_baslat();

    yazf("\r\n=== Mini Veri Kaydedici ===\r\n");
    yazf("BME280: %s\r\n", bme_var ? "bulundu" : "YOK (oku ve kaydet calismaz)");
    kayitli_sayisi_yaz();
    yazf("Komutlar: oku, kaydet, listele, sil, yardim\r\n");

    char komut[KOMUT_BOYU];
    int uzunluk = 0;

    while (1)
    {
        char harf;

        if (uart_read_bytes(PC_UART, &harf, 1, pdMS_TO_TICKS(100)) != 1)
        {
            continue;
        }

        if (harf == '\r' || harf == '\n')
        {
            if (uzunluk > 0)
            {
                komut[uzunluk] = '\0';
                yazf("\r\n");
                komut_isle(komut);
                uzunluk = 0;
            }
        }
        else if (harf == 0x08 || harf == 0x7F)
        {
            // Backspace: son harfi sil
            if (uzunluk > 0)
            {
                uzunluk--;
                yazf("\b \b");
            }
        }
        else if (uzunluk < KOMUT_BOYU - 1)
        {
            komut[uzunluk++] = harf;
            uart_write_bytes(PC_UART, &harf, 1);     // yazdığını ekranda göster
        }
    }
}