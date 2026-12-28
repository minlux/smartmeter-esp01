//-----------------------------------------------------------------------------
/*!
   \file
   \brief SML reception: UART0 RX (GPIO3, IR receiver), 9600 8N1, frame detection.
*/
//-----------------------------------------------------------------------------

/* -- Includes ------------------------------------------------------------ */
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "sml_framer.h"
#include "sml_parser.h"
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
static sml_meter_t meter;                               //values of the last valid frame
static uint32_t meterMs;                                //time of these values; 0: none yet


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


//decode the valid frame in the framer buffer (in place, the raw frame is kept in lastFrame)
static void decode_frame(uint32_t now)
{
    sml_meter_t m;
    const int entries = sml_meter_decode(framer.buf, framer.len, framer.buf, framer.size, &m);
    if (entries < 0)
    {
        ++stats.framesParseError;
        ESP_LOGD(TAG, "parse error %d", entries);
        return;
    }
    meter = m;
    meterMs = now ? now : 1u;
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
                decode_frame(now);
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


const sml_meter_t * app_sml_get_meter(uint32_t * ageMs)
{
    if (!meterMs) return NULL;
    if (ageMs) *ageMs = now_ms() - meterMs;
    return &meter;
}


bool app_sml_meter_is_current(void)
{
    return meterMs && (meterMs == stats.lastOkMs);
}


static size_t append(char * buf, size_t size, size_t len, const char * text)
{
    while (*text && ((len + 1) < size)) buf[len++] = *text++;
    buf[len] = 0;
    return len;
}


static size_t append_number(char * buf, size_t size, size_t len, const char * key, sml_number_t number, unsigned int decimals)
{
    char value[32];
    sml_number_format(number, decimals, value, sizeof(value));
    len = append(buf, size, len, (len > 1) ? ",\"" : "\"");
    len = append(buf, size, len, key);
    len = append(buf, size, len, "\":");
    return append(buf, size, len, value);
}


size_t app_sml_meter_json(const sml_meter_t * m, bool withMeta, uint32_t ageMs, char * buf, size_t size)
{
    static const struct
    {
        uint32_t flag;
        const char * key;
        size_t offset;
        unsigned int decimals;
    } fields[] =
    {
        { SML_METER_IMPORT,    "import_kwh",    offsetof(sml_meter_t, importKwh),   4 },
        { SML_METER_IMPORT_T1, "import_t1_kwh", offsetof(sml_meter_t, importT1Kwh), 4 },
        { SML_METER_IMPORT_T2, "import_t2_kwh", offsetof(sml_meter_t, importT2Kwh), 4 },
        { SML_METER_EXPORT,    "export_kwh",    offsetof(sml_meter_t, exportKwh),   4 },
        { SML_METER_EXPORT_T1, "export_t1_kwh", offsetof(sml_meter_t, exportT1Kwh), 4 },
        { SML_METER_EXPORT_T2, "export_t2_kwh", offsetof(sml_meter_t, exportT2Kwh), 4 },
        { SML_METER_POWER,     "power_w",       offsetof(sml_meter_t, powerW),      2 },
        { SML_METER_POWER_L1,  "power_l1_w",    offsetof(sml_meter_t, powerL1W),    2 },
        { SML_METER_POWER_L2,  "power_l2_w",    offsetof(sml_meter_t, powerL2W),    2 },
        { SML_METER_POWER_L3,  "power_l3_w",    offsetof(sml_meter_t, powerL3W),    2 },
    };
    size_t len = append(buf, size, 0, "{");
    for (size_t i = 0; i < (sizeof(fields) / sizeof(fields[0])); ++i)
    {
        if (m->present & fields[i].flag)
        {
            const sml_number_t number = *(const sml_number_t *)((const uint8_t *)m + fields[i].offset);
            len = append_number(buf, size, len, fields[i].key, number, fields[i].decimals);
        }
    }
    if (withMeta)
    {
        //manufacturer and id are printable without " and \ (see sml_parser.c)
        if (m->present & SML_METER_MANUFACTURER)
        {
            len = append(buf, size, len, (len > 1) ? ",\"manufacturer\":\"" : "\"manufacturer\":\"");
            len = append(buf, size, len, m->manufacturer);
            len = append(buf, size, len, "\"");
        }
        if (m->present & SML_METER_ID)
        {
            len = append(buf, size, len, (len > 1) ? ",\"meter_id\":\"" : "\"meter_id\":\"");
            len = append(buf, size, len, m->id);
            len = append(buf, size, len, "\"");
        }
        char age[16];
        snprintf(age, sizeof(age), "%u", (unsigned)ageMs);
        len = append(buf, size, len, (len > 1) ? ",\"age_ms\":" : "\"age_ms\":");
        len = append(buf, size, len, age);
    }
    return append(buf, size, len, "}");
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
