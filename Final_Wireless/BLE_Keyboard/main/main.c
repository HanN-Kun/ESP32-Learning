#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "nvs_flash.h"
#include "esp_hidd.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "services/gap/ble_svc_gap.h"

#define BUTON       GPIO_NUM_0
#define TUS_BOSLUK  0x2C
#define CIHAZ_ADI   "ESP32-Klavye"

void ble_store_config_init(void);

static esp_hidd_dev_t *klavye;
static volatile bool bagli = false;

// Klavyenin kendini tanıtma tablosu (standart, ezberlenmez)
static const uint8_t tanim[] = {
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x01,
    0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01,
    0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
    0x95, 0x01, 0x75, 0x08, 0x81, 0x01,
    0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25, 0x65,
    0x05, 0x07, 0x19, 0x00, 0x29, 0x65, 0x81, 0x00,
    0xC0
};

static esp_hid_raw_report_map_t tanimlar[] = {
    {.data = tanim, .len = sizeof(tanim)},
};

static esp_hid_device_config_t klavye_ayar = {
    .vendor_id = 0x16C0,
    .product_id = 0x05DF,
    .version = 0x0100,
    .device_name = CIHAZ_ADI,
    .manufacturer_name = "Emirhan",
    .serial_number = "0001",
    .report_maps = tanimlar,
    .report_maps_len = 1,
};

static void reklam_baslat(void);

static int gap_olay(struct ble_gap_event *olay, void *arg)
{
    struct ble_gap_conn_desc bilgi;

    switch (olay->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (olay->connect.status != 0) {
            reklam_baslat();
        }
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        reklam_baslat();
        break;
    case BLE_GAP_EVENT_REPEAT_PAIRING:
        // Bilgisayar yeniden eşleşmek istiyorsa eski kaydı sil
        if (ble_gap_conn_find(olay->repeat_pairing.conn_handle, &bilgi) == 0) {
            ble_store_util_delete_peer(&bilgi.peer_id_addr);
        }
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    default:
        break;
    }
    return 0;
}

static void reklam_baslat(void)
{
    static ble_uuid16_t hid_uuid = BLE_UUID16_INIT(0x1812);

    struct ble_hs_adv_fields alanlar = {0};
    alanlar.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    alanlar.name = (const uint8_t *)CIHAZ_ADI;
    alanlar.name_len = strlen(CIHAZ_ADI);
    alanlar.name_is_complete = 1;
    alanlar.uuids16 = &hid_uuid;
    alanlar.num_uuids16 = 1;
    alanlar.uuids16_is_complete = 1;
    alanlar.appearance = 0x03C1;            // klavye
    alanlar.appearance_is_present = 1;

    int sonuc = ble_gap_adv_set_fields(&alanlar);
    if (sonuc != 0) {
        printf("Reklam verisi hatasi: %d\n", sonuc);
        return;
    }

    struct ble_gap_adv_params ayar = {0};
    ayar.conn_mode = BLE_GAP_CONN_MODE_UND;
    ayar.disc_mode = BLE_GAP_DISC_MODE_GEN;

    sonuc = ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, NULL, BLE_HS_FOREVER, &ayar, gap_olay, NULL);
    if (sonuc != 0) {
        printf("Reklam baslatilamadi: %d\n", sonuc);
        return;
    }
    printf("Reklam yapiliyor: %s\n", CIHAZ_ADI);
}

static void hid_olay(void *arg, esp_event_base_t taban, int32_t id, void *veri)
{
    switch ((esp_hidd_event_t)id) {
    case ESP_HIDD_START_EVENT:
        reklam_baslat();
        break;
    case ESP_HIDD_CONNECT_EVENT:
        bagli = true;
        printf("Baglandi.\n");
        break;
    case ESP_HIDD_DISCONNECT_EVENT:
        bagli = false;
        printf("Baglanti koptu.\n");
        reklam_baslat();
        break;
    default:
        break;
    }
}

static void ble_gorevi(void *arg)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static void tus_gonder(uint8_t tus)
{
    uint8_t rapor[8] = {0};
    rapor[2] = tus;
    esp_hidd_dev_input_set(klavye, 0, 1, rapor, sizeof(rapor));
}

void app_main(void)
{
    esp_err_t sonuc = nvs_flash_init();
    if (sonuc == ESP_ERR_NVS_NO_FREE_PAGES || sonuc == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        sonuc = nvs_flash_init();
    }
    ESP_ERROR_CHECK(sonuc);

    gpio_config_t buton_ayar = {
        .pin_bit_mask = 1ULL << BUTON,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&buton_ayar));

    ESP_ERROR_CHECK(nimble_port_init());

    // Eşleşme: şifresiz, bilgiler hafızada saklanır
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    ESP_ERROR_CHECK(esp_hidd_dev_init(&klavye_ayar, ESP_HID_TRANSPORT_BLE, hid_olay, &klavye));
    ble_svc_gap_device_name_set(CIHAZ_ADI);

    ble_store_config_init();
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    nimble_port_freertos_init(ble_gorevi);

    bool onceki = false;
    while (1) {
        bool basili = gpio_get_level(BUTON) == 0;
        if (basili != onceki) {
            onceki = basili;
            if (bagli) {
                tus_gonder(basili ? TUS_BOSLUK : 0);
                printf("%s\n", basili ? "Bosluk basildi" : "Birakildi");
            }
        }
        vTaskDelay(pdMS_TO_TICKS(30));      // aynı zamanda debounce
    }
}