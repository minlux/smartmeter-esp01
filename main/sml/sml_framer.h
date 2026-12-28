//-----------------------------------------------------------------------------
/*!
   \file
   \brief SML transport protocol version 1: frame detection in a byte stream.

   A frame looks like this (all on 4 byte boundaries, relative to the start):

      1B 1B 1B 1B  01 01 01 01   start sequence
      ...                        data; 1B 1B 1B 1B inside the data is escaped as 1B 1B 1B 1B 1B 1B 1B 1B
      00 ...                     0..3 padding bytes, so that the end sequence is 4 byte aligned
      1B 1B 1B 1B  1A pp cc cc   end sequence: pp = number of padding bytes, cc cc = CRC16 (little endian)

   The CRC (CRC-16/X-25) covers the whole frame, from the start sequence up to and including pp.
   The framer keeps the raw frame (with escape sequences) in the buffer given to sml_framer_init().

   Platform independent: no dependencies to the SDK (unit tests run on the host).
*/
//-----------------------------------------------------------------------------
#ifndef _SML_FRAMER_H_
#define _SML_FRAMER_H_

/* -- Includes ------------------------------------------------------------ */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* -- Defines ------------------------------------------------------------- */

/* -- Types --------------------------------------------------------------- */
typedef enum
{
    SML_FRAMER_NONE = 0,        //no complete frame (yet)
    SML_FRAMER_FRAME_OK,        //valid frame in the buffer
    SML_FRAMER_FRAME_CRC_ERROR, //complete frame in the buffer, but CRC doesn't match
    SML_FRAMER_FRAME_ERROR,     //invalid frame: buffer overflow, invalid escape sequence or padding (partial frame in the buffer),
                                //or lost bytes (unaligned start sequence; the buffer holds the start of the next frame already)
} sml_framer_event_t;

typedef struct
{
    uint8_t * buf;      //frame buffer
    size_t size;        //size of the frame buffer
    size_t len;         //number of bytes in the buffer (the frame, after an event)
    uint8_t inFrame;    //0: searching for start sequence; 1: receiving a frame
    uint8_t match;      //searching: number of matched bytes of the start sequence
    uint8_t escape;     //in frame: last 4 byte group was an escape sequence
} sml_framer_t;

/* -- Global Variables ---------------------------------------------------- */

/* -- Function Prototypes ------------------------------------------------- */

//CRC-16/X-25 (as used by SML): poly 0x1021 (reflected 0x8408), init 0xFFFF, xorout 0xFFFF
uint16_t sml_crc16(const uint8_t * data, size_t len);

//buffer must be large enough for the biggest frame expected (incl. escape sequences), e.g. 1024 bytes
void sml_framer_init(sml_framer_t * framer, uint8_t * buffer, size_t size);

//drop a partially received frame and search for the next start sequence (e.g. on a gap in the byte stream)
void sml_framer_reset(sml_framer_t * framer);

//feed one received byte. on an event other than SML_FRAMER_NONE, the frame is in framer->buf (framer->len bytes).
//it stays valid until the next call of sml_framer_put().
sml_framer_event_t sml_framer_put(sml_framer_t * framer, uint8_t byte);

//1, if a frame is currently being received
static inline int sml_framer_in_frame(const sml_framer_t * framer)
{
    return framer->inFrame;
}


#ifdef __cplusplus
} /* end of extern "C" */
#endif

#endif
