//-----------------------------------------------------------------------------
/*!
   \file
   \brief MQTT: configuration (NVS, REST), connection to the broker, publishing.

   Configuration (NVS key "mqtt", JSON): host, port, user, password, prefix.
   An empty host disables MQTT. Changes by PUT /mqtt apply immediately (reconnect).

   Connection: the mongoose resolver is pointed to the DNS server from DHCP (instead of 8.8.8.8),
   so local host names work too. After a failed attempt or a connection loss, the next attempt
   follows after 2 s, doubled up to 60 s.
*/
//-----------------------------------------------------------------------------

/* -- Includes ------------------------------------------------------------ */
#include <stdint.h>
#include <string.h>
#include <memory> //unique_ptr
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/dns.h"
#include "lwip/ip_addr.h"
#include "nvs.h"
#include "e82_nvs.h"
#include "e82_wifi.h"
#include "app_main.h"
#include "app_version.h"
#include "app_sml.h"
#include "app_mqtt.h"
#include "printf/printf.h"


/* -- Defines ------------------------------------------------------------- */
#define APP_MQTT_NVS_KEY            "mqtt"
#define APP_MQTT_HOST_MAX           (63u)
#define APP_MQTT_STRING_MAX         (64u)       //user, password, prefix
#define APP_MQTT_BACKOFF_MIN_MS     (2u * 1000u)
#define APP_MQTT_BACKOFF_MAX_MS     (60u * 1000u)


/* -- Types --------------------------------------------------------------- */
typedef struct
{
    char host[APP_MQTT_HOST_MAX + 1];       //empty: MQTT disabled
    uint16_t port;
    char user[APP_MQTT_STRING_MAX + 1];
    char password[APP_MQTT_STRING_MAX + 1];
    char prefix[APP_MQTT_STRING_MAX + 1];   //empty: default prefix
} app_mqtt_config_t;


/* -- (Module) Global Variables ------------------------------------------- */
extern Mongoose::Manager mgooiManager; //app_task.cpp

static const char * const TAG = "MQTT";

static app_mqtt_config_t config;
static char defaultPrefix[24];          //smartmeter/<6 hex digits>
static char clientId[24];               //device name
static char topicStatus[APP_MQTT_STRING_MAX + 8];
static char topicState[APP_MQTT_STRING_MAX + 8];
static char topicInfo[APP_MQTT_STRING_MAX + 8];

static void on_state_change(void * arg, Mongoose::MqttClient::State_t state, int reason);
static Mongoose::MqttClient * client;
static bool started;
static uint32_t nextAttemptMs;
static uint32_t backoffMs = APP_MQTT_BACKOFF_MIN_MS;
static uint32_t lastInfoMs;
static int lastReason;                  //reason of the last connection loss / failed attempt (CONNACK code or -1)

static struct
{
    uint32_t connects;                  //successful connections
    uint32_t publishes;                 //messages sent
    uint32_t dropped;                   //messages dropped (not connected, send buffer full)
} stats;

static char dnsUrl[32];


/* -- Module Global Function Prototypes ----------------------------------- */


/* -- Implementation ------------------------------------------------------ */

static uint32_t now_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_RATE_MS);
}


static const char * prefix(void)
{
    return config.prefix[0] ? config.prefix : defaultPrefix;
}


static void update_topics(void)
{
    snprintf(topicStatus, sizeof(topicStatus), "%s/status", prefix());
    snprintf(topicState, sizeof(topicState), "%s/state", prefix());
    snprintf(topicInfo, sizeof(topicInfo), "%s/info", prefix());
}


static void copy_string(char * dst, size_t size, const char * src)
{
    dst[0] = 0;
    if (src)
    {
        strncpy(dst, src, size - 1);
        dst[size - 1] = 0;
    }
}


static void config_from_json(const CjsonPtr & json)
{
    memset(&config, 0, sizeof(config));
    config.port = APP_MQTT_DEFAULT_PORT;
    if (json)
    {
        copy_string(config.host, sizeof(config.host), json.getStringValue("host"));
        copy_string(config.user, sizeof(config.user), json.getStringValue("user"));
        copy_string(config.password, sizeof(config.password), json.getStringValue("password"));
        copy_string(config.prefix, sizeof(config.prefix), json.getStringValue("prefix"));
        if (json.isNumber("port")) config.port = (uint16_t)json.getIntegerValue("port");
    }
    update_topics();
}


static void config_store(void)
{
    CjsonObject json;
    if (config.host[0]) json.add("host", config.host);
    if (config.port != APP_MQTT_DEFAULT_PORT) json.add("port", (unsigned int)config.port);
    if (config.user[0]) json.add("user", config.user);
    if (config.password[0]) json.add("password", config.password);
    if (config.prefix[0]) json.add("prefix", config.prefix);
    CjsonPtrStr data = json.toDynamicString();
    nvs_set_str(e82nvs, APP_MQTT_NVS_KEY, data.cstr());
    nvs_commit(e82nvs);
}


void app_mqtt_init(void)
{
    char name[24];
    app_main_get_device_name(name); //SMARTMETER-xxxxxx
    copy_string(clientId, sizeof(clientId), name);
    const char * const suffix = strchr(name, '-');
    snprintf(defaultPrefix, sizeof(defaultPrefix), "smartmeter/%s", suffix ? (suffix + 1) : name);

    CjsonPtr json;
    size_t len;
    if (nvs_get_str(e82nvs, APP_MQTT_NVS_KEY, NULL, &len) == ESP_OK)
    {
        std::unique_ptr<char[]> buffer(new char[len]);
        nvs_get_str(e82nvs, APP_MQTT_NVS_KEY, buffer.get(), &len);
        json = CjsonPtr(buffer.get());
    }
    config_from_json(json);
}


bool app_mqtt_is_configured(void)
{
    return (config.host[0] != 0);
}


bool app_mqtt_is_connected(void)
{
    return client && client->isConnected();
}


static int publish(const char * topic, const char * message, bool retain)
{
    const int err = client ? client->publish(topic, message, retain) : -1;
    if (err == 0) ++stats.publishes;
    else ++stats.dropped;
    return err;
}


static void publish_info(void)
{
    CjsonObject json;
    char buffer[24];
    json.add("version", APP_VERSION_STRING);
    json.add("name", clientId);
    const uint32_t ip = e82_wifi_has_ip(); //network byte order
    snprintf_(buffer, sizeof(buffer), "%u.%u.%u.%u",
        (unsigned)(ip & 0xFF), (unsigned)((ip >> 8) & 0xFF), (unsigned)((ip >> 16) & 0xFF), (unsigned)(ip >> 24));
    json.add("ip", buffer);
    wifi_ap_record_t ap;
    memset(&ap, 0, sizeof(ap));
    esp_wifi_sta_get_ap_info(&ap);
    json.add("rssi", (int)ap.rssi);
    json.add("uptime_s", (unsigned int)(now_ms() / 1000u));
    json.add("heap_free", (unsigned int)esp_get_free_heap_size());
    const app_sml_stats_t * const sml = app_sml_get_stats();
    json.add("sml_frames_ok", (unsigned int)sml->framesOk);
    json.add("sml_frames_crc_error", (unsigned int)sml->framesCrcError);
    json.add("sml_frames_error", (unsigned int)sml->framesError);
    json.add("sml_frames_parse_error", (unsigned int)sml->framesParseError);
    const sml_meter_t * const meter = app_sml_get_meter(nullptr);
    if (meter && (meter->present & SML_METER_MANUFACTURER)) json.add("manufacturer", meter->manufacturer);
    if (meter && (meter->present & SML_METER_ID)) json.add("meter_id", meter->id);
    CjsonPtrStr data = json.toDynamicString();
    publish(topicInfo, data.cstr(), true);
    lastInfoMs = now_ms();
}


//called by app_sml for each valid frame
static void on_sml_frame(const uint8_t * frame, size_t len)
{
    (void)frame;
    (void)len;
    if (!app_mqtt_is_connected()) return; //not counted as dropped: without broker, there is nothing to send

    const sml_meter_t * const meter = app_sml_get_meter(nullptr);
    if (!meter || !app_sml_meter_is_current() || !(meter->present & SML_METER_VALUES)) return; //frame not parsed, or no values
    char message[512];
    app_sml_meter_json(meter, false, 0, message, sizeof(message));
    publish(topicState, message, false);
}


//called in the mongoose task
static void on_state_change(void * arg, Mongoose::MqttClient::State_t state, int reason)
{
    (void)arg;
    if (state == Mongoose::MqttClient::STATE_CONNECTED)
    {
        ESP_LOGI(TAG, "connected to %s:%u", config.host, (unsigned)config.port);
        ++stats.connects;
        backoffMs = APP_MQTT_BACKOFF_MIN_MS;
        publish(topicStatus, "online", true);
        publish_info();
    }
    else if (state == Mongoose::MqttClient::STATE_IDLE)
    {
        lastReason = reason;
        if (reason > 0)
        {
            ESP_LOGW(TAG, "connection refused by broker, code %d (%s)", reason,
                ((reason == 4) || (reason == 5)) ? "user/password" : "see MQTT 3.1.1 CONNACK");
        }
        else
        {
            ESP_LOGW(TAG, "connection lost/failed, retry in %u s", (unsigned)(backoffMs / 1000u));
        }
        nextAttemptMs = now_ms() + backoffMs;
        backoffMs = (backoffMs >= (APP_MQTT_BACKOFF_MAX_MS / 2)) ? APP_MQTT_BACKOFF_MAX_MS : (2u * backoffMs);
    }
}


//use the DNS server from DHCP for the mongoose resolver (default is 8.8.8.8, which doesn't know local names)
static void update_dns(void)
{
    const ip_addr_t * const dns = dns_getserver(0);
    if (!dns || ip_addr_isany(dns)) return;
    char url[sizeof(dnsUrl)];
    snprintf(url, sizeof(url), "udp://%s:53", ipaddr_ntoa(dns));
    if (strcmp(url, dnsUrl) != 0)
    {
        strcpy(dnsUrl, url);
        struct mg_mgr * const mgr = mgooiManager.mgr();
        mgr->dns4.url = dnsUrl;
        if (mgr->dns4.c) mgr->dns4.c->is_closing = 1; //reconnect to the new server with the next request
        ESP_LOGI(TAG, "DNS server %s", dnsUrl);
    }
}


static void try_connect(void)
{
    update_dns();
    char url[APP_MQTT_HOST_MAX + 24];
    snprintf(url, sizeof(url), "mqtt://%s:%u", config.host, (unsigned)config.port);
    ESP_LOGI(TAG, "connecting to %s", url);

    Mongoose::MqttClient::Options_t opts;
    memset(&opts, 0, sizeof(opts));
    opts.url = url;
    opts.clientId = clientId;
    opts.user = config.user;
    opts.password = config.password;
    opts.willTopic = topicStatus;
    opts.willMessage = "offline";
    opts.willRetain = true;
    opts.keepalive = APP_MQTT_KEEPALIVE_S;
    opts.connectTimeout = 10;
    if (client->connect(&opts) != 0)
    {
        on_state_change(nullptr, Mongoose::MqttClient::STATE_IDLE, -1); //schedule the next attempt
    }
}


//cyclic, in the mongoose task
static void app_mqtt_task(void * arg)
{
    (void)arg;
    if (!started) return;
    if (!app_mqtt_is_configured())
    {
        if (client->state() != Mongoose::MqttClient::STATE_IDLE) client->disconnect();
        return;
    }
    if (!e82_wifi_has_ip()) return; //an existing connection fails by itself (and is retried later)

    const uint32_t now = now_ms();
    if (client->state() == Mongoose::MqttClient::STATE_IDLE)
    {
        if ((int32_t)(now - nextAttemptMs) >= 0) try_connect();
    }
    else if (client->isConnected() && ((now - lastInfoMs) >= APP_MQTT_INFO_INTERVAL_MS))
    {
        publish_info();
    }
}


void app_mqtt_start(void)
{
    if (!client) client = new Mongoose::MqttClient(&mgooiManager, &on_state_change, nullptr);
    started = true;
    nextAttemptMs = now_ms();
    app_sml_set_frame_callback(&on_sml_frame);
    mgooiManager.setCyclicTimer(APP_MQTT_TASK_CYCLE_MS, &app_mqtt_task, nullptr);
}


//publish "offline" (the last will is not sent on a regular disconnect) and disconnect
static void disconnect(void)
{
    if (client && client->isConnected())
    {
        publish(topicStatus, "offline", true);
    }
    if (client) client->disconnect();
}


void app_mqtt_stop(void)
{
    mgooiManager.lock();
    disconnect();
    started = false;
    mgooiManager.unlock();
}


CjsonObject app_mqtt_get_status(void)
{
    CjsonObject json;
    const char * state = "disabled";
    if (app_mqtt_is_configured())
    {
        state = "idle";
        if (client && (client->state() == Mongoose::MqttClient::STATE_CONNECTING)) state = "connecting";
        if (client && client->isConnected()) state = "connected";
    }
    json.add("state", state);
    json.add("connects", (unsigned int)stats.connects);
    json.add("publishes", (unsigned int)stats.publishes);
    json.add("dropped", (unsigned int)stats.dropped);
    if (lastReason) json.add("last_error", lastReason);
    return json;
}


static CjsonObject config_to_json(void)
{
    CjsonObject json;
    json.add("host", config.host);
    json.add("port", (unsigned int)config.port);
    json.add("user", config.user);
    json.add("password_set", (bool)(config.password[0] != 0));
    json.add("prefix", prefix());
    json.add("status", app_mqtt_get_status());
    return json;
}


// GET /mqtt: configuration (without password) and status
static void _get_mqtt(void *arg, Mongoose::HttpServer::Request *request,
                      Mongoose::HttpServer::Response *response, const Mongoose::HttpServer::Route *route)
{
    response->replyJson(config_to_json());
}


static void reply_bad_request(Mongoose::HttpServer::Response * response, const char * reason)
{
    char header[128];
    snprintf(header, sizeof(header),
        MONGOOSE_OOI_HEADER_ACCESS_CONTROL_CORS
        "Content-Type: text/plain\r\n"
        "Content-Length: %u\r\n", (unsigned)strlen(reason));
    response->reply(400, header, reason, strlen(reason));
}


//a string, null (or missing). returns false for any other type, or if it is too long
static bool check_string(const cJSON * patch, const char * key, size_t max)
{
    const cJSON * const item = cJSON_GetObjectItemCaseSensitive(patch, key);
    if (!item || cJSON_IsNull(item)) return true;
    return cJSON_IsString(item) && (strlen(item->valuestring) <= max);
}


static bool is_valid_host(const char * host)
{
    for (const char * p = host; *p; ++p)
    {
        const char c = *p;
        if (!(((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z')) || ((c >= '0') && (c <= '9')) ||
              (c == '.') || (c == '-') || (c == '_')))
        {
            return false;
        }
    }
    return true;
}


static bool is_valid_prefix(const char * prefix)
{
    const size_t len = strlen(prefix);
    if (len == 0) return true; //default
    if ((prefix[0] == '/') || (prefix[len - 1] == '/')) return false;
    return (strpbrk(prefix, "+# ") == nullptr);
}


//returns nullptr if ok, otherwise the reason
static const char * check_mqtt_patch(const cJSON * patch)
{
    if (!check_string(patch, "host", APP_MQTT_HOST_MAX)) return "host must be a string (max. 63 characters) or null";
    if (!check_string(patch, "user", APP_MQTT_STRING_MAX)) return "user must be a string (max. 64 characters) or null";
    if (!check_string(patch, "password", APP_MQTT_STRING_MAX)) return "password must be a string (max. 64 characters) or null";
    if (!check_string(patch, "prefix", APP_MQTT_STRING_MAX)) return "prefix must be a string (max. 64 characters) or null";

    const cJSON * item = cJSON_GetObjectItemCaseSensitive(patch, "host");
    if (cJSON_IsString(item) && !is_valid_host(item->valuestring)) return "host must be a host name or an IPv4 address (without mqtt:// and port)";
    item = cJSON_GetObjectItemCaseSensitive(patch, "prefix");
    if (cJSON_IsString(item) && !is_valid_prefix(item->valuestring)) return "prefix must not contain +, #, spaces or start/end with /";
    item = cJSON_GetObjectItemCaseSensitive(patch, "port");
    if (item && !cJSON_IsNull(item))
    {
        if (!cJSON_IsNumber(item) || (item->valuedouble < 1) || (item->valuedouble > 65535) ||
            (item->valuedouble != (double)(int)item->valuedouble))
        {
            return "port must be an integer 1..65535 or null";
        }
    }
    return nullptr;
}


//apply a key of the patch: string sets it, null or "" clears it. missing: unchanged
static void apply_string(const cJSON * patch, const char * key, char * dst, size_t size)
{
    const cJSON * const item = cJSON_GetObjectItemCaseSensitive(patch, key);
    if (cJSON_IsString(item)) copy_string(dst, size, item->valuestring);
    else if (cJSON_IsNull(item)) dst[0] = 0;
}


// PUT /mqtt, e.g. curl -X PUT -d '{"host":"192.168.1.10","user":"smartmeter","password":"secret"}' http://<ip>/mqtt
//- each key is optional: missing keeps the stored value, a string sets it, null or "" resets it (host: MQTT off,
//  port: 1883, prefix: default)
//- applies immediately (reconnect); reply: like GET /mqtt
static void _put_mqtt(void *arg, Mongoose::HttpServer::Request *request,
                      Mongoose::HttpServer::Response *response, const Mongoose::HttpServer::Route *route)
{
    CjsonPtr patch((const char *)request->payload());
    if ((request->length() > 0) && !cJSON_IsObject(patch.json()))
    {
        reply_bad_request(response, "Body must be a JSON object");
        return;
    }
    if (patch)
    {
        const char * const error = check_mqtt_patch(patch.json());
        if (error)
        {
            reply_bad_request(response, error);
            return;
        }

        disconnect(); //with the old topic prefix
        apply_string(patch.json(), "host", config.host, sizeof(config.host));
        apply_string(patch.json(), "user", config.user, sizeof(config.user));
        apply_string(patch.json(), "password", config.password, sizeof(config.password));
        apply_string(patch.json(), "prefix", config.prefix, sizeof(config.prefix));
        const cJSON * const port = cJSON_GetObjectItemCaseSensitive(patch.json(), "port");
        if (cJSON_IsNumber(port)) config.port = (uint16_t)port->valueint;
        else if (cJSON_IsNull(port)) config.port = APP_MQTT_DEFAULT_PORT;
        update_topics();
        config_store();

        //connect immediately with the new configuration
        lastReason = 0;
        backoffMs = APP_MQTT_BACKOFF_MIN_MS;
        nextAttemptMs = now_ms();
        ESP_LOGI(TAG, "configuration changed; host=%s port=%u prefix=%s", config.host, (unsigned)config.port, prefix());
    }
    response->replyJson(config_to_json());
}


void app_mqtt_register_http(Mongoose::HttpServer * server)
{
    server->addHandler(Mongoose::HttpConnection::_GET_, "/mqtt", 0u, &_get_mqtt, nullptr);
    server->addHandler(Mongoose::HttpConnection::_PUT_, "/mqtt", 0u, &_put_mqtt, nullptr);
}
