#include <stdint.h>
// #include "esp_system.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "e82_nvs.h"
#include "e82_cli.h"
#include "e82_sys.h"
#include "e82_wifi.h"
#include "app_btn.h"
#include "app_led.h"

extern void app_task(void *);


unsigned int app_main_get_device_name(char buffer[24])
{
    uint8_t mac[6] = { 0 };
    esp_wifi_get_mac(ESP_IF_WIFI_STA, mac);
    return sprintf(buffer, "SMARTMETER-%02x%02x%02x", mac[3], mac[4], mac[5]);
}


static int __attribute__((unused)) put_null(int ch)
{
    return ch;
}


void app_main(void)
{
#if 1 // Enforce linkage of unwind.c
    extern void _Unwind_Dummy(void);
    _Unwind_Dummy();
#endif
    // Print some system information
    e82_sys_get_version();

    // Print info of active image partition
    {
        const esp_partition_t * const p = esp_ota_get_running_partition();
        ESP_LOGI("APP", "Executing form partition %s at 0x%x (%u kB)", p->label, p->address, p->size / 1024);
    }

    // Initialize networking stack
    esp_netif_init();

    // Initialize NVS
    e82_nvs_init();

    // Initialize WiFi
    e82_wifi_init();

    // Init input button
    app_btn_init();

    // Init LED driver
    app_led_init();
    app_led_set_pattern(APP_LED_START);

#if 0
    // Redirect Log as it would confilict with the CLI otherwise
    // putchar_like_t prevPutFct = 
    esp_log_set_putchar(&put_null);

    // Init CLI
    e82_cli_init();
    e82_sys_register_cli();
    e82_nvs_register_cli();
    e82_wifi_register_cli(); //connect(ssid, password); disconnect(); apstart(ssid, password); apstop()
    app_btn_register_cli();
    app_led_register_cli();
#endif

    //install RTOS task
    xTaskCreate(app_task, "app_task", 4*1024, NULL, 1, NULL);
}

