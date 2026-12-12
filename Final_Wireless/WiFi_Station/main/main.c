#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "nvs_flash.h"
#include "wifi_bilgi.h"

#define BAGLANDI_BIT        (1 << 0)
#define YENIDEN_DENEME_MS   2000
#define ILK_BEKLEME_MS      15000
#define RAPOR_MS            5000

static EventGroupHandle_t olaylar;
static char ip_metni[16] = "-";


// Kopma nedenine göre kullanıcıya ipucu verir
static void neden_ipucu(int neden)
{
    if (neden == WIFI_REASON_NO_AP_FOUND)
    {
        printf("  Ipucu: Ag bulunamadi. Ag adini ve ag 2.4 GHz mi, kontrol et.\n");
    }
    else if (neden == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || neden == WIFI_REASON_HANDSHAKE_TIMEOUT)
    {
        printf("  Ipucu: Sifre yanlis olabilir.\n");
    }
}


// Wi-Fi ve IP olaylarını burada yakalıyoruz
static void olay_isleyici(void *arg, esp_event_base_t taban, int32_t olay_id, void *veri)
{
    if (taban == WIFI_EVENT && olay_id == WIFI_EVENT_STA_START)
    {
        esp_wifi_connect();
    }
    else if (taban == WIFI_EVENT && olay_id == WIFI_EVENT_STA_DISCONNECTED)
    {
        wifi_event_sta_disconnected_t *bilgi = (wifi_event_sta_disconnected_t *)veri;

        xEventGroupClearBits(olaylar, BAGLANDI_BIT);
        strcpy(ip_metni, "-");

        printf("Baglanti yok (neden kodu: %d). Tekrar denenecek.\n", bilgi->reason);
        neden_ipucu(bilgi->reason);

        // Bu bekleme olay görevini kısa süre meşgul eder, bu proje için sorun değil
        vTaskDelay(pdMS_TO_TICKS(YENIDEN_DENEME_MS));
        esp_wifi_connect();
    }
    else if (taban == IP_EVENT && olay_id == IP_EVENT_STA_GOT_IP)
    {
        ip_event_got_ip_t *bilgi = (ip_event_got_ip_t *)veri;

        snprintf(ip_metni, sizeof(ip_metni), IPSTR, IP2STR(&bilgi->ip_info.ip));
        xEventGroupSetBits(olaylar, BAGLANDI_BIT);

        printf("Baglandi. IP adresi: %s\n", ip_metni);
    }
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
}


static void wifi_baslat(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t baslangic_ayar = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&baslangic_ayar));

    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &olay_isleyici, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &olay_isleyici, NULL, NULL));

    wifi_config_t wifi_ayar =
    {
        .sta =
        {
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
            .pmf_cfg = {.capable = true, .required = false},
        },
    };
    strncpy((char *)wifi_ayar.sta.ssid, WIFI_SSID, sizeof(wifi_ayar.sta.ssid) - 1);
    strncpy((char *)wifi_ayar.sta.password, WIFI_SIFRE, sizeof(wifi_ayar.sta.password) - 1);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_ayar));
    ESP_ERROR_CHECK(esp_wifi_start());
}


void app_main(void)
{
    olaylar = xEventGroupCreate();

    nvs_kur();
    wifi_baslat();

    printf("\nWi-Fi baslatildi, %s agina baglaniliyor...\n", WIFI_SSID);

    EventBits_t bitler = xEventGroupWaitBits(olaylar, BAGLANDI_BIT, pdFALSE, pdTRUE,
                                             pdMS_TO_TICKS(ILK_BEKLEME_MS));

    if (!(bitler & BAGLANDI_BIT))
    {
        printf("%d saniyede baglanilamadi, denemeye devam ediliyor.\n", ILK_BEKLEME_MS / 1000);
    }

    while (1)
    {
        if (xEventGroupGetBits(olaylar) & BAGLANDI_BIT)
        {
            wifi_ap_record_t ag;

            if (esp_wifi_sta_get_ap_info(&ag) == ESP_OK)
            {
                printf("Bagli: %s   IP: %s   Sinyal: %d dBm\n", (char *)ag.ssid, ip_metni, ag.rssi);
            }
        }
        else
        {
            printf("Baglanti bekleniyor...\n");
        }

        vTaskDelay(pdMS_TO_TICKS(RAPOR_MS));
    }
}