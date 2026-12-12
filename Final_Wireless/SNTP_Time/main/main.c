#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "nvs_flash.h"
#include "wifi_bilgi.h"

#define BAGLANDI_BIT        (1 << 0)
#define YENIDEN_DENEME_MS   2000
#define SNTP_BEKLEME_MS     15000
#define ZAMAN_SUNUCUSU      "pool.ntp.org"
#define ZAMAN_DILIMI        "TRT-3"             // Türkiye: UTC+3, yaz saati yok
#define GECERLI_ZAMAN       1700000000          // bu tarihten küçükse saat ayarlanmamış

static EventGroupHandle_t olaylar;
static char ip_metni[16] = "-";


/* ---------------- Wi-Fi (A1'deki kod) ---------------- */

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


/* ---------------- Saat ---------------- */

// Saat sunucudan her güncellendiğinde çağrılır
static void saat_guncellendi(struct timeval *tv)
{
    printf("Saat internetten guncellendi.\n");
}


static void zaman_dilimi_ayarla(void)
{
    setenv("TZ", ZAMAN_DILIMI, 1);
    tzset();
}


static void sntp_baslat(void)
{
    esp_sntp_config_t ayar = ESP_NETIF_SNTP_DEFAULT_CONFIG(ZAMAN_SUNUCUSU);
    ayar.sync_cb = saat_guncellendi;
    ESP_ERROR_CHECK(esp_netif_sntp_init(&ayar));

    printf("Zaman sunucusundan saat isteniyor (%s)...\n", ZAMAN_SUNUCUSU);

    if (esp_netif_sntp_sync_wait(pdMS_TO_TICKS(SNTP_BEKLEME_MS)) != ESP_OK)
    {
        printf("%d saniyede saat alinamadi, arka planda denenmeye devam ediliyor.\n",
               SNTP_BEKLEME_MS / 1000);
    }
}


static void saati_yaz(void)
{
    time_t simdi;
    time(&simdi);

    if (simdi < GECERLI_ZAMAN)
    {
        printf("Saat henuz ayarlanmadi...\n");
        return;
    }

    struct tm zaman;
    localtime_r(&simdi, &zaman);

    char metin[32];
    strftime(metin, sizeof(metin), "%Y-%m-%d %H:%M:%S", &zaman);

    printf("Yerel saat: %s   (Unix: %lld)\n", metin, (long long)simdi);
}


void app_main(void)
{
    olaylar = xEventGroupCreate();

    zaman_dilimi_ayarla();
    nvs_kur();
    wifi_baslat();

    printf("\nWi-Fi baslatildi, %s agina baglaniliyor...\n", WIFI_SSID);

    // Bağlanana kadar bekle, IP almadan saat istenemez
    xEventGroupWaitBits(olaylar, BAGLANDI_BIT, pdFALSE, pdTRUE, portMAX_DELAY);

    sntp_baslat();

    while (1)
    {
        saati_yaz();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}