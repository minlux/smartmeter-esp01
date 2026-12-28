#include "esp_system.h"
#include "esp_log.h"
#include "esp_console.h"
#include "esp_vfs_dev.h"
#include "linenoise/linenoise.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"


static void cli_task(void * arg);

// Clear Screen
// Also enable dump mode:
//  Background: I had problems with the CLI when log messages appears.
//              A quick and dirty "solution" was to set linenoiseSetDumbMode(1) after the
//              command that produced the log messages was called.
//              With this command i want to switch back to linenoiseSetDumbMode(0).
static int cls(int argc, char** argv)
{
   linenoiseSetDumbMode(0);
   linenoiseClearScreen();
   return 0;
}


void e82_cli_init(void)
{
   /* Disable buffering on stdin */
   setvbuf(stdin, NULL, _IONBF, 0);

   /* Minicom, screen, idf_monitor send CR when ENTER key is pressed */
   esp_vfs_dev_uart_set_rx_line_endings(ESP_LINE_ENDINGS_CR);
   /* Move the caret to the beginning of the next line on '\n' */
   esp_vfs_dev_uart_set_tx_line_endings(ESP_LINE_ENDINGS_CRLF);

   /* Configure UART. Note that REF_TICK is used so that the baud rate remains
   * correct while APB frequency is changing in light sleep mode.
   */
   uart_config_t uart_config = {
         .baud_rate = CONFIG_ESP_CONSOLE_UART_BAUDRATE,
         .data_bits = UART_DATA_8_BITS,
         .parity = UART_PARITY_DISABLE,
         .stop_bits = UART_STOP_BITS_1,
   };
   ESP_ERROR_CHECK( uart_param_config((uart_port_t)CONFIG_ESP_CONSOLE_UART_NUM, &uart_config) );

   /* Install UART driver for interrupt-driven reads and writes */
   ESP_ERROR_CHECK( uart_driver_install((uart_port_t)CONFIG_ESP_CONSOLE_UART_NUM,
         256, 0, 0, NULL, 0) );

   /* Tell VFS to use UART driver */
   esp_vfs_dev_uart_use_driver(CONFIG_ESP_CONSOLE_UART_NUM);

   /* Initialize the console */
   esp_console_config_t console_config =
   {
         .max_cmdline_length = 256,
         .max_cmdline_args = 8,
#if CONFIG_LOG_COLORS
         .hint_color = atoi(LOG_COLOR_CYAN),
#endif
         .hint_bold = 0
   };
   ESP_ERROR_CHECK( esp_console_init(&console_config) );

   /* Configure linenoise line completion library */
   /* Enable multiline editing. If not set, long commands will scroll within
   * single line.
   */
   // linenoiseSetMultiLine(1);

   /* Tell linenoise where to get command completions and hints */
   linenoiseSetCompletionCallback(&esp_console_get_completion);
   linenoiseSetHintsCallback((linenoiseHintsCallback*) &esp_console_get_hint);

   /* Set command history size */
   linenoiseHistorySetMaxLen(16);

   /* Register help command */
   esp_console_register_help_command();

   // Register clear screen command
   {
      const esp_console_cmd_t cmd = {
         .command = "cls",
      #if 0 //include into help
         .help = "Clear screen",
      #endif
         .func = &cls,
      };
      ESP_ERROR_CHECK(esp_console_cmd_register(&cmd));
   }

   /* Start task */
   xTaskCreate(cli_task, "cli_task", 2048, NULL, 4, NULL);
}



static void cli_task(void * arg)
{
   /* Prompt to be printed before each line.
    * This can be customized, made dynamic, etc.
    */
   const char* prompt = LOG_COLOR_I CONFIG_LWIP_LOCAL_HOSTNAME "> " LOG_RESET_COLOR;

   // printf("\n"
   //        "This is an example of ESP-IDF console component.\n"
   //        "Type 'help' to get the list of commands.\n"
   //        "Use UP/DOWN arrows to navigate through command history.\n"
   //        "Press TAB when typing command name to auto-complete.\n");

   /* Figure out if the terminal supports escape sequences */
   int probe_status = linenoiseProbe();
   if (probe_status)
   { /* zero indicates success */
      // printf("\n"
      //        "Your terminal application does not support escape sequences.\n"
      //        "Line editing and history features are disabled.\n"
      //        "On Windows, try using Putty instead.\n");
      linenoiseSetDumbMode(1);
#if CONFIG_LOG_COLORS
      /* Since the terminal doesn't support escape sequences,
       * don't use color codes in the prompt.
       */
      prompt = CONFIG_LWIP_LOCAL_HOSTNAME "> ";
#endif //CONFIG_LOG_COLORS
   }

   /* Main loop */
   while(true)
   {
      /* Get a line using linenoise.
       * The line is returned when ENTER is pressed.
       */
      char* line = linenoise(prompt);
      if (line == NULL) continue; /* Ignore empty lines */

      /* Add the command to the history */
      linenoiseHistoryAdd(line);

      /* Try to run the command */
      int ret;
      esp_err_t err = esp_console_run(line, &ret);
      if (err == ESP_ERR_NOT_FOUND)
      {
         printf("Unrecognized command\n");
      } else if (err == ESP_ERR_INVALID_ARG)
      {
         // command was empty
      } else if (err == ESP_OK && ret != ESP_OK)
      {
         printf("Command returned non-zero error code: 0x%x (%s)\n", ret, esp_err_to_name(err));
      } else if (err != ESP_OK)
      {
         printf("Internal error: %s\n", esp_err_to_name(err));
      }
      /* linenoise allocates line buffer on the heap, so need to free it */
      linenoiseFree(line);
   }
}