//-----------------------------------------------------------------------------
/*!
   \file
   \brief Update over-the-air.
*/
//-----------------------------------------------------------------------------
#ifndef _OTA_HDR_
#define _OTA_HDR_

/* -- Includes ------------------------------------------------------------ */
#include <stddef.h>
#include <stdint.h>
#include "mongoose_ooi.h"

#ifdef __cplusplus
extern "C" {
#endif

/* -- Defines ------------------------------------------------------------- */

/* -- Types --------------------------------------------------------------- */

/* -- Global Variables ---------------------------------------------------- */

/* -- Function Prototypes ------------------------------------------------- */
//handler for REST endpoint PUT /firmware, used to update firmware locally
void ota_put_firmware(void * _arg, Mongoose::HttpServer::Request * request,
    Mongoose::HttpServer::Response * response, const Mongoose::HttpServer::Route * route);


/* -- Implementation ------------------------------------------------------ */



#ifdef __cplusplus
} /* end of extern "C" */
#endif

#endif