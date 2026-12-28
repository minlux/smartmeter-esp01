// Copyright 2018-2025 Espressif Systems (Shanghai) PTE LTD
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_err.h"
#include "esp_log.h"
#include "esp_console.h"
#include "app_btn.h"





//Configure GPIO 0 as input
void app_btn_init(void)
{
    gpio_config_t config = { 0 };
    config.mode = GPIO_MODE_INPUT;
    config.pin_bit_mask = 1uL << 0;
    gpio_config(&config);
}


static int button_cli(int argc, char** argv)
{
    printf("%u\n", app_btn_get());
    return 0;
}

void app_btn_register_cli(void)
{
    const esp_console_cmd_t button_cmd = 
    {
        .command = "button",
        .help = "Get state of push button",
        .hint = NULL,
        .func = &button_cli,
    };

    ESP_ERROR_CHECK( esp_console_cmd_register(&button_cmd) );
}

