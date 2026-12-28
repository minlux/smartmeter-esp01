//-----------------------------------------------------------------------------
/*!
   \file
   \brief SML reception: UART0 RX (GPIO3, IR receiver), 9600 8N1, frame detection.
*/
//-----------------------------------------------------------------------------

/* -- Includes ------------------------------------------------------------ */
#include <string.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "sml_framer.h"
#include "app_led.h"
#include "app_sml.h"


/* -- Defines ------------------------------------------------------------- */
#define APP_SML_UART            (UART_NUM_0)
#define APP_SML_BAUDRATE        (9600)
#define APP_SML_UART_RX_BUFFER  (1024)   //~1 s at 9600 baud; polled every 20 ms
#define APP_SML_GAP_MS          (500u)   //a gap in the byte stream within a frame: drop the frame


/* -- (Module) Global Variables ------------------------------------------- */
static const char * const TAG = "SML";

static sml_framer_t framer;
static uint8_t frameBuffer[APP_SML_FRAME_SIZE_MAX];     //working buffer of the framer
static uint8_t lastFrame[APP_SML_FRAME_SIZE_MAX];       //last valid frame
static size_t lastFrameLen;
static uint8_t lastErrorFrame[APP_SML_FRAME_SIZE_MAX];  //last invalid frame
static size_t lastErrorFrameLen;
static app_sml_stats_t stats;
static uint32_t lastByteMs;
static app_sml_frame_cb_t frameCallback;


/* -- Implementation ------------------------------------------------------ */

static uint32_t now_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_RATE_MS);
}


void app_sml_init(void)
{
    sml_framer_init(&framer, frameBuffer, sizeof(frameBuffer));

    ESP_LOGI(TAG, "UART0 -> %d baud (log output too)", APP_SML_BAUDRATE);
    vTaskDelay(50 / portTICK_RATE_MS); //let the log line above leave the TX FIFO

    uart_config_t config =
    {
        .baud_rate = APP_SML_BAUDRATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
    };
    ESP_ERROR_CHECK( uart_param_config(APP_SML_UART, &config) );
#ifdef APP_SML_INVERT_RX
    //IR receiver signal is inverted (light on = high)
    ESP_ERROR_CHECK( uart_set_line_inverse(APP_SML_UART, UART_INVERSE_RXD) );
#endif
    //install UART driver for interrupt-driven reads (no TX buffer: log output is written directly)
    ESP_ERROR_CHECK( uart_driver_install(APP_SML_UART, APP_SML_UART_RX_BUFFER, 0, 0, NULL, 0) );
}


static void store_frame(uint8_t * dst, size_t * dstLen)
{
    const size_t len = (framer.len <= APP_SML_FRAME_SIZE_MAX) ? framer.len : APP_SML_FRAME_SIZE_MAX;
    memcpy(dst, framer.buf, len);
    *dstLen = len;
}


void app_sml_task(void * arg)
{
    (void)arg;
    uint8_t data[64];
    int n;
    const uint32_t now = now_ms();

    while ((n = uart_read_bytes(APP_SML_UART, data, sizeof(data), 0)) > 0)
    {
        stats.bytes += (uint32_t)n;
        lastByteMs = now;
        for (int i = 0; i < n; ++i)
        {
            switch (sml_framer_put(&framer, data[i]))
            {
            case SML_FRAMER_FRAME_OK:
                ++stats.framesOk;
                stats.lastOkMs = now ? now : 1u;
                store_frame(lastFrame, &lastFrameLen);
                app_led_flash();
                ESP_LOGD(TAG, "frame ok, %u bytes", (unsigned)lastFrameLen);
                if (frameCallback) frameCallback(lastFrame, lastFrameLen);
                break;

            case SML_FRAMER_FRAME_CRC_ERROR:
                ++stats.framesCrcError;
                store_frame(lastErrorFrame, &lastErrorFrameLen);
                ESP_LOGD(TAG, "frame crc error, %u bytes", (unsigned)framer.len);
                break;

            case SML_FRAMER_FRAME_ERROR:
                ++stats.framesError;
                store_frame(lastErrorFrame, &lastErrorFrameLen);
                ESP_LOGD(TAG, "frame error, %u bytes", (unsigned)framer.len);
                break;

            default:
                break;
            }
        }
    }

    //gap in the byte stream within a frame (e.g. IR head moved): drop the frame
    if (sml_framer_in_frame(&framer) && ((uint32_t)(now - lastByteMs) > APP_SML_GAP_MS))
    {
        ++stats.framesError;
        store_frame(lastErrorFrame, &lastErrorFrameLen);
        sml_framer_reset(&framer);
        ESP_LOGD(TAG, "gap within frame");
    }
}


void app_sml_set_frame_callback(app_sml_frame_cb_t callback)
{
    frameCallback = callback;
}


const app_sml_stats_t * app_sml_get_stats(void)
{
    return &stats;
}


size_t app_sml_get_last_frame(const uint8_t ** frame)
{
    *frame = lastFrame;
    return lastFrameLen;
}


size_t app_sml_get_last_error_frame(const uint8_t ** frame)
{
    *frame = lastErrorFrame;
    return lastErrorFrameLen;
}
