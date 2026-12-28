//-----------------------------------------------------------------------------
/*!
   \file
   \brief WiFi initialization.
*/
//-----------------------------------------------------------------------------
#ifndef _E82_WIFI_H_
#define _E82_WIFI_H_

/* -- Includes ------------------------------------------------------------ */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* -- Defines ------------------------------------------------------------- */

/* -- Types --------------------------------------------------------------- */

/* -- Global Variables ---------------------------------------------------- */

/* -- Function Prototypes ------------------------------------------------- */
void e82_wifi_init(void);

int e82_wifi_connect(const char *ssid, const char *password);
void e82_wifi_disconnect(void);
int e82_wifi_is_connected(void);
uint32_t e82_wifi_has_ip(void);

int e82_wifi_startap(const char * ssid, const char * password);
void e82_wifi_stopap(void);
uint32_t e82_wifi_num_stations(void);


void e82_wifi_register_cli(void);


/* -- Implementation ------------------------------------------------------ */



#ifdef __cplusplus
} /* end of extern "C" */
#endif

#endif