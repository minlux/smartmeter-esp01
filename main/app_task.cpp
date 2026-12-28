//-----------------------------------------------------------------------------
/*!
   \file
   \brief Application task: start-up (button window, onboarding), WiFi, REST API.

   Start-up:
   - no WiFi credentials stored, or onboarding flag set: access point (onboarding) for 15 minutes, then restart
   - otherwise: connect to WiFi immediately. In parallel, the button (GPIO0) is evaluated for 20 s.
     If it is held for 5 s without interruption, the onboarding flag is set and the device restarts
     into onboarding mode (no switch from station to access point at runtime).
     WLAN and MQTT reconnect by themselves. As last resort, the device restarts, if there is no
     connection for 30 min (no IP address, or MQTT configured but not connected).
*/
//-----------------------------------------------------------------------------

/* -- Includes ------------------------------------------------------------ */
#include <stdint.h>
#include <memory> //unique_ptr
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "e82_wifi.h"
#include "mongoose_ooi.h"
#include "app_led.h"
#include "app_main.h"
#include "app_version.h"
#include "app_btn.h"
#include "app_sysinfo.h"
#include "ota.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "e82_nvs.h"
#include "app_sml.h"
#include "app_mqtt.h"
#include "cJSON_Utils.h"


/* -- Defines ------------------------------------------------------------- */
#define APP_BUTTON_WINDOW_MS        (20u * 1000u)       //button is evaluated during the first 20 s after start-up
#define APP_BUTTON_HOLD_MS          (5u * 1000u)        //button must be held for 5 s (without interruption) to start onboarding
#define APP_BUTTON_POLL_MS          (100u)
#define APP_ONBOARDING_TIMEOUT_MS   (15u * 60u * 1000u) //access point is closed after 15 minutes (restart)
#define APP_SML_TIMEOUT_MS          (10u * 1000u)       //LED: no valid SML frame for 10 s
#define APP_OFFLINE_RESTART_MS      (30u * 60u * 1000u) //restart, if there is no connection (WLAN, MQTT if configured) for 30 min
#define APP_NVS_KEY_CREDENTIALS     "credentials"
#define APP_NVS_KEY_ONBOARDING      "onboarding"        //u8: 1 = start into onboarding mode on next start-up


/* -- Types --------------------------------------------------------------- */


/* -- (Module) Global Variables ------------------------------------------- */
static const char * const TAG = "APP"; //log tag

Mongoose::Manager mgooiManager;
static Mongoose::HttpServer *httpServer;
static Mongoose::SseConnection * logStream; //connection to a client for server-sent-event communication
static bool operating; //normal operation (not onboarding): SML and MQTT are active
CjsonPtr credentials;


//generated from index.html in html folder, using the instructions in convert.txt
extern unsigned char __index_htmlz[];
extern unsigned int __index_htmlz_len;



/* -- Module Global Function Prototypes ----------------------------------- */
static void onboarding(void);
static void operation(void);


/* -- Implementation ------------------------------------------------------ */

extern "C" uint64_t mg_millis(void)
{
   return (uint64_t)portTICK_RATE_MS * xTaskGetTickCount();
}

extern "C" uint32_t app_time_1s(void)
{
   return (uint32_t)(xTaskGetTickCount() / configTICK_RATE_HZ);
}

static uint32_t app_time_ms(void)
{
   return (uint32_t)(xTaskGetTickCount() * portTICK_RATE_MS);
}


static void _get_root(void *arg, Mongoose::HttpServer::Request *request,
                         Mongoose::HttpServer::Response *response, const Mongoose::HttpServer::Route *route)
{
    char header[128];
    snprintf(header, sizeof(header),
        MONGOOSE_OOI_HEADER_ACCESS_CONTROL_CORS
        "Content-Encoding: deflate\r\n"
        "Content-Type: text/html\r\n"
        "Content-Length: %u\r\n"
        , __index_htmlz_len
    );
    response->reply(200, header, __index_htmlz, __index_htmlz_len);
}


static void _get_sysinfo(void *arg, Mongoose::HttpServer::Request *request,
                         Mongoose::HttpServer::Response *response, const Mongoose::HttpServer::Route *route)
{
    CjsonObject json = app_sysinfo_get(
        APP_SYSINFO_VERSION |
        APP_SYSINFO_NAME |
        APP_SYSINFO_CHIP |
        APP_SYSINFO_FLASH |
        APP_SYSINFO_HEAP |
        // APP_SYSINFO_TASKS |
        APP_SYSINFO_WIFI |
        (operating ? (APP_SYSINFO_SML | APP_SYSINFO_MQTT) : 0u) | //not active in onboarding mode
        0
    );
    response->replyJson(json);
}


// HTTP GET /reset
// Response 200, text/plain
static void _get_reset(void *arg, Mongoose::HttpServer::Request *request,
                       Mongoose::HttpServer::Response *response, const Mongoose::HttpServer::Route *route)
{
    (void)request;
    (void)route;
    // reply 200
    response->replyText("OK, Reset will take place soon...");

    app_mqtt_stop(); //publish "offline"

    // start timer to exectue the respective resets (in 500ms)
    mgooiManager.setOneshotTimer(500, [](void *arg) {
        esp_restart();
    }, nullptr);
}


static void _server_sent_events_setup(void * arg, Mongoose::HttpServer::Request * request,
   Mongoose::HttpServer::Response * response, const Mongoose::HttpServer::Route * route)
{
   Mongoose::SseConnection ** sse = (Mongoose::SseConnection **)arg;
   if (sse) //mandatory
   {
      if (*sse) delete *sse; //if there is already a connection to a client, close connection to this client
      //establish event stream
      *sse = Mongoose::SseConnection::open(response);
      return;
   }
   response->reply(500);
}



// reply a raw SML frame as hex string (text/plain), 404 if there is none
// e.g. curl -s http://<ip>/sml/raw | xxd -r -p > frame.bin
static void reply_frame_hex(Mongoose::HttpServer::Response * response, const uint8_t * frame, size_t len)
{
    if (len == 0)
    {
        response->reply(404, nullptr, "No SML frame received yet", 25);
        return;
    }
    std::unique_ptr<char[]> hex(new char[2 * len + 1]);
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < len; ++i)
    {
        hex[2 * i] = digits[frame[i] >> 4];
        hex[2 * i + 1] = digits[frame[i] & 0x0F];
    }
    hex[2 * len] = '\n';
    char header[128];
    snprintf(header, sizeof(header),
        MONGOOSE_OOI_HEADER_ACCESS_CONTROL_CORS
        "Content-Type: text/plain\r\n"
        "Content-Length: %u\r\n", (unsigned)(2 * len + 1));
    response->reply(200, header, hex.get(), 2 * len + 1); //data is copied into the send buffer
}

// HTTP GET /sml/raw - last valid SML frame (raw, with escape sequences), as hex
static void _get_sml_raw(void *arg, Mongoose::HttpServer::Request *request,
                         Mongoose::HttpServer::Response *response, const Mongoose::HttpServer::Route *route)
{
    const uint8_t * frame;
    const size_t len = app_sml_get_last_frame(&frame);
    reply_frame_hex(response, frame, len);
}

// HTTP GET /sml/raw/error - last invalid SML frame (CRC error or invalid format), as hex
static void _get_sml_raw_error(void *arg, Mongoose::HttpServer::Request *request,
                               Mongoose::HttpServer::Response *response, const Mongoose::HttpServer::Route *route)
{
    const uint8_t * frame;
    const size_t len = app_sml_get_last_error_frame(&frame);
    reply_frame_hex(response, frame, len);
}


// HTTP GET /measurement - values of the last valid SML frame (JSON), 404 if there is none
static void _get_measurement(void *arg, Mongoose::HttpServer::Request *request,
                             Mongoose::HttpServer::Response *response, const Mongoose::HttpServer::Route *route)
{
    uint32_t ageMs;
    const sml_meter_t * const meter = app_sml_get_meter(&ageMs);
    if (!meter)
    {
        response->reply(404, nullptr, "No SML frame received yet", 25);
        return;
    }
    char json[512];
    const size_t len = app_sml_meter_json(meter, true, ageMs, json, sizeof(json));
    char header[128];
    snprintf(header, sizeof(header),
        MONGOOSE_OOI_HEADER_ACCESS_CONTROL_CORS
        "Content-Type: application/json\r\n"
        "Content-Length: %u\r\n", (unsigned)len);
    response->reply(200, header, json, len);
}


// HTTP OPTIONS /firmware
// CORS preflight response so browsers allow PUT /firmware from a different origin
static void _options_firmware(void *arg, Mongoose::HttpServer::Request *request,
                              Mongoose::HttpServer::Response *response, const Mongoose::HttpServer::Route *route)
{
    (void)arg; (void)request; (void)route;
    response->reply(200,
        MONGOOSE_OOI_HEADER_ACCESS_CONTROL_CORS
        "Access-Control-Allow-Methods: PUT, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type\r\n"
        "Content-Length: 0\r\n"
    );
}


//reply with status 400 and the reason as text
static void reply_bad_request(Mongoose::HttpServer::Response * response, const char * reason)
{
    char header[128];
    snprintf(header, sizeof(header),
        MONGOOSE_OOI_HEADER_ACCESS_CONTROL_CORS
        "Content-Type: text/plain\r\n"
        "Content-Length: %u\r\n", (unsigned)strlen(reason));
    response->reply(400, header, reason, strlen(reason));
}


//check the values of a PUT /credentials patch (strings or null, lengths, characters). "" is replaced by null (except the password).
//returns nullptr if ok, otherwise the reason
static const char * check_credentials_patch(cJSON * patch)
{
    static const char * const keys[] = { "ssid", "password" };
    for (const char * const key : keys)
    {
        cJSON * const item = cJSON_GetObjectItemCaseSensitive(patch, key);
        if (item && !cJSON_IsString(item) && !cJSON_IsNull(item))
        {
            return "ssid and password must be strings or null";
        }
    }

    const cJSON * item = cJSON_GetObjectItemCaseSensitive(patch, "ssid");
    if (cJSON_IsString(item) && (strlen(item->valuestring) > 32))
    {
        return "ssid must have at most 32 bytes";
    }
    item = cJSON_GetObjectItemCaseSensitive(patch, "password");
    if (cJSON_IsString(item))
    {
        const size_t len = strlen(item->valuestring);
        if ((len > 64) || ((len > 0) && (len < 8)))
        {
            return "password must have 8 to 64 characters (or be empty)";
        }
    }
    //"" is the same as null (the password is handled after the merge)
    item = cJSON_GetObjectItemCaseSensitive(patch, "ssid");
    if (cJSON_IsString(item) && (item->valuestring[0] == 0))
    {
        cJSON_ReplaceItemInObjectCaseSensitive(patch, "ssid", cJSON_CreateNull());
    }
    return nullptr;
}


// curl -i -X PUT -d "{\"ssid\":\"Gammablitz\",\"password\":\"fcXXX80\"}" http://192.168.4.1/credentials
//same behaviour as Candela and PagerCall:
//- each field is optional, merged like a JSON merge patch: missing keeps the stored value, a string sets it, null deletes it. "" is the same as null
//- except the password: if ssid is given (also null) without password, the password is deleted, i.e. set to "" (open WLAN).
//  password without ssid changes the password only
//- empty body: nothing is changed. the Content-Type is not checked
//- invalid values: 400 with the reason as text, nothing is stored
static void _put_credentials(void * arg, Mongoose::HttpServer::Request * request,
   Mongoose::HttpServer::Response * response, const Mongoose::HttpServer::Route * route)
{
    //parse body/payload (empty payload is also allowed)
    CjsonPtr patch((const char *)request->payload());
    if ((request->length() > 0) && !cJSON_IsObject(patch.json()))
    {
        reply_bad_request(response, "Body must be a JSON object"); //non-empty patch must be a (valid) json object
        return;
    }

    //merge patch into a copy of the existing credentials. they are replaced only, if the result is valid
    CjsonPtr merged(credentials ? cJSON_Duplicate(credentials.json(), 1) : cJSON_CreateObject());
    if (patch)
    {
        const char * const error = check_credentials_patch(patch.ptr());
        if (error)
        {
            reply_bad_request(response, error);
            return;
        }

        const bool ssidGiven = (cJSON_GetObjectItemCaseSensitive(patch.json(), "ssid") != nullptr);
        const bool passwordGiven = (cJSON_GetObjectItemCaseSensitive(patch.json(), "password") != nullptr);

        //merge patch may replace the target object (e.g. if there are no credentials yet), so take the result
        cJSON * const result = cJSONUtils_MergePatch(merged.release(), patch.json());
        merged = CjsonPtr(result ? result : cJSON_CreateObject());

        //ssid and password are a pair: ssid without password means an open WLAN (as Candela)
        if (ssidGiven || passwordGiven)
        {
            cJSON * const json = merged.ptr();
            const cJSON * const ssid = cJSON_GetObjectItemCaseSensitive(json, "ssid");
            const cJSON * const password = cJSON_GetObjectItemCaseSensitive(json, "password");
            if (cJSON_IsString(ssid))
            {
                if (ssidGiven && !passwordGiven)
                {
                    cJSON_DeleteItemFromObjectCaseSensitive(json, "password");
                }
                if (!cJSON_GetObjectItemCaseSensitive(json, "password"))
                {
                    cJSON_AddStringToObject(json, "password", ""); //deleted password: open WLAN
                }
            }
            else if (cJSON_IsString(password) && (password->valuestring[0] != 0))
            {
                reply_bad_request(response, "password without ssid (no WLAN stored)");
                return;
            }
            else
            {
                cJSON_DeleteItemFromObjectCaseSensitive(json, "password"); //no ssid: no WLAN at all (onboarding on next start-up)
            }
        }
    }
    credentials = merged.move();

    //store changes back to file
    CjsonPtrStr data = credentials.toDynamicString();
    nvs_set_str(e82nvs, APP_NVS_KEY_CREDENTIALS, data.cstr());
    nvs_commit(e82nvs);
    response->reply(200);
}


static void _delete_credentials(void * arg, Mongoose::HttpServer::Request * request,
   Mongoose::HttpServer::Response * response, const Mongoose::HttpServer::Route * route)
{
    nvs_erase_key(e82nvs, APP_NVS_KEY_CREDENTIALS);
    nvs_commit(e82nvs);
    credentials = CjsonPtr(); //also in RAM: a later PUT does not restore the old values
    response->reply(200);
}



#ifdef APP_REDIRECT_LOG
#define APP_REDIRECT_LOG_UDP_GUARD (strlen(APP_REDIRECT_LOG) >= 15)
static int put_esp_logchar(const int c)
{
    static char buffer[128];
    static unsigned int len;
    static Mongoose::Connection * socket;

    //open socket - if not already done
    if (!socket && APP_REDIRECT_LOG_UDP_GUARD) socket = mgooiManager.sock_connect(APP_REDIRECT_LOG);

    //send, if buffer is almost full
    if (len >= sizeof(buffer)) //reserve one for the optional '\n' addedd on newline reception
    {
        if (socket) socket->send(buffer, len);
        if (logStream && logStream->isOpen())
        {
            while ((buffer[len-1] == '\r') || (buffer[len-1] == '\n')) --len; //trim trailing newline
            buffer[len] = 0;
            logStream->send(buffer);
        }
        len = 0;
    }
    buffer[len++] = (char)c; //add to buffer
    //send at end of line
    if (c == '\n')
    {
        if (socket) socket->send(buffer, len);
        if (logStream && logStream->isOpen())
        {
            while ((buffer[len-1] == '\r') || (buffer[len-1] == '\n')) --len; //trim trailing newline
            buffer[len] = 0;
            logStream->send(buffer);
        }
        len = 0;
    }
    return c;
}

static void put_mg_logchar(const char c, void * arg)
{
#if MG_ENABLE_LOG
    static char buffer[192];
    static unsigned int len;

    //while buffer is not full
    if (len < sizeof(buffer) - 3) //reserve space for 2 final chars
    {
        buffer[len++] = (char)c; //add to buffer
    }
    if (c == '\n')
    {
        if (buffer[len-1] != '\n') buffer[len++] = '\n'; //final newline
        buffer[len] = 0; //final zero termination

        //parse line to determine the log level (see mg_log_prefix)
        const char * space = strchr(&buffer[6], ' ');
        if (!space) { len = 0; return; }
        int level = atoi(space);

        //map mongoose log level to esp log level
        static const uint8_t lvl2lvl[] =
        {
            ESP_LOG_NONE,   //0 ^= MG_LL_NONE,
            ESP_LOG_ERROR,  //1 ^= MG_LL_ERROR,
            MG_LL_INFO,     //2 ^= MG_LL_INFO,
            ESP_LOG_DEBUG,  //3 ^= MG_LL_DEBUG,
            ESP_LOG_VERBOSE //4 ^= MG_LL_VERBOSE
        };
        if (level >= sizeof(lvl2lvl)) level = 0;
        level = lvl2lvl[level];

        //parse line to determine the start of the actual message (see mg_log_prefix)
    #if 1
        const char * log = &buffer[40]; //strip the entire prefix added by mg_log_prefix
    #elif 1
        const char * log = strchr(buffer, ':'); //strip timestamp and log-level added by mg_log_prefix (keep <file>:<line-number>:<function>)
        while (*log != ' ') --log;
        log = log + 1;
    #else
        const char * log = buffer; //keep the entire prefix added by mg_log_prefix
    #endif

        esp_log_write((esp_log_level_t)level, "MONGOOSE", log);
        len = 0;
    }
#endif //MG_ENABLE_LOG
}
#endif //APP_REDIRECT_LOG

static bool has_wifi_credentials(void)
{
    const char * const ssid = credentials.getStringValue("ssid");
    return ssid && ssid[0];
}


//read and clear the onboarding flag (set before the restart, when the button was held during start-up)
static bool take_onboarding_flag(void)
{
    uint8_t flag = 0;
    if ((nvs_get_u8(e82nvs, APP_NVS_KEY_ONBOARDING, &flag) == ESP_OK) && flag)
    {
        nvs_erase_key(e82nvs, APP_NVS_KEY_ONBOARDING);
        nvs_commit(e82nvs);
        return true;
    }
    return false;
}


extern "C" void app_task(void * arg)
{
    //Init credentials
    {
        size_t len;
        const char * const key = APP_NVS_KEY_CREDENTIALS;
        esp_err_t err = nvs_get_str(e82nvs, key, NULL, &len); //get size of value first
        if (err == ESP_OK)
        {
            std::unique_ptr<char[]> buffer(new char[len]);
            nvs_get_str(e82nvs, key, buffer.get(), &len);
            credentials = CjsonPtr(buffer.get());
        }
    }

    app_mqtt_init(); //MQTT configuration (GET/PUT /mqtt also in onboarding mode)

    // Initialize a mongoose manager, that implements an RTOS task to poll the connections
    int err = mgooiManager.init(4, 4*1024);
    if (err != 0)
    {
        ESP_LOGE(TAG, "mongoose init failed; err=%d", err);
        vTaskDelay(5000 / portTICK_RATE_MS);
        esp_restart();
    }

#ifdef APP_REDIRECT_LOG
    //redirect esp_logs
    esp_log_set_putchar(&put_esp_logchar);
    mg_log_set_fn(&put_mg_logchar, nullptr); //set log function for mongoose
#endif

    // Setup led task
    mgooiManager.setCyclicTimer(APP_LED_TICK_MS, (Mongoose::Manager::Timer_t)app_led_task, nullptr);

    // Start http server (same API in onboarding and in operation)
    httpServer = mgooiManager.http_listen(80);
    if (httpServer != nullptr)
    {
        httpServer->addHandler(Mongoose::HttpConnection::_GET_, "/", 0u, &_get_root, nullptr);
        httpServer->addHandler(Mongoose::HttpConnection::_GET_, "/sysinfo", 0u, &_get_sysinfo, nullptr);
        httpServer->addHandler(Mongoose::HttpConnection::_GET_, "/reset", 0u, &_get_reset, nullptr);
        httpServer->addHandler(Mongoose::HttpConnection::_OPTIONS_, "/firmware", 0u, &_options_firmware, nullptr);
        httpServer->addHandler(Mongoose::HttpConnection::_PUT_, "/firmware", Mongoose::HttpServer::HANDLER_FLAGS_RECV_CHUNKED, &ota_put_firmware, nullptr);
        httpServer->addHandler(Mongoose::HttpConnection::_GET_, "/measurement", 0u, &_get_measurement, nullptr);
        httpServer->addHandler(Mongoose::HttpConnection::_GET_, "/sml/raw", 0u, &_get_sml_raw, nullptr);
        httpServer->addHandler(Mongoose::HttpConnection::_GET_, "/sml/raw/error", 0u, &_get_sml_raw_error, nullptr);
        httpServer->addHandler(Mongoose::HttpConnection::_GET_, "/log-stream", 0u, &_server_sent_events_setup, &logStream);
        httpServer->addHandler(Mongoose::HttpConnection::_PUT_, "/credentials", 0u, &_put_credentials, nullptr);
        httpServer->addHandler(Mongoose::HttpConnection::_DEL_, "/credentials", 0u, &_delete_credentials, nullptr);
        app_mqtt_register_http(httpServer);
    }

    const bool flag = take_onboarding_flag(); //always take (clear) the flag
    if (flag || !has_wifi_credentials())
    {
        ESP_LOGI(TAG, "Onboarding (%s)", flag ? "button" : "no credentials");
        onboarding(); //doesn't return
    }
    operation(); //doesn't return
}


//access point for onboarding, restart after timeout
static void onboarding(void)
{
    char name[24];
    app_main_get_device_name(name);
    ESP_LOGI(TAG, "Starting access point %s", name);
    app_led_set_pattern(APP_LED_ONBOARDING);
    e82_wifi_startap(name, nullptr);
    vTaskDelay(APP_ONBOARDING_TIMEOUT_MS / portTICK_RATE_MS);
    ESP_LOGI(TAG, "Onboarding timeout, restart");
    e82_wifi_stopap();
    esp_restart();
}


//button held for 5 s during the button window: restart into onboarding mode
static void restart_into_onboarding(void)
{
    ESP_LOGI(TAG, "Button held, restart into onboarding");
    app_led_set_pattern(APP_LED_ON);
    nvs_set_u8(e82nvs, APP_NVS_KEY_ONBOARDING, 1);
    nvs_commit(e82nvs);
    //wait for the release of the button (max. 30 s), so the user sees the LED and releases it before the restart.
    //(a software restart doesn't sample the boot strapping pins again, anyway)
    for (uint32_t i = 0; app_btn_get() && (i < (30u * 1000u / APP_BUTTON_POLL_MS)); ++i)
    {
        vTaskDelay(APP_BUTTON_POLL_MS / portTICK_RATE_MS);
    }
    e82_wifi_disconnect();
    esp_restart();
}


//normal operation: connect to WiFi immediately; evaluate the button during the first 20 s
static void operation(void)
{
    operating = true;

    //SML reception (polled in the mongoose task, like the HTTP handlers)
    app_sml_init();
    mgooiManager.setCyclicTimer(APP_SML_TASK_CYCLE_MS, &app_sml_task, nullptr);
    app_mqtt_start(); //connects as soon as there is an IP address

    {
        const char * const ssid = credentials.getStringValue("ssid");
        const char * const password = credentials.getStringValue("password");
        ESP_LOGI(TAG, "Connect to wifi; ssid=%s", ssid);
        e82_wifi_connect(ssid, password ? password : "");
    }

    uint32_t pressedMs = 0; //time the button is held without interruption
    uint32_t onlineMs = app_time_ms(); //last time with connection
    while (true)
    {
        //fallback: restart after a long time without connection
        const bool online = e82_wifi_has_ip() && (!app_mqtt_is_configured() || app_mqtt_is_connected());
        if (online)
        {
            onlineMs = app_time_ms();
        }
        else if ((app_time_ms() - onlineMs) >= APP_OFFLINE_RESTART_MS)
        {
            ESP_LOGW(TAG, "no connection for %u min (%s), restart", (unsigned)(APP_OFFLINE_RESTART_MS / 60000u),
                e82_wifi_has_ip() ? "MQTT" : "WLAN");
            e82_wifi_disconnect();
            esp_restart();
        }

        const bool window = (app_time_ms() < APP_BUTTON_WINDOW_MS);
        if (window)
        {
            pressedMs = app_btn_get() ? (pressedMs + APP_BUTTON_POLL_MS) : 0;
            if (pressedMs >= APP_BUTTON_HOLD_MS)
            {
                restart_into_onboarding(); //doesn't return
            }
        }

        //blink code
        if (window)
        {
            app_led_set_pattern(pressedMs ? APP_LED_ON : APP_LED_START);
        }
        //(additionally, each valid SML frame flashes the LED, see app_sml.c)
        else if (!e82_wifi_has_ip())
        {
            app_led_set_pattern(APP_LED_WIFI_CONNECTING);
        }
        else if (!app_mqtt_is_connected())
        {
            app_led_set_pattern(APP_LED_WIFI_CONNECTED); //also, if MQTT is not configured
        }
        else
        {
            const uint32_t lastOkMs = app_sml_get_stats()->lastOkMs;
            const bool smlOk = lastOkMs && ((app_time_ms() - lastOkMs) < APP_SML_TIMEOUT_MS);
            app_led_set_pattern(smlOk ? APP_LED_OFF : APP_LED_NO_SML);
        }

        vTaskDelay(APP_BUTTON_POLL_MS / portTICK_RATE_MS);
    }
}
