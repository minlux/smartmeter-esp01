#ifndef _APP_SYSINFO_H_
#define _APP_SYSINFO_H_

/* -- Includes ------------------------------------------------------------ */
#include <stdint.h>
#include "cjson_ptr.h"

#ifdef __cplusplus
extern "C" {
#endif

/* -- Defines ------------------------------------------------------------- */
//flags to define what information shall be included
#define APP_SYSINFO_VERSION     (1u << 0)
#define APP_SYSINFO_NAME        (1u << 1)
#define APP_SYSINFO_CHIP        (1u << 2)
#define APP_SYSINFO_FLASH       (1u << 3)
#define APP_SYSINFO_HEAP        (1u << 4)
#define APP_SYSINFO_TASKS       (1u << 5)
#define APP_SYSINFO_WIFI        (1u << 7)
#define APP_SYSINFO_SML         (1u << 8)
#define APP_SYSINFO_MQTT        (1u << 9)

/* -- Types --------------------------------------------------------------- */

/* -- Global Variables ---------------------------------------------------- */

/* -- Function Prototypes ------------------------------------------------- */
CjsonObject app_sysinfo_get(uint32_t flags = ~0u);


/* -- Implementation ------------------------------------------------------ */



#ifdef __cplusplus
} /* end of extern "C" */
#endif

#endif