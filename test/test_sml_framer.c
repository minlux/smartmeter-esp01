//-----------------------------------------------------------------------------
/*!
   \file
   \brief Host tests for sml_framer.

   Without arguments: unit tests with synthetic frames.
   With file arguments: feed each file (raw recording) into the framer, print the
   statistics and fail if a file contains no valid frame.
*/
//-----------------------------------------------------------------------------
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sml_framer.h"

static int failures;

#define CHECK(cond) do { if (!(cond)) { ++failures; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)


//build a frame from payload: escape aligned 1B 1B 1B 1B groups, pad, end sequence, CRC
static size_t build_frame(uint8_t * out, const uint8_t * payload, size_t len, int corruptCrc)
{
    size_t n = 0;
    memset(&out[n], 0x1B, 4); n += 4;
    memset(&out[n], 0x01, 4); n += 4;
    for (size_t i = 0; i < len; ++i)
    {
        out[n++] = payload[i];
        //an aligned escape sequence in the data must be escaped (doubled)
        if (((n % 4) == 0) && (memcmp(&out[n - 4], "\x1b\x1b\x1b\x1b", 4) == 0))
        {
            memset(&out[n], 0x1B, 4); n += 4;
        }
    }
    const uint8_t pad = (uint8_t)((4 - (n % 4)) % 4);
    for (uint8_t i = 0; i < pad; ++i) out[n++] = 0x00;
    memset(&out[n], 0x1B, 4); n += 4;
    out[n++] = 0x1A;
    out[n++] = pad;
    uint16_t crc = sml_crc16(out, n);
    if (corruptCrc) crc ^= 0x0001;
    out[n++] = (uint8_t)(crc & 0xFF);
    out[n++] = (uint8_t)(crc >> 8);
    return n;
}

//feed data, return the last event != NONE (and the number of events)
static sml_framer_event_t feed(sml_framer_t * f, const uint8_t * data, size_t len, int * events)
{
    sml_framer_event_t last = SML_FRAMER_NONE;
    if (events) *events = 0;
    for (size_t i = 0; i < len; ++i)
    {
        const sml_framer_event_t ev = sml_framer_put(f, data[i]);
        if (ev != SML_FRAMER_NONE)
        {
            last = ev;
            if (events) ++*events;
        }
    }
    return last;
}


static void test_crc(void)
{
    //check value of CRC-16/X-25
    CHECK(sml_crc16((const uint8_t *)"123456789", 9) == 0x906E);
}

static void test_simple_frame(void)
{
    uint8_t buf[256], frame[256];
    sml_framer_t f;
    sml_framer_init(&f, buf, sizeof(buf));
    const uint8_t payload[] = { 0x76, 0x05, 0x01, 0x02, 0x03, 0x04, 0x62, 0x00 }; //8 bytes: no padding
    const size_t n = build_frame(frame, payload, sizeof(payload), 0);
    int events;
    CHECK(feed(&f, frame, n, &events) == SML_FRAMER_FRAME_OK);
    CHECK(events == 1);
    CHECK(f.len == n);
    CHECK(memcmp(f.buf, frame, n) == 0);
    CHECK(!sml_framer_in_frame(&f));
}

static void test_padding_and_garbage(void)
{
    uint8_t buf[256], stream[512];
    sml_framer_t f;
    sml_framer_init(&f, buf, sizeof(buf));
    //garbage incl. partial start sequences before the frame
    const uint8_t garbage[] = { 0x00, 0x1B, 0x1B, 0x01, 0x1B, 0x1B, 0x1B, 0x1B, 0x1B, 0x01, 0x01, 0xFF, 0x1B, 0x1B, 0x1B };
    size_t n = sizeof(garbage);
    memcpy(stream, garbage, n);
    const uint8_t payload[] = { 0x01, 0x02, 0x03, 0x04, 0x05 }; //5 bytes: 3 padding bytes
    const size_t len = build_frame(&stream[n], payload, sizeof(payload), 0);
    CHECK(stream[n + len - 3] == 3); //padding
    n += len;
    int events;
    CHECK(feed(&f, stream, n, &events) == SML_FRAMER_FRAME_OK);
    CHECK(events == 1);
    CHECK(f.len == len);
}

static void test_start_after_5_esc(void)
{
    //1B x5 followed by 01 x4: the start sequence begins with the second 1B
    uint8_t buf[256], stream[256];
    sml_framer_t f;
    sml_framer_init(&f, buf, sizeof(buf));
    stream[0] = 0x1B;
    const uint8_t payload[] = { 0xAA, 0xBB, 0xCC, 0xDD };
    const size_t len = build_frame(&stream[1], payload, sizeof(payload), 0);
    CHECK(feed(&f, stream, len + 1, NULL) == SML_FRAMER_FRAME_OK);
    CHECK(f.len == len);
}

static void test_escaped_data(void)
{
    uint8_t buf[256], frame[256];
    sml_framer_t f;
    sml_framer_init(&f, buf, sizeof(buf));
    //aligned 1B 1B 1B 1B in the data (escaped by the builder) and an unaligned one (not escaped)
    const uint8_t payload[] = { 0x1B, 0x1B, 0x1B, 0x1B, 0x00, 0x1B, 0x1B, 0x1B, 0x1B, 0x00, 0x00, 0x00 };
    const size_t n = build_frame(frame, payload, sizeof(payload), 0);
    CHECK(n == 8 + 8 + 8 + 8); //start + escaped group + 2 data groups + end
    CHECK(feed(&f, frame, n, NULL) == SML_FRAMER_FRAME_OK);
    CHECK(f.len == n);
}

static void test_crc_error(void)
{
    uint8_t buf[256], frame[256];
    sml_framer_t f;
    sml_framer_init(&f, buf, sizeof(buf));
    const uint8_t payload[] = { 0x01, 0x02, 0x03 };
    const size_t n = build_frame(frame, payload, sizeof(payload), 1);
    CHECK(feed(&f, frame, n, NULL) == SML_FRAMER_FRAME_CRC_ERROR);
    CHECK(f.len == n);

    //next valid frame is detected
    const size_t m = build_frame(frame, payload, sizeof(payload), 0);
    CHECK(feed(&f, frame, m, NULL) == SML_FRAMER_FRAME_OK);
}

static void test_restart_on_start_sequence(void)
{
    uint8_t buf[256], stream[512];
    sml_framer_t f;
    sml_framer_init(&f, buf, sizeof(buf));
    //truncated frame: start + 1 data group, then a complete frame
    size_t n = 0;
    memset(&stream[n], 0x1B, 4); n += 4;
    memset(&stream[n], 0x01, 4); n += 4;
    memset(&stream[n], 0x42, 4); n += 4;
    const uint8_t payload[] = { 0x01, 0x02, 0x03, 0x04 };
    const size_t len = build_frame(&stream[n], payload, sizeof(payload), 0);
    n += len;
    int events;
    CHECK(feed(&f, stream, n, &events) == SML_FRAMER_FRAME_OK);
    CHECK(events == 1);
    CHECK(f.len == len);
}

static void test_invalid_escape(void)
{
    uint8_t buf[256];
    sml_framer_t f;
    sml_framer_init(&f, buf, sizeof(buf));
    const uint8_t stream[] = { 0x1B, 0x1B, 0x1B, 0x1B, 0x01, 0x01, 0x01, 0x01, 0x1B, 0x1B, 0x1B, 0x1B, 0x55, 0x55, 0x55, 0x55 };
    CHECK(feed(&f, stream, sizeof(stream), NULL) == SML_FRAMER_FRAME_ERROR);
    CHECK(!sml_framer_in_frame(&f));

    //invalid padding (> 3)
    const uint8_t stream2[] = { 0x1B, 0x1B, 0x1B, 0x1B, 0x01, 0x01, 0x01, 0x01, 0x1B, 0x1B, 0x1B, 0x1B, 0x1A, 0x04, 0x00, 0x00 };
    CHECK(feed(&f, stream2, sizeof(stream2), NULL) == SML_FRAMER_FRAME_ERROR);
}

static void test_overflow(void)
{
    uint8_t buf[32], frame[256];
    sml_framer_t f;
    sml_framer_init(&f, buf, sizeof(buf));
    uint8_t payload[64];
    memset(payload, 0x11, sizeof(payload));
    size_t n = build_frame(frame, payload, sizeof(payload), 0);
    int events;
    CHECK(feed(&f, frame, n, &events) == SML_FRAMER_FRAME_ERROR);
    CHECK(events == 1);

    //a frame that fits is still detected afterwards
    n = build_frame(frame, payload, 8, 0);
    CHECK(n <= sizeof(buf));
    CHECK(feed(&f, frame, n, NULL) == SML_FRAMER_FRAME_OK);
}

static void test_lost_bytes(void)
{
    //a frame with a lost byte (no longer 4 byte aligned), followed by a valid frame
    uint8_t buf[256], stream[512];
    sml_framer_t f;
    sml_framer_init(&f, buf, sizeof(buf));
    const uint8_t payload[] = { 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C };
    size_t n = build_frame(stream, payload, sizeof(payload), 0);
    memmove(&stream[10], &stream[11], n - 11); //drop one data byte
    n -= 1;
    const size_t len = build_frame(&stream[n], payload, sizeof(payload), 0);
    int events;
    CHECK(feed(&f, stream, n + len, &events) == SML_FRAMER_FRAME_OK);
    CHECK(events == 2); //error (resync) + ok
    CHECK(f.len == len);
}

static void test_reset(void)
{
    uint8_t buf[256], frame[256];
    sml_framer_t f;
    sml_framer_init(&f, buf, sizeof(buf));
    const uint8_t payload[] = { 0x01, 0x02, 0x03, 0x04 };
    const size_t n = build_frame(frame, payload, sizeof(payload), 0);
    feed(&f, frame, 10, NULL);
    CHECK(sml_framer_in_frame(&f));
    sml_framer_reset(&f);
    CHECK(!sml_framer_in_frame(&f));
    CHECK(feed(&f, &frame[10], n - 10, NULL) == SML_FRAMER_NONE); //rest of the frame: no start sequence
    CHECK(feed(&f, frame, n, NULL) == SML_FRAMER_FRAME_OK);
}


static int test_dump(const char * path)
{
    FILE * fp = fopen(path, "rb");
    if (!fp)
    {
        printf("FAIL: can't open %s\n", path);
        return 1;
    }
    static uint8_t buf[2048];
    sml_framer_t f;
    sml_framer_init(&f, buf, sizeof(buf));
    unsigned int ok = 0, crc = 0, err = 0, bytes = 0, maxLen = 0;
    int c;
    while ((c = fgetc(fp)) != EOF)
    {
        ++bytes;
        switch (sml_framer_put(&f, (uint8_t)c))
        {
        case SML_FRAMER_FRAME_OK: ++ok; if (f.len > maxLen) maxLen = (unsigned int)f.len; break;
        case SML_FRAMER_FRAME_CRC_ERROR: ++crc; break;
        case SML_FRAMER_FRAME_ERROR: ++err; break;
        default: break;
        }
    }
    fclose(fp);
    printf("%s: %u bytes, %u ok (max. %u bytes), %u crc error, %u error\n", path, bytes, ok, maxLen, crc, err);
    return ok ? 0 : 1;
}


int main(int argc, char ** argv)
{
    if (argc > 1)
    {
        int result = 0;
        for (int i = 1; i < argc; ++i) result |= test_dump(argv[i]);
        return result;
    }

    test_crc();
    test_simple_frame();
    test_padding_and_garbage();
    test_start_after_5_esc();
    test_escaped_data();
    test_crc_error();
    test_restart_on_start_sequence();
    test_invalid_escape();
    test_overflow();
    test_lost_bytes();
    test_reset();

    printf("%s (%d failures)\n", failures ? "FAILED" : "OK", failures);
    return failures ? 1 : 0;
}
