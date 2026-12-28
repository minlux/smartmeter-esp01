//-----------------------------------------------------------------------------
/*!
   \file
   \brief Non volatile storage.
*/
//-----------------------------------------------------------------------------
#ifndef _E82_NVS_H_
#define _E82_NVS_H_

/* -- Includes ------------------------------------------------------------ */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* -- Defines ------------------------------------------------------------- */

/* -- Types --------------------------------------------------------------- */

/* -- Global Variables ---------------------------------------------------- */
uint32_t e82nvs; //nvs_handle_t for namespace "e82nvs"

/* -- Function Prototypes ------------------------------------------------- */

/* -- Implementation ------------------------------------------------------ */

void e82_nvs_init(void);
void e82_nvs_register_cli(void);



#ifdef __cplusplus
} /* end of extern "C" */
#endif

#endif