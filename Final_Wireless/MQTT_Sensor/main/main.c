#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "mqtt_client.h"
#include "wifi_bilgi.h"

#define LED_PIN         GPIO_NUM_26
#define SDA_PIN         21
#define SCL_PIN         22
#define SURE_MS         100

#define KONU_SENSOR     "esp32/sensor"
#define KONU_LED        "esp32/led"

#define WIFI_BIT        (1 << 0)
#define MQTT_BIT        (1 << 1)

static EventGroupHandle_t olaylar;
static esp_mqtt_client_handle_t istemci;

static i2c_master_bus_handle_t hat;
static i2c_master_dev_handle_t bme;

static uint16_t T1, P1;
static int16_t T2, T3, P2, P3, P4, P5, P6, P7, P8, P9;


/* ---------------- BME280 (A3'teki kod) ---------------- */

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

    uint8_t k[24];
    if (i2c_oku(0x88, k, 24) != ESP_OK) {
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

static bool bme_olc(float *sicaklik, float *basinc_hpa)
{
    if (i2c_yaz(0xF4, 0x25) != ESP_OK) {
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(30));

    uint8_t d[6];
    if (i2c_oku(0xF7, d, 6) != ESP_OK) {
        return false;
    }

    int32_t ham_p = (d[0] << 12) | (d[1] << 4) | (d[2] >> 4);
    int32_t ham_t = (d[3] << 12) | (d[4] << 4) | (d[5] >> 4);

    double v1 = (ham_t / 16384.0 - T1 / 1024.0) * T2;
    double fark = ham_t / 131072.0 - T1 / 8192.0;
    double t_ince = v1 + fark * fark * T3;
    *sicaklik = (float)(t_ince / 5120.0);

    v1 = t_ince / 2.0 - 64000.0;
    double v2 = v1 * v1 * P6 / 32768.0;
    v2 = v2 + v1 * P5 * 2.0;
    v2 = v2 / 4.0 + P4 * 65536.0;
    v1 = (P3 * v1 * v1 / 524288.0 + P2 * v1) / 524288.0;
    v1 = (1.0 + v1 / 32768.0) * P1;
    if (v1 == 0) {
        return false;
    }

    double p = 1048576.0 - ham_p;
    p = (p - v2 / 4096.0) * 6250.0 / v1;
    v1 = P9 * p * p / 2147483648.0;
    v2 = p * P8 / 32768.0;
    p = p + (v1 + v2 + P7) / 16.0;

    *basinc_hpa = (float)(p / 100.0);
    return true;
}


/* ---------------- Wi-Fi ---------------- */

static void wifi_olay(void *arg, esp_event_base_t taban, int32_t olay_id, void *veri)
{
    if (taban == WIFI_EVENT && olay_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (taban == WIFI_EVENT && olay_id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *bilgi = veri;
        xEventGroupClearBits(olaylar, WIFI_BIT);
        printf("Wi-Fi yok (neden kodu: %d). Tekrar denenecek.\n", bilgi->reason);
        vTaskDelay(pdMS_TO_TICKS(2000));
        esp_wifi_connect();
    } else if (taban == IP_EVENT && olay_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *bilgi = veri;
        printf("Wi-Fi baglandi. IP: " IPSTR "\n", IP2STR(&bilgi->ip_info.ip));
        xEventGroupSetBits(olaylar, WIFI_BIT);
    }
}

static void nvs_kur(void)
{
    esp_err_t sonuc = nvs_flash_init();
    if (sonuc == ESP_ERR_NVS_NO_FREE_PAGES || sonuc == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        sonuc = nvs_flash_init();
    }
    ESP_ERROR_CHECK(sonuc);
}

static void wifi_baslat(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t baslangic_ayar = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&baslangic_ayar));

    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_olay, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_olay, NULL, NULL));

    wifi_config_t wifi_ayar = {
        .sta = {
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
            .pmf_cfg = {.capable = true, .required = false},
        },
    };
    strncpy((char *)wifi_ayar.sta.ssid, WIFI_SSID, sizeof(wifi_ayar.sta.ssid) - 1);
    strncpy((char *)wifi_ayar.sta.password, WIFI_SIFRE, sizeof(wifi_ayar.sta.password) - 1);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_ayar));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));   // güç tasarrufunu kapat
}


/* ---------------- MQTT ---------------- */

static void mqtt_olay(void *arg, esp_event_base_t taban, int32_t olay_id, void *veri)
{
    esp_mqtt_event_handle_t olay = veri;

    switch ((esp_mqtt_event_id_t)olay_id) {
    case MQTT_EVENT_CONNECTED:
        printf("MQTT baglandi.\n");
        xEventGroupSetBits(olaylar, MQTT_BIT);
        // Abonelik her bağlantıda yeniden yapılır
        esp_mqtt_client_subscribe(istemci, KONU_LED, 1);
        break;

    case MQTT_EVENT_DISCONNECTED:
        printf("MQTT baglantisi yok, tekrar denenecek.\n");
        xEventGroupClearBits(olaylar, MQTT_BIT);
        break;

    case MQTT_EVENT_DATA:
        // Gelen veri '\0' ile bitmez, bu yüzden uzunluğa da bakıyoruz
        if (olay->topic_len != strlen(KONU_LED) ||
            strncmp(olay->topic, KONU_LED, olay->topic_len) != 0) {
            break;
        }
        if (olay->data_len == 2 && strncmp(olay->data, "ac", 2) == 0) {
            gpio_set_level(LED_PIN, 1);
            printf("Komut: LED acildi\n");
        } else if (olay->data_len == 5 && strncmp(olay->data, "kapat", 5) == 0) {
            gpio_set_level(LED_PIN, 0);
            printf("Komut: LED kapatildi\n");
        } else {
            printf("Bilinmeyen komut: %.*s\n", olay->data_len, olay->data);
        }
        break;

    default:
        break;
    }
}

static void mqtt_baslat(void)
{
    esp_mqtt_client_config_t ayar = {
        .broker.address.uri = MQTT_ADRESI,
    };
    istemci = esp_mqtt_client_init(&ayar);
    if (istemci == NULL) {
        printf("MQTT istemcisi olusturulamadi.\n");
        abort();
    }
    ESP_ERROR_CHECK(esp_mqtt_client_register_event(istemci, ESP_EVENT_ANY_ID, mqtt_olay, NULL));
    ESP_ERROR_CHECK(esp_mqtt_client_start(istemci));
}


void app_main(void)
{
    olaylar = xEventGroupCreate();

    gpio_config_t led_ayar = {
        .pin_bit_mask = 1ULL << LED_PIN,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&led_ayar));

    bool bme_var = bme_baslat();
    printf("\nBME280: %s\n", bme_var ? "bulundu" : "YOK");

    nvs_kur();
    wifi_baslat();
    xEventGroupWaitBits(olaylar, WIFI_BIT, pdFALSE, pdTRUE, portMAX_DELAY);

    mqtt_baslat();

    while (1) {
        // Broker'a bağlı değilsek bekle
        xEventGroupWaitBits(olaylar, MQTT_BIT, pdFALSE, pdTRUE, portMAX_DELAY);

        float sicaklik = 0, basinc = 0;
        char mesaj[96];

        if (bme_var && bme_olc(&sicaklik, &basinc)) {
            snprintf(mesaj, sizeof(mesaj), "{\"sicaklik\":%.2f,\"basinc\":%.2f}",
                     sicaklik, basinc);
        } else {
            snprintf(mesaj, sizeof(mesaj), "{\"hata\":\"sensor okunamadi\"}");
        }

        if (esp_mqtt_client_publish(istemci, KONU_SENSOR, mesaj, 0, 0, 0) >= 0) {
            printf("Gonderildi: %s\n", mesaj);
        }

        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}