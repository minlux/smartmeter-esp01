//-----------------------------------------------------------------------------
/*!
   \file
   \brief SML transport protocol version 1: frame detection in a byte stream.
*/
//-----------------------------------------------------------------------------

/* -- Includes ------------------------------------------------------------ */
#include <string.h>
#include "sml_framer.h"


/* -- Defines ------------------------------------------------------------- */
#define SML_ESC     (0x1B)
#define SML_START   (0x01)
#define SML_END     (0x1A)
#define SML_START_SEQUENCE_LEN  (8u)


/* -- Implementation ------------------------------------------------------ */

uint16_t sml_crc16(const uint8_t * data, size_t len)
{
    uint16_t crc = 0xFFFFu;
    while (len--)
    {
        crc ^= *data++;
        for (unsigned int i = 0; i < 8u; ++i)
        {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0x8408u) : (crc >> 1);
        }
    }
    return crc ^ 0xFFFFu;
}


void sml_framer_init(sml_framer_t * framer, uint8_t * buffer, size_t size)
{
    memset(framer, 0, sizeof(*framer));
    framer->buf = buffer;
    framer->size = size;
}


void sml_framer_reset(sml_framer_t * framer)
{
    framer->len = 0;
    framer->inFrame = 0;
    framer->match = 0;
    framer->escape = 0;
}


static int is_group(const uint8_t * p, uint8_t value)
{
    return (p[0] == value) && (p[1] == value) && (p[2] == value) && (p[3] == value);
}


//start a new frame: buffer contains the start sequence only
static void start_frame(sml_framer_t * framer)
{
    memset(&framer->buf[0], SML_ESC, 4);
    memset(&framer->buf[4], SML_START, 4);
    framer->len = SML_START_SEQUENCE_LEN;
    framer->inFrame = 1;
    framer->match = 0;
    framer->escape = 0;
}


//match the start sequence 1B 1B 1B 1B 01 01 01 01 byte by byte. returns 1, if the sequence is complete
static int match_start(sml_framer_t * framer, uint8_t byte)
{
    const uint8_t expected = (framer->match < 4u) ? SML_ESC : SML_START;
    if (byte == expected)
    {
        if (++framer->match >= SML_START_SEQUENCE_LEN)
        {
            framer->match = 0;
            return 1;
        }
    }
    else if (byte == SML_ESC)
    {
        //mismatch, but this ESC may be part of a new start sequence:
        //after 4 ESC (match == 4), the last 4 bytes are still ESC. otherwise it's the first ESC.
        framer->match = (framer->match == 4u) ? 4u : 1u;
    }
    else
    {
        framer->match = 0;
    }
    return 0;
}

//searching for the start sequence
static void search_start(sml_framer_t * framer, uint8_t byte)
{
    if (match_start(framer, byte))
    {
        start_frame(framer);
    }
}


sml_framer_event_t sml_framer_put(sml_framer_t * framer, uint8_t byte)
{
    if (!framer->inFrame)
    {
        search_start(framer, byte);
        return SML_FRAMER_NONE;
    }

    if ((framer->len >= framer->size) || (framer->size < SML_START_SEQUENCE_LEN))
    {
        framer->inFrame = 0; //buffer overflow: keep the partial frame for diagnosis
        framer->match = 0;
        search_start(framer, byte);
        return SML_FRAMER_FRAME_ERROR;
    }
    framer->buf[framer->len++] = byte;

    //a start sequence, that is not 4 byte aligned to the current frame: bytes got lost, the current frame is
    //broken. start over with the new frame. (an aligned start sequence is handled by the escape logic below,
    //because it may also be escaped data 1B 1B 1B 1B, followed by data 01 01 01 01)
    if (match_start(framer, byte) && ((framer->len % 4u) != 0))
    {
        start_frame(framer);
        return SML_FRAMER_FRAME_ERROR;
    }

    //evaluate complete 4 byte groups only
    if (((framer->len - SML_START_SEQUENCE_LEN) % 4u) != 0)
    {
        return SML_FRAMER_NONE;
    }
    const uint8_t * const group = &framer->buf[framer->len - 4u];

    if (!framer->escape)
    {
        framer->escape = is_group(group, SML_ESC);
        return SML_FRAMER_NONE;
    }

    //previous group was an escape sequence
    framer->escape = 0;
    if (is_group(group, SML_ESC))
    {
        return SML_FRAMER_NONE; //escaped data
    }
    if (is_group(group, SML_START))
    {
        start_frame(framer); //new start sequence: drop the current frame and start over
        return SML_FRAMER_NONE;
    }

    framer->inFrame = 0; //the frame ends here (valid or not)
    framer->match = 0;
    if ((group[0] == SML_END) && (group[1] <= 3u))
    {
        const uint16_t crc = sml_crc16(framer->buf, framer->len - 2u);
        const uint16_t received = (uint16_t)group[2] | ((uint16_t)group[3] << 8); //little endian
        return (crc == received) ? SML_FRAMER_FRAME_OK : SML_FRAMER_FRAME_CRC_ERROR;
    }
    return SML_FRAMER_FRAME_ERROR; //unknown escape sequence or invalid padding
}
