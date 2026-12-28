/* Console example — various system commands

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "esp_log.h"
#include "esp_attr.h"
#include "esp_console.h"
#include "esp_system.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_spi_flash.h"
#include "argtable3/argtable3.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "rom/uart.h"
#include "e82_sys.h"
#include "sdkconfig.h"
#include "app_version.h"

#ifdef CONFIG_FREERTOS_USE_STATS_FORMATTING_FUNCTIONS
#define WITH_TASKS_INFO 1
#endif

static const char * const TAG = "E82_SYS";

/* 'version' command */
int e82_sys_get_version(void)
{
    printf("APP Version:" APP_VERSION_STRING "\r\n");

    esp_chip_info_t info;
    esp_chip_info(&info);
    printf("IDF Version:%s\r\n", esp_get_idf_version());
    printf("Chip info:\r\n");
    printf("\tmodel:%s\r\n", info.model == CHIP_ESP8266 ? "ESP8266" : "Unknow");
    printf("\tcores:%d\r\n", info.cores);
    printf("\tfeature:%s%s%s%s%d%s\r\n",
           info.features & CHIP_FEATURE_WIFI_BGN ? "/802.11bgn" : "",
           info.features & CHIP_FEATURE_BLE ? "/BLE" : "",
           info.features & CHIP_FEATURE_BT ? "/BT" : "",
           info.features & CHIP_FEATURE_EMB_FLASH ? "/Embedded-Flash:" : "/External-Flash:",
           spi_flash_get_chip_size() / (1024 * 1024), " MB");
    printf("\trevision number:%d\r\n", info.revision);
    return 0;
}

static void register_version()
{
    const esp_console_cmd_t cmd = {
        .command = "version",
        .help = "Get version of chip, sdk and app",
        .hint = NULL,
        .func = (esp_console_cmd_func_t)&e82_sys_get_version,
    };
    ESP_ERROR_CHECK( esp_console_cmd_register(&cmd) );
}


/** 'reset' command restarts the program */
static int reset(void)
{
    ESP_LOGI(TAG, "Restarting");
    esp_restart();
}

static void register_reset()
{
    const esp_console_cmd_t cmd = {
        .command = "reset",
        .help = "Software reset of the chip",
        .hint = NULL,
        .func = (esp_console_cmd_func_t)&reset,
    };
    ESP_ERROR_CHECK( esp_console_cmd_register(&cmd) );
}


/* 'heap' command prints minumum heap size */
int e82_sys_get_heap_size(void)
{
    printf("Heap info:\n");
    printf("      free : %d byte\n", esp_get_free_heap_size());
    printf("  min size : %u byte\n", esp_get_minimum_free_heap_size());
    return 0;
}

static void register_heap()
{
    const esp_console_cmd_t cmd = {
        .command = "heap",
        .help = "Get heap memory usage",
        .hint = NULL,
        .func = (esp_console_cmd_func_t)&e82_sys_get_heap_size,
    };
    ESP_ERROR_CHECK( esp_console_cmd_register(&cmd) );
}


/** 'tasks' command prints the list of tasks and related information */
#if WITH_TASKS_INFO
int e82_sys_get_tasks_info(void)
{
    const size_t bytes_per_task = 40; /* see vTaskList description */
    char *task_list_buffer = malloc(uxTaskGetNumberOfTasks() * bytes_per_task);
    if (task_list_buffer == NULL) {
        ESP_LOGE(TAG, "failed to allocate buffer for vTaskList output");
        return 1;
    }
    fputs("Task Name\tStatus\tPrio\tHWM\tTask#", stdout);
#ifdef CONFIG_FREERTOS_VTASKLIST_INCLUDE_COREID
    fputs("\tAffinity", stdout);
#endif
    fputs("\n", stdout);
    vTaskList(task_list_buffer);
    fputs(task_list_buffer, stdout);
    free(task_list_buffer);
    return 0;
}

static void register_tasks()
{
    const esp_console_cmd_t cmd = {
        .command = "tasks",
        .help = "Get information about running tasks",
        .hint = NULL,
        .func = (esp_console_cmd_func_t)&e82_sys_get_tasks_info,
    };
    ESP_ERROR_CHECK( esp_console_cmd_register(&cmd) );
}
#endif // WITH_TASKS_INFO


int e82_sys_get_time(void)
{
    struct tm calendar = { 0 };
    time_t unixtime = time(NULL);
    localtime_r(&unixtime, &calendar);

    //Calendar time
    printf("%u/%02u/%02u %02u:%02u:%02u\n",
        1900 + calendar.tm_year, calendar.tm_mon + 1, calendar.tm_mday,
        calendar.tm_hour, calendar.tm_min, calendar.tm_sec
    );
    printf("  Unixtime: %lu\n", unixtime); //seconds
    //System time
    // const uint64_t micros = esp_timer_get_time(); //clock_gettime(CLOCK_MONOTONIC)
    const uint32_t ticks = xTaskGetTickCount(); //clock_t times (struct tms *) -> tms_utime;
    printf("Up %u days %02u:%02u:%02u\n",
        ticks / (24u*60u*60u*100u),     //days
        (ticks / (60u*60u*100u)) % 24u, //hours
        (ticks / (60u*100u)) % 60u,     //minutes
        (ticks / 100u) % 60u            //seconds
    );
    // printf(" Systime[us] %lu\n", micros);
    printf("  Ticks: %u\n", ticks); //10ms per tick

    /* Note: Further time related functions are:
        clock_gettime(CLOCK_REALTIME),
        _gettimeofday_r(), settimeofday(),
        sleep(), usleep()
    */
    return 0;
}

static void register_time()
{
    const esp_console_cmd_t cmd = {
        .command = "time",
        .help = "Get system and calender time",
        .hint = NULL,
        .func = (esp_console_cmd_func_t)&e82_sys_get_time,
    };
    ESP_ERROR_CHECK( esp_console_cmd_register(&cmd) );
}




void e82_sys_register_cli()
{
    register_version();
    register_reset();
    register_time();
    register_heap();
#if WITH_TASKS_INFO
    register_tasks();
#endif
}