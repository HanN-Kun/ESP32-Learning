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
#include "esp_http_server.h"
#include "nvs_flash.h"
#include "wifi_bilgi.h"

#define LED_PIN             GPIO_NUM_26
#define SDA_PIN             21
#define SCL_PIN             22
#define SURE_MS             100

#define BAGLANDI_BIT        (1 << 0)
#define YENIDEN_DENEME_MS   2000

static EventGroupHandle_t olaylar;
static char ip_metni[16] = "-";

// Son ölçüm ve LED durumu (sensör görevi yazar, sunucu okur)
static volatile float son_sicaklik = 0;
static volatile float son_basinc = 0;
static volatile bool olcum_gecerli = false;
static volatile bool led_durumu = false;

static i2c_master_bus_handle_t hat;
static i2c_master_dev_handle_t bme;
static bool bme_var = false;

// BME280 kalibrasyon sayıları
static uint16_t T1, P1;
static int16_t T2, T3, P2, P3, P4, P5, P6, P7, P8, P9;


/* ---------------- Web sayfası ---------------- */

static const char SAYFA[] =
"<!DOCTYPE html><html lang='tr'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>ESP32 Istasyon</title>"
"<style>"
"body{font-family:sans-serif;max-width:420px;margin:2rem auto;padding:0 1rem;text-align:center}"
".kutu{border:1px solid #ccc;border-radius:12px;padding:1rem;margin:1rem 0}"
".sayi{font-size:2.2rem;font-weight:bold}"
"button{font-size:1.1rem;padding:.7rem 1.5rem;border-radius:8px;border:0;background:#2563eb;color:#fff}"
"</style></head><body>"
"<h1>ESP32 Istasyon</h1>"
"<div class='kutu'>Sicaklik<div class='sayi' id='s'>--</div></div>"
"<div class='kutu'>Basinc<div class='sayi' id='b'>--</div></div>"
"<div class='kutu'>LED: <b id='l'>--</b><br><br>"
"<button onclick='degistir()'>Ac / Kapat</button></div>"
"<script>"
"let led=0;"
"async function yenile(){"
"try{"
"const r=await fetch('/veri');"
"const v=await r.json();"
"document.getElementById('s').textContent=v.gecerli?v.sicaklik.toFixed(1)+' C':'okunamadi';"
"document.getElementById('b').textContent=v.gecerli?v.basinc.toFixed(1)+' hPa':'okunamadi';"
"led=v.led;"
"document.getElementById('l').textContent=led?'ACIK':'KAPALI';"
"}catch(e){document.getElementById('s').textContent='baglanti yok';}"
"}"
"async function degistir(){"
"await fetch('/led?durum='+(led?0:1));"
"yenile();"
"}"
"yenile();"
"setInterval(yenile,2000);"
"</script></body></html>";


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


static bool bme_olc(float *sicaklik, float *basinc_hpa)
{
    if (i2c_yaz(0xF4, 0x25) != ESP_OK)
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


// Saniyede bir ölçer, sonucu paylaşılan değişkenlere yazar
static void sensor_gorevi(void *arg)
{
    while (1)
    {
        float sicaklik = 0;
        float basinc = 0;

        if (bme_olc(&sicaklik, &basinc))
        {
            son_sicaklik = sicaklik;
            son_basinc = basinc;
            olcum_gecerli = true;
        }
        else
        {
            olcum_gecerli = false;
        }

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}


/* ---------------- Web sunucusu ---------------- */

// "/" adresi: sayfayı gönderir
static esp_err_t anasayfa_isleyici(httpd_req_t *istek)
{
    httpd_resp_set_type(istek, "text/html; charset=utf-8");
    return httpd_resp_send(istek, SAYFA, HTTPD_RESP_USE_STRLEN);
}


// "/veri" adresi: ölçümleri JSON olarak verir
static esp_err_t veri_isleyici(httpd_req_t *istek)
{
    char json[128];

    snprintf(json, sizeof(json),
             "{\"gecerli\":%s,\"sicaklik\":%.2f,\"basinc\":%.2f,\"led\":%d}",
             olcum_gecerli ? "true" : "false",
             (double)son_sicaklik,
             (double)son_basinc,
             led_durumu ? 1 : 0);

    httpd_resp_set_type(istek, "application/json");
    return httpd_resp_send(istek, json, HTTPD_RESP_USE_STRLEN);
}


// "/led?durum=1" ya da "/led?durum=0": LED'i açar ya da kapatır
static esp_err_t led_isleyici(httpd_req_t *istek)
{
    char sorgu[32];
    char deger[8];

    if (httpd_req_get_url_query_str(istek, sorgu, sizeof(sorgu)) == ESP_OK &&
        httpd_query_key_value(sorgu, "durum", deger, sizeof(deger)) == ESP_OK)
    {
        led_durumu = (deger[0] == '1');
        gpio_set_level(LED_PIN, led_durumu);

        return httpd_resp_send(istek, "OK", HTTPD_RESP_USE_STRLEN);
    }

    httpd_resp_send_err(istek, HTTPD_400_BAD_REQUEST, "durum=0 ya da durum=1 gerekli");
    return ESP_FAIL;
}


static void sunucu_baslat(void)
{
    httpd_config_t ayar = HTTPD_DEFAULT_CONFIG();
    ayar.stack_size = 6144;             // float yazdırma için biraz fazladan
    ayar.lru_purge_enable = true;       // tarayıcı çok bağlantı açarsa eskisini kapat

    httpd_handle_t sunucu = NULL;
    ESP_ERROR_CHECK(httpd_start(&sunucu, &ayar));

    httpd_uri_t anasayfa = {.uri = "/", .method = HTTP_GET, .handler = anasayfa_isleyici, .user_ctx = NULL};
    httpd_uri_t veri = {.uri = "/veri", .method = HTTP_GET, .handler = veri_isleyici, .user_ctx = NULL};
    httpd_uri_t led = {.uri = "/led", .method = HTTP_GET, .handler = led_isleyici, .user_ctx = NULL};

    ESP_ERROR_CHECK(httpd_register_uri_handler(sunucu, &anasayfa));
    ESP_ERROR_CHECK(httpd_register_uri_handler(sunucu, &veri));
    ESP_ERROR_CHECK(httpd_register_uri_handler(sunucu, &led));
}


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


void app_main(void)
{
    olaylar = xEventGroupCreate();

    gpio_config_t led_ayar =
    {
        .pin_bit_mask = 1ULL << LED_PIN,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&led_ayar));

    bme_var = bme_baslat();
    printf("\nBME280: %s\n", bme_var ? "bulundu" : "YOK (sayfada okunamadi gorunecek)");

    if (bme_var)
    {
        xTaskCreate(sensor_gorevi, "sensor", 4096, NULL, 5, NULL);
    }

    nvs_kur();
    wifi_baslat();

    printf("Wi-Fi baslatildi, %s agina baglaniliyor...\n", WIFI_SSID);

    // IP gelmeden sunucuyu açmanın anlamı yok
    xEventGroupWaitBits(olaylar, BAGLANDI_BIT, pdFALSE, pdTRUE, portMAX_DELAY);

    sunucu_baslat();
    printf("Web sunucusu hazir. Tarayicidan gir: http://%s/\n", ip_metni);
}