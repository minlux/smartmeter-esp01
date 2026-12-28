#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_err.h"
#include "esp_log.h"
#include "esp_console.h"
#include "argtable3/argtable3.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "e82_nvs.h"

uint32_t e82nvs; //nvs_handle_t for namespace "e82nvs"



void e82_nvs_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    ESP_ERROR_CHECK( nvs_open("e82nvs", NVS_READWRITE, &e82nvs) );
}


/** Arguments used by 'get' function */
static struct {
    struct arg_str *key;
    struct arg_end *end;
} get_cli_args;

static int get_cli(int argc, char** argv)
{
    int nerrors = arg_parse(argc, argv, (void**) &get_cli_args);
    if (nerrors != 0) {
        arg_print_errors(stderr, get_cli_args.end, argv[0]);
        return 1;
    }
    size_t len = 0;
    const char * const key = get_cli_args.key->sval[0];
    esp_err_t err = nvs_get_str(e82nvs, key, NULL, &len); //get size of value first
    if (err == ESP_OK)
    {
        char * buffer = (char *)malloc(len + 1);
        if (buffer)
        {
            nvs_get_str(e82nvs, key, buffer, &len);
            puts(buffer);
            free(buffer);
            return 0;
        }
        return ESP_ERR_NO_MEM;
    }
    else
    {
        printf("get: Key '%s' not found\n", key);
    }
    return 0;
}

static int clr_cli(int argc, char** argv)
{
    int nerrors = arg_parse(argc, argv, (void**) &get_cli_args);
    if (nerrors != 0) {
        arg_print_errors(stderr, get_cli_args.end, argv[0]);
        return 1;
    }
    const char * const key = get_cli_args.key->sval[0];
    if (strcmp(key, "*") == 0) //erase all?
    {
        nvs_erase_all(e82nvs);
    }
    else
    {
        nvs_erase_key(e82nvs, key); //get size of value first
    }
    return 0;
}


/** Arguments used by 'set' function */
static struct {
    struct arg_str *key;
    struct arg_str *value;
    struct arg_end *end;
} set_cli_args;

static int set_cli(int argc, char** argv)
{
    int nerrors = arg_parse(argc, argv, (void**) &set_cli_args);
    if (nerrors != 0) {
        arg_print_errors(stderr, set_cli_args.end, argv[0]);
        return 1;
    }
    const char * key = set_cli_args.key->sval[0];
    const char * value = set_cli_args.value->sval[0];
    esp_err_t err = nvs_set_str(e82nvs, key, value);
    if (err != ESP_OK)
    {
        printf("set: Failed to set value");
        return (int)0;
    }
    nvs_commit(e82nvs);
    return 0;
}




void e82_nvs_register_cli(void)
{
    //get
    {
        get_cli_args.key = arg_str1(NULL, NULL, "<KEY>", "Identifier key");
        get_cli_args.end = arg_end(2);
        const esp_console_cmd_t cmd =
        {
            .command = "get",
            .help = "Get non-volatile value",
            .hint = NULL,
            .func = &get_cli,
            .argtable = &get_cli_args
        };
        ESP_ERROR_CHECK( esp_console_cmd_register(&cmd) );
    }
    //clr
    {
        // get_cli_args.key = arg_str1(NULL, NULL, "<KEY>", "Identifier key");
        // get_cli_args.end = arg_end(2);
        const esp_console_cmd_t cmd =
        {
            .command = "clr",
            .help = "Clear non-volatile value(s)",
            .hint = NULL,
            .func = &clr_cli,
            .argtable = &get_cli_args
        };
        ESP_ERROR_CHECK( esp_console_cmd_register(&cmd) );
    }
    //set
    {
        set_cli_args.key = arg_str1(NULL, NULL, "<KEY>", "Identifier key");
        set_cli_args.value = arg_str1(NULL, NULL, "<VAL>", "Value");
        set_cli_args.end = arg_end(2);
        const esp_console_cmd_t cmd =
        {
            .command = "set",
            .help = "Set non-volatile value",
            .hint = NULL,
            .func = &set_cli,
            .argtable = &set_cli_args
        };
        ESP_ERROR_CHECK( esp_console_cmd_register(&cmd) );
    }
}
