#include <string.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "driver/gpio.h"

#define LED_PIN       GPIO_NUM_26
#define PC_UART       UART_NUM_0
#define TEST_UART     UART_NUM_2
#define TEST_TX       17
#define TEST_RX       16
#define TAMPON        256
#define KOMUT_BOYU    32

static bool led_durumu = false;


// Bilgisayara metin gönderir
static void yaz(const char *metin)
{
    uart_write_bytes(PC_UART, metin, strlen(metin));
}


static void led_kur(void)
{
    gpio_config_t led_ayar =
    {
        .pin_bit_mask = 1ULL << LED_PIN,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&led_ayar));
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

    // Bilgisayar hattı
    ESP_ERROR_CHECK(uart_driver_install(PC_UART, TAMPON, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(PC_UART, &uart_ayar));

    // Loopback hattı
    ESP_ERROR_CHECK(uart_driver_install(TEST_UART, TAMPON, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(TEST_UART, &uart_ayar));
    ESP_ERROR_CHECK(uart_set_pin(TEST_UART, TEST_TX, TEST_RX,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
}


// UART2'den gönderip geri okur
static void loopback_testi(void)
{
    const char *mesaj = "MERHABA";
    int uzunluk = strlen(mesaj);
    char gelen[16] = {0};

    uart_flush_input(TEST_UART);
    uart_write_bytes(TEST_UART, mesaj, uzunluk);

    int okunan = uart_read_bytes(TEST_UART, gelen, uzunluk, pdMS_TO_TICKS(100));

    if (okunan == uzunluk && memcmp(gelen, mesaj, uzunluk) == 0)
    {
        yaz("Loopback BASARILI\r\n");
    }
    else
    {
        yaz("Loopback BASARISIZ (jumper takili mi?)\r\n");
    }
}


static void komut_isle(const char *komut)
{
    if (strcmp(komut, "ac") == 0)
    {
        led_durumu = true;
        gpio_set_level(LED_PIN, 1);
        yaz("LED acildi\r\n");
    }
    else if (strcmp(komut, "kapat") == 0)
    {
        led_durumu = false;
        gpio_set_level(LED_PIN, 0);
        yaz("LED kapandi\r\n");
    }
    else if (strcmp(komut, "durum") == 0)
    {
        yaz(led_durumu ? "LED: ACIK\r\n" : "LED: KAPALI\r\n");
    }
    else if (strcmp(komut, "test") == 0)
    {
        loopback_testi();
    }
    else
    {
        yaz("Komutlar: ac, kapat, durum, test\r\n");
    }
}


void app_main(void)
{
    led_kur();
    uart_kur();

    char komut[KOMUT_BOYU];
    int uzunluk = 0;

    yaz("\r\nHazir. Komut yaz ve Enter'a bas.\r\n");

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
                yaz("\r\n");
                komut_isle(komut);
                uzunluk = 0;
            }
        }
        else if (uzunluk < KOMUT_BOYU - 1)
        {
            komut[uzunluk++] = harf;
            uart_write_bytes(PC_UART, &harf, 1);     // yazdığını ekranda göster
        }
    }
}