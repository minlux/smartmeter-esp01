/* -- Includes ------------------------------------------------------------ */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <memory> //unique_ptr
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "e82_wifi.h"
#include "app_main.h"
#include "app_version.h"
#include "app_sysinfo.h"
#include "app_sml.h"
#include "app_mqtt.h"
#include "printf/printf.h" //use lightwight alternative implementation of printf

/* -- Defines ------------------------------------------------------------- */

/* -- Types --------------------------------------------------------------- */

/* -- (Module) Global Variables ------------------------------------------- */

/* -- Module Global Function Prototypes ----------------------------------- */

/* -- Implementation ------------------------------------------------------ */

static CjsonArray get_tasks_info()
{
    CjsonArray arr;
    const size_t bytes_per_task = 40; /* see vTaskList description */
    const size_t number_of_tasks = uxTaskGetNumberOfTasks();
    const size_t bufsize = bytes_per_task * number_of_tasks;
    char *buffer = (char *)malloc(bufsize);
    if (buffer)
    {

        // get tasklist into buffer
        vTaskList(buffer);
        // puts(buffer);

        // buffer contains a list of tasks.
        // each task is given by a text-line, seperated by \r\n
        // each line contains the following 5 values, seperated by \t
        // parse
        char *it = buffer;
        do
        {
            CjsonObject obj;

            // task name
            {
                const char *const name = it;
                it = strchr(it, '\t');
                for (char *sp = it - 1; (sp >= name) && (*sp == ' '); --sp) *sp = 0; // trim trailing spaces
                *it++ = 0;
                obj.add("name", name);
            }

            // status (RUNNING = 'X'; BLOCKED = 'B'; READY = 'R'; DELETED = 'D'; SUSPENDED_CHAR = 'S')
            {
                const char *const status = it;
                it = strchr(it, '\t');
                *it++ = 0;
                obj.add("status", status);
            }

            // task priority, from  0 .. configMAX_PRIORITIES; higher values means higher priority; idle task has prio 0
            {
                const char *const prio = it;
                it = strchr(it, '\t');
                *it++ = 0;
                obj.add("prio", atoi(prio));
            }

            // minimum amount of stack space that has remained for the task since the task was created)
            {
                const char *const watermark = it;
                it = strchr(it, '\t');
                *it++ = 0;
                obj.add("watermark", atoi(watermark));
            }

            // numeric task id
            {
                const char *const id = it;
                it = strchr(it, '\r');
                *it++ = 0; // overwite '\r' to 0
                *it++ = 0; // overwite '\n' to 0
                obj.add("id", atoi(id));
            }

            // add to task array
            arr.add((CjsonObject &&)obj);
        } while (*it != 0);

        // cleanup
        free(buffer);
    }
    return arr;
}

CjsonObject app_sysinfo_get(const uint32_t flags)
{
    CjsonObject obj;
    char buffer[64]; // temp buffer

    if (flags & APP_SYSINFO_VERSION)
    {
        obj.add("version", APP_VERSION_STRING);
        obj.add("idf", esp_get_idf_version());
    }

    if (flags & APP_SYSINFO_NAME)
    {
        app_main_get_device_name(buffer);
        obj.add("name", buffer);
    }

    if (flags & (APP_SYSINFO_CHIP | APP_SYSINFO_FLASH))
    {
        esp_chip_info_t info;
        esp_chip_info(&info);
        if (flags & APP_SYSINFO_CHIP)
        {
            snprintf_(buffer, sizeof(buffer), "%s rev %d",
                    info.model == CHIP_ESP8266 ? "ESP8266" : "ESP???",
                    info.revision);
            obj.add("chip", buffer);
        }

        if (flags & APP_SYSINFO_FLASH)
        {
            snprintf_(buffer, sizeof(buffer), "%d MB %s",
                    spi_flash_get_chip_size() / (1024 * 1024),
                    info.features & CHIP_FEATURE_EMB_FLASH ? "internal" : "external");
            obj.add("flash", buffer);
        }
    }

    if (flags & APP_SYSINFO_HEAP)
    {
        obj.add("heap", (CjsonObject&&)CjsonObject()
            .add("free", esp_get_free_heap_size())
            .add("watermark", esp_get_minimum_free_heap_size()) 
        );
    }

    if (flags & APP_SYSINFO_TASKS)
    {
        obj.add("tasks", get_tasks_info());
    }

    if (flags & APP_SYSINFO_WIFI)
    {
        CjsonObject wifi;
        wifi_ap_record_t ap_info;
        memset(&ap_info, 0, sizeof(ap_info));
        esp_wifi_sta_get_ap_info(&ap_info);

        wifi.add("ssid", (char *)ap_info.ssid);
        snprintf_(buffer, sizeof(buffer), "%02x-%02x-%02x-%02x-%02x-%02x", MAC2STR(ap_info.bssid));
    #if 0 //obfuscate last 3 bytes of bssid
        buffer[9]  = 'x';
        buffer[10] = 'x';
        buffer[12] = 'x';
        buffer[13] = 'x';
        buffer[15] = 'x';
        buffer[16] = 'x';
    #endif
        wifi.add("bssid", buffer);
        wifi.add("rssi", ap_info.rssi);
        wifi.add("security", (int)ap_info.authmode);

        obj.add("wifi", (CjsonObject&&)wifi);
    }
    if (flags & APP_SYSINFO_SML)
    {
        const app_sml_stats_t * const stats = app_sml_get_stats();
        const uint32_t now = (uint32_t)(xTaskGetTickCount() * portTICK_RATE_MS);
        CjsonObject sml;
        sml.add("bytes", (unsigned int)stats->bytes);
        sml.add("frames_ok", (unsigned int)stats->framesOk);
        sml.add("frames_crc_error", (unsigned int)stats->framesCrcError);
        sml.add("frames_error", (unsigned int)stats->framesError);
        sml.add("frames_parse_error", (unsigned int)stats->framesParseError);
        if (stats->lastOkMs) sml.add("last_ok_age_ms", (unsigned int)(now - stats->lastOkMs));
        obj.add("sml", (CjsonObject&&)sml);
    }
    if (flags & APP_SYSINFO_MQTT)
    {
        obj.add("mqtt", app_mqtt_get_status());
    }
    return obj;
}
