#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2c_master.h"
#include "nvs_flash.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#define SDA_PIN     21
#define SCL_PIN     22
#define SURE_MS     100
#define CIHAZ_ADI   "ESP32-Sensor"

static i2c_master_bus_handle_t hat;
static i2c_master_dev_handle_t bme;
static uint16_t T1;
static int16_t T2, T3;

// BLE standardı: sıcaklık, 0.01 °C biriminde. 0x8000 = "değer bilinmiyor"
static volatile int16_t sicaklik_x100 = INT16_MIN;
static uint16_t sicaklik_handle;
static uint8_t adres_turu;


/* ---------------- BME280 (sadece sıcaklık) ---------------- */

static esp_err_t i2c_oku(uint8_t adres, uint8_t *veri, int boy)
{
    return i2c_master_transmit_receive(bme, &adres, 1, veri, boy, SURE_MS);
}

static esp_err_t i2c_yaz(uint8_t adres, uint8_t deger)
{
    uint8_t paket[2] = {adres, deger};
    return i2c_master_transmit(bme, paket, 2, SURE_MS);
}

static bool bme_baslat(void)
{
    i2c_master_bus_config_t hat_ayar = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = SDA_PIN,
        .scl_io_num = SCL_PIN,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&hat_ayar, &hat));

    uint8_t adres = 0x76;
    if (i2c_master_probe(hat, adres, SURE_MS) != ESP_OK) {
        adres = 0x77;
        if (i2c_master_probe(hat, adres, SURE_MS) != ESP_OK) {
            return false;
        }
    }

    i2c_device_config_t cihaz_ayar = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = adres,
        .scl_speed_hz = 100000,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(hat, &cihaz_ayar, &bme));

    uint8_t k[6];
    if (i2c_oku(0x88, k, 6) != ESP_OK) {
        return false;
    }
    T1 = (uint16_t)(k[0] | (k[1] << 8));
    T2 = (int16_t)(k[2] | (k[3] << 8));
    T3 = (int16_t)(k[4] | (k[5] << 8));
    return true;
}

static bool bme_olc(float *sicaklik)
{
    if (i2c_yaz(0xF4, 0x25) != ESP_OK) {
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(30));

    uint8_t d[3];
    if (i2c_oku(0xFA, d, 3) != ESP_OK) {
        return false;
    }

    int32_t ham = (d[0] << 12) | (d[1] << 4) | (d[2] >> 4);
    double v1 = (ham / 16384.0 - T1 / 1024.0) * T2;
    double fark = ham / 131072.0 - T1 / 8192.0;
    *sicaklik = (float)((v1 + fark * fark * T3) / 5120.0);
    return true;
}


/* ---------------- GATT: servis ve karakteristik ---------------- */

// Telefon sıcaklığı istediğinde (ya da bildirim gönderilirken) çağrılır
static int sicaklik_erisim(uint16_t baglanti, uint16_t handle,
                           struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    if (ctxt->op != BLE_GATT_ACCESS_OP_READ_CHR) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    int16_t deger = sicaklik_x100;
    int sonuc = os_mbuf_append(ctxt->om, &deger, sizeof(deger));
    return sonuc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static const struct ble_gatt_svc_def servisler[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(0x181A),
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = BLE_UUID16_DECLARE(0x2A6E),
                .access_cb = sicaklik_erisim,
                .val_handle = &sicaklik_handle,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
            },
            {0},
        },
    },
    {0},
};


/* ---------------- GAP: reklam ve bağlantı ---------------- */

static void reklam_baslat(void);

static int gap_olay(struct ble_gap_event *olay, void *arg)
{
    switch (olay->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (olay->connect.status == 0) {
            printf("Telefon baglandi.\n");
        } else {
            reklam_baslat();
        }
        break;

    case BLE_GAP_EVENT_DISCONNECT:
        printf("Baglanti koptu, reklam yeniden basliyor.\n");
        reklam_baslat();
        break;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        reklam_baslat();
        break;

    case BLE_GAP_EVENT_SUBSCRIBE:
        printf("Bildirimler %s\n", olay->subscribe.cur_notify ? "acildi" : "kapandi");
        break;

    default:
        break;
    }
    return 0;
}

static void reklam_baslat(void)
{
    struct ble_hs_adv_fields alanlar;
    memset(&alanlar, 0, sizeof(alanlar));
    alanlar.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    alanlar.name = (const uint8_t *)CIHAZ_ADI;
    alanlar.name_len = strlen(CIHAZ_ADI);
    alanlar.name_is_complete = 1;

    int sonuc = ble_gap_adv_set_fields(&alanlar);
    if (sonuc != 0) {
        printf("Reklam verisi ayarlanamadi: %d\n", sonuc);
        return;
    }

    struct ble_gap_adv_params ayar;
    memset(&ayar, 0, sizeof(ayar));
    ayar.conn_mode = BLE_GAP_CONN_MODE_UND;
    ayar.disc_mode = BLE_GAP_DISC_MODE_GEN;

    sonuc = ble_gap_adv_start(adres_turu, NULL, BLE_HS_FOREVER, &ayar, gap_olay, NULL);
    if (sonuc != 0) {
        printf("Reklam baslatilamadi: %d\n", sonuc);
        return;
    }
    printf("Reklam yapiliyor: %s\n", CIHAZ_ADI);
}

// Bluetooth yığını hazır olunca çağrılır
static void ble_hazir(void)
{
    ESP_ERROR_CHECK(ble_hs_util_ensure_addr(0) == 0 ? ESP_OK : ESP_FAIL);
    ESP_ERROR_CHECK(ble_hs_id_infer_auto(0, &adres_turu) == 0 ? ESP_OK : ESP_FAIL);
    reklam_baslat();
}

static void ble_gorevi(void *arg)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}


void app_main(void)
{
    esp_err_t sonuc = nvs_flash_init();
    if (sonuc == ESP_ERR_NVS_NO_FREE_PAGES || sonuc == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        sonuc = nvs_flash_init();
    }
    ESP_ERROR_CHECK(sonuc);

    bool bme_var = bme_baslat();
    printf("\nBME280: %s\n", bme_var ? "bulundu" : "YOK");

    ESP_ERROR_CHECK(nimble_port_init());

    ble_svc_gap_init();
    ble_svc_gatt_init();
    ESP_ERROR_CHECK(ble_gatts_count_cfg(servisler) == 0 ? ESP_OK : ESP_FAIL);
    ESP_ERROR_CHECK(ble_gatts_add_svcs(servisler) == 0 ? ESP_OK : ESP_FAIL);
    ESP_ERROR_CHECK(ble_svc_gap_device_name_set(CIHAZ_ADI) == 0 ? ESP_OK : ESP_FAIL);

    ble_hs_cfg.sync_cb = ble_hazir;
    nimble_port_freertos_init(ble_gorevi);

    while (1) {
        float sicaklik;
        if (bme_var && bme_olc(&sicaklik)) {
            sicaklik_x100 = (int16_t)(sicaklik * 100);
            printf("Sicaklik: %.2f C\n", sicaklik);
        } else {
            sicaklik_x100 = INT16_MIN;
            printf("Sensor okunamadi\n");
        }

        // Abone olan telefona yeni değeri gönder
        ble_gatts_chr_updated(sicaklik_handle);
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}