//-----------------------------------------------------------------------------
/*!
   \file
   \brief MQTT: configuration (NVS, REST), connection to the broker, publishing.

   Topics (prefix configurable, default smartmeter/<last 3 bytes of the MAC>):
   - <prefix>/status  "online" / "offline" (last will), retained
   - <prefix>/state   JSON, one message per valid SML frame
   - <prefix>/info    JSON (version, ip, rssi, uptime, sml counters), retained, every 60 s

   Everything runs in the mongoose task (timer, HTTP handlers, SML callback).
*/
//-----------------------------------------------------------------------------
#ifndef _APP_MQTT_H_
#define _APP_MQTT_H_

/* -- Includes ------------------------------------------------------------ */
#include <stddef.h>
#include <stdint.h>
#include "mongoose_ooi.h"
#include "cjson_ptr.h"

/* -- Defines ------------------------------------------------------------- */
#define APP_MQTT_TASK_CYCLE_MS      (1000u)     //app_mqtt_task() is called with this cycle
#define APP_MQTT_DEFAULT_PORT       (1883u)
#define APP_MQTT_KEEPALIVE_S        (30u)       //broker publishes the last will ~45 s after a connection loss
#define APP_MQTT_INFO_INTERVAL_MS   (60u * 1000u)

/* -- Types --------------------------------------------------------------- */

/* -- Function Prototypes ------------------------------------------------- */

//load the configuration from NVS (call before the HTTP handlers are used)
void app_mqtt_init(void);

//register GET/PUT /mqtt
void app_mqtt_register_http(Mongoose::HttpServer * server);

//start connecting (normal operation only): cyclic timer, publish on each valid SML frame
void app_mqtt_start(void);

//publish "offline" and disconnect (e.g. before a restart)
void app_mqtt_stop(void);

bool app_mqtt_is_configured(void);
bool app_mqtt_is_connected(void);

//status for /sysinfo and GET /mqtt
CjsonObject app_mqtt_get_status(void);


#endif
