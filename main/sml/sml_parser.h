//-----------------------------------------------------------------------------
/*!
   \file
   \brief SML parser: TLV decoding of a complete, CRC-checked SML frame (see sml_framer.h)
          and extraction of the meter values (OBIS).

   Platform independent (no SDK), tested on the host (test/).

   Structure (SML 1.04): a frame contains a sequence of SML messages. Each message is a
   list of 6 elements: transactionId, groupNo, abortOnError, messageBody, crc16, endOfSmlMsg.
   The messageBody is a list of 2: tag (0x0701 = SML_GetList.Res) and the body. The body of
   SML_GetList.Res is a list of 7: clientId, serverId, listName, actSensorTime, valList,
   listSignature, actGatewayTime. Each entry of valList is a list of 7: objName (OBIS),
   status, valTime, unit, scaler, value, valueSignature.

   TL field: bit 7 = another TL byte follows, bits 6..4 = type (0 octet string, 4 boolean,
   5 signed, 6 unsigned, 7 list), bits 3..0 = length (each further TL byte adds 4 bits).
   For lists the length is the number of elements, otherwise the number of bytes including
   the TL bytes. 0x00 = end of message, 0x01 = optional element not present.
*/
//-----------------------------------------------------------------------------
#ifndef _SML_PARSER_H_
#define _SML_PARSER_H_

/* -- Includes ------------------------------------------------------------ */
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* -- Defines ------------------------------------------------------------- */
#define SML_UNIT_WATT           (27u)
#define SML_UNIT_WATT_HOUR      (30u)

//results of sml_parse_frame()
#define SML_PARSE_ERROR_FRAME   (-1)    //not a complete frame (start, end sequence)
#define SML_PARSE_ERROR_BUFFER  (-2)    //work buffer too small
#define SML_PARSE_ERROR_FORMAT  (-3)    //invalid TLV structure

/* -- Types --------------------------------------------------------------- */
typedef enum
{
    SML_VALUE_NONE = 0,     //not present (or a type, that is not supported, e.g. a list)
    SML_VALUE_OCTETS,       //octets/octetsLen
    SML_VALUE_BOOL,         //i (0 or 1)
    SML_VALUE_SIGNED,       //i
    SML_VALUE_UNSIGNED,     //u
} sml_value_type_t;

//an entry of the valList of SML_GetList.Res
typedef struct
{
    uint8_t obis[6];        //objName (missing bytes are 0)
    uint8_t unit;           //0: not present
    int8_t scaler;          //0: not present
    sml_value_type_t type;
    int64_t i;
    uint64_t u;
    const uint8_t * octets; //points into the work buffer
    size_t octetsLen;
} sml_entry_t;

typedef void (*sml_entry_cb_t)(void * arg, const sml_entry_t * entry);

//a decimal number: m * 10^e
typedef struct
{
    int64_t m;
    int8_t e;
} sml_number_t;

//meter values from one frame
#define SML_METER_IMPORT        (1u << 0)   //1-0:1.8.0
#define SML_METER_IMPORT_T1     (1u << 1)   //1-0:1.8.1
#define SML_METER_IMPORT_T2     (1u << 2)   //1-0:1.8.2
#define SML_METER_EXPORT        (1u << 3)   //1-0:2.8.0
#define SML_METER_EXPORT_T1     (1u << 4)   //1-0:2.8.1
#define SML_METER_EXPORT_T2     (1u << 5)   //1-0:2.8.2
#define SML_METER_POWER         (1u << 6)   //1-0:16.7.0, or 1-0:1.7.0 if 16.7.0 is missing
#define SML_METER_POWER_L1      (1u << 7)   //1-0:36.7.0
#define SML_METER_POWER_L2      (1u << 8)   //1-0:56.7.0
#define SML_METER_POWER_L3      (1u << 9)   //1-0:76.7.0
#define SML_METER_MANUFACTURER  (1u << 10)  //129-129:199.130.3
#define SML_METER_ID            (1u << 11)  //1-0:0.0.0 or 1-0:96.1.0
#define SML_METER_VALUES        (0x3FFu)    //all measured values (energy and power)

typedef struct
{
    uint32_t present;           //SML_METER_* flags
    sml_number_t importKwh;     //kWh
    sml_number_t importT1Kwh;
    sml_number_t importT2Kwh;
    sml_number_t exportKwh;
    sml_number_t exportT1Kwh;
    sml_number_t exportT2Kwh;
    sml_number_t powerW;        //W, signed (positive: import)
    sml_number_t powerL1W;
    sml_number_t powerL2W;
    sml_number_t powerL3W;
    char manufacturer[8];       //e.g. "ESY", "APA"
    char id[32];                //meter number: DIN 43863-5 server id as printed on the meter (e.g. "1APA0112345678"), other printable ids as text, otherwise hex
} sml_meter_t;

/* -- Function Prototypes ------------------------------------------------- */

//unescape the payload of a complete raw frame (as delivered by sml_framer, incl. start and end sequence).
//payload may be the frame buffer itself (in place: the frame is destroyed)
//returns the payload length (without padding), or a negative SML_PARSE_ERROR_*
int sml_unescape(const uint8_t * frame, size_t len, uint8_t * payload, size_t size);

//parse a complete raw frame (with escape sequences). calls cb for each entry of each SML_GetList.Res.
//work: buffer for the unescaped payload (frame length is enough); may be the frame buffer itself (in place)
//returns the number of entries, or a negative SML_PARSE_ERROR_*
int sml_parse_frame(const uint8_t * frame, size_t len, uint8_t * work, size_t size, sml_entry_cb_t cb, void * arg);

//extract the meter values from a complete raw frame. returns like sml_parse_frame()
int sml_meter_decode(const uint8_t * frame, size_t len, uint8_t * work, size_t size, sml_meter_t * meter);

//format a number as decimal string (exact, trailing zeros removed, at most maxDecimals decimals: rounded half away from zero)
//returns the length; buffer size 32 is always enough
size_t sml_number_format(sml_number_t number, unsigned int maxDecimals, char * buffer, size_t size);


#ifdef __cplusplus
} /* end of extern "C" */
#endif

#endif
