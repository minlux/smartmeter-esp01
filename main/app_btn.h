//-----------------------------------------------------------------------------
/*!
   \file
   \brief Button initialization.
*/
//-----------------------------------------------------------------------------
#ifndef _APP_BTN_H_
#define _APP_BTN_H_

/* -- Includes ------------------------------------------------------------ */
#include <stdint.h>
#include "gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* -- Defines ------------------------------------------------------------- */

/* -- Types --------------------------------------------------------------- */

/* -- Global Variables ---------------------------------------------------- */

/* -- Function Prototypes ------------------------------------------------- */

/* -- Implementation ------------------------------------------------------ */

void app_btn_init(void);
void app_btn_register_cli(void);

static int inline app_btn_get(void)
{
    return !gpio_get_level(GPIO_NUM_0); //button is active low
}



#ifdef __cplusplus
} /* end of extern "C" */
#endif

#endif