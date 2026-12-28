#include <stdio.h>
#include <string.h>
#include "esp_system.h"
#include "esp_log.h"
#include "esp_wifi.h"
// #include "tcpip_adapter.h"
#include "esp_event_loop.h"
#include "esp_console.h"
#include "argtable3/argtable3.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "linenoise/linenoise.h"


static const char * const TAG = "E82_WIFI";

static const char * const wifiEventNames[] =
{
    "WIFI_READY",               /**< WiFi ready */
    "SCAN_DONE",                /**< finish scanning AP */
    "STA_START",                /**< station start */
    "STA_STOP",                 /**< station stop */
    "STA_CONNECTED",            /**< station connected to AP */
    "STA_DISCONNECTED",         /**< station disconnected from AP */
    "STA_AUTHMODE_CHANGE",      /**< the auth mode of AP connected by station changed */
    "STA_BSS_RSSI_LOW",         /**< AP's RSSI crossed configured threshold */
    "STA_WPS_ER_SUCCESS",       /**< station wps succeeds in enrollee mode */
    "STA_WPS_ER_FAILED",        /**< station wps fails in enrollee mode */
    "STA_WPS_ER_TIMEOUT",       /**< station wps timeout in enrollee mode */
    "STA_WPS_ER_PIN",           /**< station wps pin code in enrollee mode */
    "AP_START",                 /**< soft-AP start */
    "AP_STOP",                  /**< soft-AP stop */
    "AP_STACONNECTED",          /**< a station connected to soft-AP */
    "AP_STADISCONNECTED",       /**< a station disconnected from soft-AP */
    "AP_PROBEREQRECVED"         /**< Receive probe request packet in soft-AP interface */
}; //see wifi_event_t

static const char * const ipEventNames[] =
{
    "STA_GOT_IP",               /*!< ESP32 station got IP from connected AP */
    "STA_LOST_IP",              /*!< ESP32 station lost IP and the IP is reset to 0 */
    "AP_STAIPASSIGNED",         /*!< ESP32 soft-AP assign an IP to a connected station */
    "GOT_IP6",                  /*!< ESP32 station or ap or ethernet interface v6IP addr is preferred */
    "ETH_GOT_IP"                /*!< ESP32 ethernet got IP from connected AP */
}; //see ip_event_t


// static EventGroupHandle_t wifiIpEvents;
static uint8_t connected;
static uint8_t stations;
static uint32_t ipAddr;

// event_id: wifi_event_t
static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    // xEventGroupSetBits(wifiIpEvents, (1u << event_id));
    ESP_LOGI(TAG, "%s", wifiEventNames[event_id]);

    switch (event_id)
    {
    case WIFI_EVENT_STA_CONNECTED:
        connected = 1;
        break;

    case WIFI_EVENT_STA_DISCONNECTED:
    {
        wifi_event_sta_disconnected_t *event = (wifi_event_sta_disconnected_t *)event_data;
        ESP_LOGI(TAG, "station disconnect, reason %d", event->reason);
        connected = 0;
        ipAddr = 0;
        esp_wifi_connect(); //try to reconnect
        break;
    }

    case WIFI_EVENT_AP_STACONNECTED:
    {
        wifi_event_ap_staconnected_t* event = (wifi_event_ap_staconnected_t*) event_data;
        ESP_LOGI(TAG, "station "MACSTR" join, AID=%d",
                 MAC2STR(event->mac), event->aid);
        stations = 1;
        break;
    }

    case WIFI_EVENT_AP_STADISCONNECTED:
    {
        wifi_event_ap_stadisconnected_t* event = (wifi_event_ap_stadisconnected_t*) event_data;
        ESP_LOGI(TAG, "station "MACSTR" leave, AID=%d",
                 MAC2STR(event->mac), event->aid);
        stations = 0;
        break;
    }

    default:
        break;
    }
}


// event_id: ip_event_t
static void ip_event_handler(void *arg, esp_event_base_t event_base,
                             int32_t event_id, void *event_data)
{
    // xEventGroupSetBits(wifiIpEvents, (1u << (event_id + 24)));
    ESP_LOGI(TAG, "%s", ipEventNames[event_id]);

    if (event_id == IP_EVENT_STA_GOT_IP)
    {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "got ip:%s",
                 ip4addr_ntoa(&event->ip_info.ip));
        ipAddr = event->ip_info.ip.addr;
    }
}


void e82_wifi_init(void)
{
    /* Create default event loop needed by the
     * main app and the provisioning service */
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    /* Initialize Wi-Fi including netif with default config */
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    // wifiIpEvents = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &ip_event_handler, NULL));

    //
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    // ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_NULL));
    // ESP_ERROR_CHECK(esp_wifi_start());
}


int e82_wifi_connect(const char *ssid, const char *password)
{
    wifi_config_t config = { 0 };
    if (!password) password = "";
    esp_wifi_set_mode(WIFI_MODE_STA);
    strncpy((char *)config.sta.ssid, ssid, strlen(ssid));
    strncpy((char *)config.sta.password, password, strlen(password));
    esp_wifi_set_config(ESP_IF_WIFI_STA, &config);
    esp_wifi_start();
    return (int)esp_wifi_connect();
}


void e82_wifi_disconnect(void)
{
    esp_wifi_disconnect();
    esp_wifi_stop();
    ipAddr = 0;
}


int e82_wifi_is_connected(void)
{
    return connected;
}

uint32_t e82_wifi_has_ip(void)
{
    return ipAddr;
}


int e82_wifi_startap(const char * ssid, const char * password)
{
    wifi_config_t config = { 0 };
    if (!password) password = "";
    esp_wifi_set_mode(WIFI_MODE_AP);
    strncpy((char *)config.ap.ssid, ssid, strlen(ssid));
    strncpy((char *)config.ap.password, password, strlen(password));
    config.ap.ssid_len = strlen(ssid);
    config.ap.max_connection = 1;
    config.ap.authmode = WIFI_AUTH_OPEN;
    if (strlen(password) >= 8) //minimal password length is 8 chars
    {
        config.ap.authmode = WIFI_AUTH_WPA_WPA2_PSK;
    }
    esp_wifi_set_config(ESP_IF_WIFI_AP, &config);
    return (int)esp_wifi_start();
}


void e82_wifi_stopap(void)
{
    esp_wifi_stop();
    ipAddr = 0;
}


uint32_t e82_wifi_num_stations(void)
{
    return stations;
}



/** Arguments used by 'connect' function */
static struct
{
    struct arg_str *ssid;
    struct arg_str *password;
    struct arg_end *end;
} connect_cli_args;

static int connect(int argc, char **argv)
{
    int nerrors = arg_parse(argc, argv, (void **)&connect_cli_args);
    if (nerrors != 0)
    {
        arg_print_errors(stderr, connect_cli_args.end, argv[0]);
        return 1;
    }

    //clear all bits before new usage
    // xEventGroupClearBits(wifiIpEvents, ~0uL);

    //start connect
    e82_wifi_connect(connect_cli_args.ssid->sval[0], connect_cli_args.password->sval[0]);

    //hack because of cli problems
    linenoiseSetDumbMode(1);
    return 0;
}

static int disconnect(int argc, char **argv)
{
    e82_wifi_disconnect();

    //hack because of cli problems
    linenoiseSetDumbMode(1);
    return 0;
}


static int startap(int argc, char **argv)
{
    int nerrors = arg_parse(argc, argv, (void **)&connect_cli_args);
    if (nerrors != 0)
    {
        arg_print_errors(stderr, connect_cli_args.end, argv[0]);
        return 1;
    }

    //clear all bits before new usage
    // xEventGroupClearBits(wifiIpEvents, ~0uL);

    //start access point
    e82_wifi_startap(connect_cli_args.ssid->sval[0], connect_cli_args.password->sval[0]);

    //hack because of cli problems
    linenoiseSetDumbMode(1);
    return 0;
}

static int stopap(int argc, char **argv)
{
    e82_wifi_stopap();
    
    //hack because of cli problems
    linenoiseSetDumbMode(1);
    return 0;
}


static int get_ifconfig(int argc, char **argv)
{
    printf("wifi station:\n");
    {
        uint8_t mac[6] = { 0 };
        // esp_base_mac_addr_get(mac);
        esp_wifi_get_mac(ESP_IF_WIFI_STA, mac);
        // esp_efuse_mac_get_default(mac);
        printf("  mac    : %02X:%02X:%02X:%02X:%02X:%02X\n", MAC2STR(mac));
    }
    {
        tcpip_adapter_ip_info_t ipconfig = { 0 };
        char ip[40];
        tcpip_adapter_get_ip_info(TCPIP_ADAPTER_IF_STA, &ipconfig);
        printf("  ipaddr : %s\n", ipaddr_ntoa_r(&ipconfig.ip, ip, sizeof(ip)));
        printf("  netmask: %s\n", ipaddr_ntoa_r(&ipconfig.netmask, ip, sizeof(ip)));
        printf("  gateway: %s\n", ipaddr_ntoa_r(&ipconfig.gw, ip, sizeof(ip)));
    }
    {
        wifi_ap_record_t apInfo = {0};
        esp_wifi_sta_get_ap_info(&apInfo);
        printf("  ssid   : %.32s\n", (const char *)apInfo.ssid);
        printf(" bssid   : %02X:%02X:%02X:%02X:%02X:%02X\n", MAC2STR(apInfo.bssid));
        printf("  rssi   : %d\n", apInfo.rssi);
    }
    return 0;
}



void e82_wifi_register_cli(void)
{
    // connect
    {
        connect_cli_args.ssid = arg_str1(NULL, NULL, "<SSID>", "SSID of Network");
        connect_cli_args.password = arg_str0(NULL, NULL, "<PASS>", "Password");
        connect_cli_args.end = arg_end(2);
        const esp_console_cmd_t cmd = {
            .command = "connect",
            .help = "Connect to WiFi",
            .hint = NULL,
            .func = &connect,
            .argtable = &connect_cli_args};
        ESP_ERROR_CHECK(esp_console_cmd_register(&cmd));
    }
    // disconnect
    {
        const esp_console_cmd_t cmd = {
            .command = "disconnect",
            .help = "Disconnect from WiFi",
            .hint = NULL,
            .func = &disconnect,
        };
        ESP_ERROR_CHECK(esp_console_cmd_register(&cmd));
    }
    // startap
    {
        // connect_cli_args.ssid = arg_str1(NULL, NULL, "<SSID>", "SSID of Network");
        // connect_cli_args.password = arg_str0(NULL, NULL, "<PASS>", "Password");
        // connect_cli_args.end = arg_end(2);
        const esp_console_cmd_t cmd = {
            .command = "startap",
            .help = "Start access point",
            .hint = NULL,
            .func = &startap,
            .argtable = &connect_cli_args};
        ESP_ERROR_CHECK(esp_console_cmd_register(&cmd));
    }
    // stopap
    {
        const esp_console_cmd_t cmd = {
            .command = "stopap",
            .help = "Stop access point",
            .hint = NULL,
            .func = &stopap,
        };
        ESP_ERROR_CHECK(esp_console_cmd_register(&cmd));
    }
    // ifconfig
    {
        const esp_console_cmd_t cmd = {
            .command = "ifconfig",
            .help = "Get IP cofiguration",
            .hint = NULL,
            .func = &get_ifconfig,
        };
        ESP_ERROR_CHECK(esp_console_cmd_register(&cmd));
    }
}
