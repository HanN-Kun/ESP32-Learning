#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/ledc.h"
#include "driver/touch_sens.h"
#include "nvs_flash.h"
#include "nvs.h"

#define LED_PIN           26
#define DUTY_MAX          1023          // 10 bit çözünürlük
#define PARLAKLIK_MAX     10
#define MOD_SAYISI        3
#define SECENEK_SAYISI    2
#define DONGU_MS          50
#define KAYIT_BEKLEME     60            // 60 x 50 ms = 3 saniye

#define TUS_SAYISI        3
#define TUS_SEC           0
#define TUS_ARTIR         1
#define TUS_AZALT         2

// Tuş sırasına göre touch kanalları: T0 = GPIO4, T9 = GPIO32, T8 = GPIO33
static const int TUS_KANALLARI[TUS_SAYISI] = {0, 9, 8};

static const char *MOD_ADLARI[MOD_SAYISI] = {"SABIT", "YAVAS", "HIZLI"};

static touch_sensor_handle_t sensor;
static touch_channel_handle_t kanal[TUS_SAYISI];
static uint32_t esik[TUS_SAYISI];

static nvs_handle_t depo;

// Ayarlar
static int32_t parlaklik = 5;
static int32_t mod = 0;
static int secili = 0;                  // 0 = parlaklık, 1 = mod


/* ---------------- PWM ---------------- */

static void pwm_kur(void)
{
    ledc_timer_config_t timer_ayar =
    {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .freq_hz = 5000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_ayar));

    ledc_channel_config_t kanal_ayar =
    {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .gpio_num = LED_PIN,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&kanal_ayar));
}


static void duty_ayarla(int duty)
{
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0));
}


// Parlaklık ve moda göre LED'i günceller
static void led_guncelle(uint32_t adim)
{
    int duty = parlaklik * DUTY_MAX / PARLAKLIK_MAX;

    // Yarım periyot kaç döngü sürecek: YAVAS 500 ms, HIZLI 150 ms
    int yari = (mod == 1) ? 10 : 3;

    if (mod != 0 && ((adim / yari) % 2) == 1)
    {
        duty = 0;
    }

    duty_ayarla(duty);
}


/* ---------------- Touch ---------------- */

static void touch_kur(void)
{
    touch_sensor_sample_config_t ornek_ayar[] =
    {
        TOUCH_SENSOR_V1_DEFAULT_SAMPLE_CONFIG(5.0, TOUCH_VOLT_LIM_L_0V5, TOUCH_VOLT_LIM_H_1V7),
    };
    touch_sensor_config_t sensor_ayar = TOUCH_SENSOR_DEFAULT_BASIC_CONFIG(1, ornek_ayar);
    ESP_ERROR_CHECK(touch_sensor_new_controller(&sensor_ayar, &sensor));

    // Her tuş için bir kanal
    for (int i = 0; i < TUS_SAYISI; i++)
    {
        touch_channel_config_t kanal_ayar =
        {
            .abs_active_thresh = {1000},
            .charge_speed = TOUCH_CHARGE_SPEED_7,
            .init_charge_volt = TOUCH_INIT_CHARGE_VOLT_DEFAULT,
            .group = TOUCH_CHAN_TRIG_GROUP_BOTH,
        };
        ESP_ERROR_CHECK(touch_sensor_new_channel(sensor, TUS_KANALLARI[i], &kanal_ayar, &kanal[i]));
    }

    touch_sensor_filter_config_t filtre_ayar = TOUCH_SENSOR_DEFAULT_FILTER_CONFIG();
    ESP_ERROR_CHECK(touch_sensor_config_filter(sensor, &filtre_ayar));

    ESP_ERROR_CHECK(touch_sensor_enable(sensor));

    // İlk okumalar otursun
    for (int i = 0; i < 3; i++)
    {
        ESP_ERROR_CHECK(touch_sensor_trigger_oneshot_scanning(sensor, 2000));
    }
}


static uint32_t touch_oku(int tus)
{
    uint32_t deger[1] = {0};
    ESP_ERROR_CHECK(touch_channel_read_data(kanal[tus], TOUCH_CHAN_DATA_TYPE_SMOOTH, deger));

    return deger[0];
}


// Açılıştaki boşta değerin %80'ini eşik yapar (hiçbir tuşa dokunma)
static void esikleri_olc(void)
{
    for (int i = 0; i < TUS_SAYISI; i++)
    {
        esik[i] = touch_oku(i) * 80 / 100;
    }
}


/* ---------------- NVS ---------------- */

static void nvs_kur(void)
{
    esp_err_t sonuc = nvs_flash_init();

    if (sonuc == ESP_ERR_NVS_NO_FREE_PAGES || sonuc == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        sonuc = nvs_flash_init();
    }
    ESP_ERROR_CHECK(sonuc);

    ESP_ERROR_CHECK(nvs_open("panel", NVS_READWRITE, &depo));
}


static int32_t deger_oku(const char *anahtar, int32_t varsayilan)
{
    int32_t deger = varsayilan;
    esp_err_t sonuc = nvs_get_i32(depo, anahtar, &deger);

    if (sonuc != ESP_ERR_NVS_NOT_FOUND)
    {
        ESP_ERROR_CHECK(sonuc);
    }

    return deger;
}


static void ayarlari_yukle(void)
{
    parlaklik = deger_oku("parlaklik", 5);
    mod = deger_oku("mod", 0);

    // Bozuk kayıt olursa sınırlar içinde tut
    if (parlaklik < 0 || parlaklik > PARLAKLIK_MAX)
    {
        parlaklik = 5;
    }

    if (mod < 0 || mod >= MOD_SAYISI)
    {
        mod = 0;
    }
}


static void ayarlari_kaydet(void)
{
    ESP_ERROR_CHECK(nvs_set_i32(depo, "parlaklik", parlaklik));
    ESP_ERROR_CHECK(nvs_set_i32(depo, "mod", mod));
    ESP_ERROR_CHECK(nvs_commit(depo));
}


/* ---------------- Menü ---------------- */

static void menu_yaz(void)
{
    printf("\n--- AYARLAR ---\n");
    printf("%s Parlaklik : %ld / %d\n", secili == 0 ? ">" : " ", (long)parlaklik, PARLAKLIK_MAX);
    printf("%s Mod       : %s\n", secili == 1 ? ">" : " ", MOD_ADLARI[mod]);
    printf("(SEC: GPIO4   +: GPIO32   -: GPIO33)\n");
}


// Seçili ayarı yön kadar değiştirir (+1 ya da -1)
static void ayar_degistir(int yon)
{
    if (secili == 0)
    {
        parlaklik += yon;

        if (parlaklik < 0) parlaklik = 0;
        if (parlaklik > PARLAKLIK_MAX) parlaklik = PARLAKLIK_MAX;
    }
    else
    {
        mod += yon;

        if (mod < 0) mod = 0;
        if (mod > MOD_SAYISI - 1) mod = MOD_SAYISI - 1;
    }
}


void app_main(void)
{
    pwm_kur();
    nvs_kur();
    ayarlari_yukle();

    touch_kur();
    esikleri_olc();
    ESP_ERROR_CHECK(touch_sensor_start_continuous_scanning(sensor));

    printf("\nKayitli ayarlar yuklendi.\n");
    menu_yaz();

    bool onceki[TUS_SAYISI] = {false};
    bool degisti = false;
    int bekleme = 0;
    uint32_t adim = 0;

    while (1)
    {
        for (int i = 0; i < TUS_SAYISI; i++)
        {
            bool dokunma = touch_oku(i) < esik[i];

            // Yalnızca dokunmanın başladığı anı yakala
            if (dokunma && !onceki[i])
            {
                if (i == TUS_SEC)
                {
                    secili = (secili + 1) % SECENEK_SAYISI;
                }
                else if (i == TUS_ARTIR)
                {
                    ayar_degistir(+1);
                }
                else
                {
                    ayar_degistir(-1);
                }

                degisti = true;
                bekleme = 0;
                menu_yaz();
            }

            onceki[i] = dokunma;
        }

        // Son dokunuştan 3 saniye sonra flash'a yaz
        if (degisti && ++bekleme >= KAYIT_BEKLEME)
        {
            ayarlari_kaydet();
            degisti = false;
            printf("Ayarlar kaydedildi.\n");
        }

        led_guncelle(adim++);
        vTaskDelay(pdMS_TO_TICKS(DONGU_MS));
    }
}