#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/ledc.h"

#define BUZZER_PIN    25
#define DUTY_YARIM    512       // 10 bit için %50

// Nota frekansları (Hz)
#define DO    262
#define RE    294
#define MI    330
#define FA    349
#define SOL   392
#define LA    440


typedef struct
{
    int frekans;
    int sure_ms;
} nota_t;


// "Twinkle Twinkle" ezgisinin ilk bölümü
static const nota_t melodi[] =
{
    {DO, 400},  {DO, 400},  {SOL, 400}, {SOL, 400},
    {LA, 400},  {LA, 400},  {SOL, 800},
    {FA, 400},  {FA, 400},  {MI, 400},  {MI, 400},
    {RE, 400},  {RE, 400},  {DO, 800},
};


// Buzzer için PWM'i kurar
static void buzzer_kur(void)
{
    ledc_timer_config_t timer_ayar =
    {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .freq_hz = DO,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_ayar));

    ledc_channel_config_t kanal_ayar =
    {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .gpio_num = BUZZER_PIN,
        .duty = 0,                  // başlangıçta sessiz
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&kanal_ayar));
}


// Sesi açar (512) veya kapatır (0)
static void ses_ayarla(int duty)
{
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0));
}


// Tek bir notayı çalar
static void nota_cal(nota_t nota)
{
    ESP_ERROR_CHECK(ledc_set_freq(LEDC_LOW_SPEED_MODE, LEDC_TIMER_0, nota.frekans));
    ses_ayarla(DUTY_YARIM);
    vTaskDelay(pdMS_TO_TICKS(nota.sure_ms));

    // Notalar birbirine karışmasın diye kısa sessizlik
    ses_ayarla(0);
    vTaskDelay(pdMS_TO_TICKS(50));
}


void app_main(void)
{
    buzzer_kur();

    int nota_sayisi = sizeof(melodi) / sizeof(melodi[0]);

    while (1)
    {
        for (int i = 0; i < nota_sayisi; i++)
        {
            nota_cal(melodi[i]);
        }

        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}