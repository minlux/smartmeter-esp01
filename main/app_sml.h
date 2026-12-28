//-----------------------------------------------------------------------------
/*!
   \file
   \brief SML reception: UART0 RX (GPIO3, IR receiver), 9600 8N1, frame detection.

   app_sml_task() is called cyclically from the mongoose task (timer), as the
   HTTP handlers. Thus no locking is needed for the data provided here.
*/
//-----------------------------------------------------------------------------
#ifndef _APP_SML_H_
#define _APP_SML_H_

/* -- Includes ------------------------------------------------------------ */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* -- Defines ------------------------------------------------------------- */
#define APP_SML_TASK_CYCLE_MS   (20u)    //app_sml_task() must be called with this cycle
#define APP_SML_FRAME_SIZE_MAX  (1024u)  //max. size of a raw SML frame (incl. escape sequences)

/* -- Types --------------------------------------------------------------- */
typedef struct
{
    uint32_t bytes;         //number of received bytes
    uint32_t framesOk;      //number of valid frames
    uint32_t framesCrcError;//number of frames with CRC error
    uint32_t framesError;   //number of invalid frames (overflow, format, lost bytes, gap in the byte stream)
    uint32_t lastOkMs;      //time of the last valid frame (ms since start-up); 0: none yet
} app_sml_stats_t;

//called (in the mongoose task) for each valid frame: raw frame (with escape sequences), its length
typedef void (*app_sml_frame_cb_t)(const uint8_t * frame, size_t len);

/* -- Global Variables ---------------------------------------------------- */

/* -- Function Prototypes ------------------------------------------------- */

//configure UART0 for SML reception (9600 8N1). Note: the log output on TX uses the same baudrate afterwards
void app_sml_init(void);

//poll received bytes, detect frames. call every APP_SML_TASK_CYCLE_MS
void app_sml_task(void * arg);

//set the callback for valid frames (null: none)
void app_sml_set_frame_callback(app_sml_frame_cb_t callback);

const app_sml_stats_t * app_sml_get_stats(void);

//last valid frame (raw); returns its length, 0 if there is none yet
size_t app_sml_get_last_frame(const uint8_t ** frame);

//last invalid frame (raw, CRC error or invalid format); returns its length, 0 if there is none yet
size_t app_sml_get_last_error_frame(const uint8_t ** frame);


/* -- Implementation ------------------------------------------------------ */



#ifdef __cplusplus
} /* end of extern "C" */
#endif

#endif
