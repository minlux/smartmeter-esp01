/* Console example — various system commands

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/
#pragma once

#ifdef __cplusplus
extern "C" {
#endif


int e82_sys_get_version(void);
int e82_sys_get_time(void);
int e82_sys_get_tasks_info(void);


// Register system functions fro CLI
void e82_sys_register_cli();

#ifdef __cplusplus
}
#endif
