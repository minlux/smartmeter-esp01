//-----------------------------------------------------------------------------
/*!
   \file
   \brief Host tests for sml_parser (TLV decoding, meter values, number format).

   Without arguments: unit tests (synthetic frames and test/data/easymeter_q3b.bin, path
   given by the define TEST_DATA_DIR).
   With arguments: dump mode, each file is framed and decoded, the values are printed.
   Fails, if a valid frame can't be parsed.
*/
//-----------------------------------------------------------------------------
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sml_framer.h"
#include "sml_parser.h"

static int failures;

#define CHECK(cond) do { if (!(cond)) { ++failures; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_STR(a, b) do { if (strcmp((a), (b)) != 0) { ++failures; printf("FAIL %s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__, (a), (b)); } } while (0)


static int contains(const uint8_t * data, size_t len, const uint8_t * pattern, size_t plen)
{
    for (size_t i = 0; (i + plen) <= len; ++i)
    {
        if (memcmp(&data[i], pattern, plen) == 0) return 1;
    }
    return 0;
}


//hex string (spaces allowed) to bytes
static size_t hex(uint8_t * out, const char * s)
{
    size_t n = 0;
    while (*s)
    {
        if (*s == ' ') { ++s; continue; }
        unsigned int b;
        sscanf(s, "%2x", &b);
        out[n++] = (uint8_t)b;
        s += 2;
    }
    return n;
}


//build a frame from payload: escape aligned 1B 1B 1B 1B groups, pad, end sequence, CRC
static size_t build_frame(uint8_t * out, const uint8_t * payload, size_t len)
{
    size_t n = 0;
    memset(&out[n], 0x1B, 4); n += 4;
    memset(&out[n], 0x01, 4); n += 4;
    for (size_t i = 0; i < len; ++i)
    {
        out[n++] = payload[i];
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
    const uint16_t crc = sml_crc16(out, n);
    out[n++] = (uint8_t)(crc & 0xFF);
    out[n++] = (uint8_t)(crc >> 8);
    return n;
}


//frame with one SML_GetList.Res message, containing the given entries (hex) of the valList
static size_t build_get_list_frame(uint8_t * out, unsigned int entries, const char * valList)
{
    char msg[4096];
    snprintf(msg, sizeof(msg),
        "76 03 6162 62 00 62 00 "                   //message: transactionId, groupNo, abortOnError
        "72 63 0701 "                               //messageBody: tag SML_GetList.Res
        "77 01 0B 0A014150410102030405 "          //clientId, serverId
        "07 0100620AFFFF 72 6201 650000000A "       //listName, actSensorTime (choice)
        "7%X %s "                                   //valList (max. 15 entries)
        "01 01 "                                    //listSignature, actGatewayTime
        "63 0000 00",                               //crc16, endOfSmlMsg
        entries & 0x0F, valList);
    uint8_t payload[2048];
    const size_t len = hex(payload, msg);
    return build_frame(out, payload, len);
}


static void format(sml_number_t n, unsigned int maxDecimals, char * buf)
{
    sml_number_format(n, maxDecimals, buf, 32);
}


static void test_number_format(void)
{
    char buf[32];
    format((sml_number_t){ 347496400536LL, -7 }, 4, buf); CHECK_STR(buf, "34749.6401");
    format((sml_number_t){ 347496400536LL, -7 }, 7, buf); CHECK_STR(buf, "34749.6400536");
    format((sml_number_t){ 2746081, -2 }, 4, buf); CHECK_STR(buf, "27460.81");
    format((sml_number_t){ 404275, -2 }, 1, buf); CHECK_STR(buf, "4042.8");
    format((sml_number_t){ 404275, -2 }, 0, buf); CHECK_STR(buf, "4043");
    format((sml_number_t){ -360, 0 }, 2, buf); CHECK_STR(buf, "-360");
    format((sml_number_t){ -5, -1 }, 0, buf); CHECK_STR(buf, "-1");      //half away from zero
    format((sml_number_t){ -4, -1 }, 0, buf); CHECK_STR(buf, "0");       //no "-0"
    format((sml_number_t){ 5, -3 }, 4, buf); CHECK_STR(buf, "0.005");
    format((sml_number_t){ 12, 2 }, 4, buf); CHECK_STR(buf, "1200");
    format((sml_number_t){ 0, 2 }, 4, buf); CHECK_STR(buf, "0");
    format((sml_number_t){ 1000, -3 }, 4, buf); CHECK_STR(buf, "1");
    format((sml_number_t){ 99995, -5 }, 4, buf); CHECK_STR(buf, "1");    //rounding carries into the integer part
    format((sml_number_t){ INT64_MIN, 0 }, 0, buf); CHECK_STR(buf, "-9223372036854775808");
}


static void test_get_list(void)
{
    static const char entries[] =
        //1-0:1.8.0, valTime as list (secIndex), Wh, scaler -1, unsigned 8 bytes
        "77 07 0100010800FF 01 72 6201 6500000001 62 1E 52 FF 69 0000000000BC614E 01 "
        //1-0:1.7.0 (before 16.7.0): must not win
        "77 07 0100010700FF 01 01 62 1B 52 00 53 0001 01 "
        //1-0:16.7.0, W, signed -360
        "77 07 0100100700FF 01 01 62 1B 52 00 55 FFFFFE98 01 "
        //1-0:1.7.0 (after 16.7.0): must not win either
        "77 07 0100010700FF 01 01 62 1B 52 00 53 0002 01 "
        //1-0:2.8.0 with wrong unit (W): ignored
        "77 07 0100020800FF 01 01 62 1B 52 00 62 05 01 "
        //public key 129-129:199.130.5, 48 bytes (multi-byte TL 83 02)
        "77 07 8181C78205FF 01 01 01 01 8302 "
        "000102030405060708090A0B0C0D0E0F101112131415161718191A1B1C1D1E1F202122232425262728292A2B2C2D2E2F 01 "
        //manufacturer
        "77 07 8181C78203FF 01 01 01 01 04 415041 01 "
        //1-0:96.1.0 server id (DIN 43863-5)
        "77 07 0100600100FF 01 01 01 01 0B 0A014150410102030405 01 "
        //1-0:36.7.0 L1, scaler -2
        "77 07 0100240700FF 01 01 62 1B 52 FE 54 00 30 39 01";
    uint8_t frame[2048], work[2048];
    const size_t n = build_get_list_frame(frame, 9, entries);
    sml_meter_t m;
    CHECK(sml_meter_decode(frame, n, work, sizeof(work), &m) == 9);
    CHECK(m.present == (SML_METER_IMPORT | SML_METER_POWER | SML_METER_POWER_L1 | SML_METER_MANUFACTURER | SML_METER_ID));
    CHECK((m.importKwh.m == 12345678) && (m.importKwh.e == -4));
    CHECK((m.powerW.m == -360) && (m.powerW.e == 0));
    CHECK((m.powerL1W.m == 12345) && (m.powerL1W.e == -2));
    CHECK_STR(m.manufacturer, "APA");
    CHECK_STR(m.id, "1APA0133752069"); //block 01, number 0x02030405 = 33752069
    char buf[32];
    format(m.importKwh, 4, buf); CHECK_STR(buf, "1234.5678");

    //1.7.0 only: is used as power
    const size_t n2 = build_get_list_frame(frame, 1, "77 07 0100010700FF 01 01 62 1B 52 FE 55 00062B33 01");
    CHECK(sml_meter_decode(frame, n2, work, sizeof(work), &m) == 1);
    CHECK((m.present == SML_METER_POWER) && (m.powerW.m == 404275) && (m.powerW.e == -2));
}


static void test_escaped_payload(void)
{
    //value with 1B 1B 1B 1B at an aligned position: escaped in the frame, must be unescaped
    //(the value is placed so that the 1B group starts at frame offset 68, i.e. aligned)
    uint8_t frame[256], work[256];
    const size_t n = build_get_list_frame(frame, 1, "77 07 0100010800FF 01 01 62 1E 52 00 69 000000001B1B1B1B 01");
    CHECK(contains(frame, n, (const uint8_t *)"\x1b\x1b\x1b\x1b\x1b\x1b\x1b\x1b", 8));
    sml_meter_t m;
    CHECK(sml_meter_decode(frame, n, work, sizeof(work), &m) == 1);
    CHECK((m.present == SML_METER_IMPORT) && (m.importKwh.m == 0x1B1B1B1BLL) && (m.importKwh.e == -3));
}


static void test_errors(void)
{
    uint8_t frame[256], work[256];
    sml_meter_t m;
    //list with fewer elements than announced: the message runs out of data
    size_t n = build_get_list_frame(frame, 2, "77 07 0100010800FF 01 01 62 1E 52 00 62 05 01");
    CHECK(sml_meter_decode(frame, n, work, sizeof(work), &m) == SML_PARSE_ERROR_FORMAT);
    CHECK(m.present == 0); //no partial results
    //TL longer than the data
    n = build_get_list_frame(frame, 1, "77 07 0100010800FF 01 01 62 1E 52 00 6F 05 01");
    CHECK(sml_meter_decode(frame, n, work, sizeof(work), &m) < 0);
    //work buffer too small
    n = build_get_list_frame(frame, 1, "77 07 0100010800FF 01 01 62 1E 52 00 62 05 01");
    CHECK(sml_meter_decode(frame, n, work, 16, &m) == SML_PARSE_ERROR_BUFFER);
    //no frame
    CHECK(sml_meter_decode(work, 4, work, sizeof(work), &m) == SML_PARSE_ERROR_FRAME);
    //deep nesting of lists is limited (no stack overflow)
    uint8_t payload[600];
    size_t len = hex(payload, "76 03 6162 62 00 62 00 72 63 0101 ");
    for (int i = 0; i < 100; ++i) payload[len++] = 0x71;
    payload[len++] = 0x01;
    n = build_frame(frame, payload, len);
    static uint8_t big[1024];
    CHECK(sml_meter_decode(frame, n, big, sizeof(big), &m) == SML_PARSE_ERROR_FORMAT);
}


//frame all valid frames of a file, decode each; return the number of frames, the values of the first
static int decode_file(const char * path, sml_meter_t * first, int verbose)
{
    FILE * fp = fopen(path, "rb");
    if (!fp)
    {
        printf("FAIL: can't open %s\n", path);
        ++failures;
        return 0;
    }
    static uint8_t buf[2048], work[2048];
    sml_framer_t f;
    sml_framer_init(&f, buf, sizeof(buf));
    int frames = 0;
    int c;
    while ((c = fgetc(fp)) != EOF)
    {
        if (sml_framer_put(&f, (uint8_t)c) != SML_FRAMER_FRAME_OK) continue;
        sml_meter_t m;
        const int entries = sml_meter_decode(f.buf, f.len, work, sizeof(work), &m);
        if (entries < 0)
        {
            printf("FAIL %s: frame %d: parse error %d\n", path, frames + 1, entries);
            ++failures;
        }
        if ((frames == 0) && first) *first = m;
        if (verbose)
        {
            char a[32], b[32], p[32];
            sml_number_format(m.importKwh, 4, a, sizeof(a));
            sml_number_format(m.exportKwh, 4, b, sizeof(b));
            sml_number_format(m.powerW, 2, p, sizeof(p));
            printf("%s: frame %d: %d entries, present 0x%03x, import %s kWh, export %s kWh, power %s W, %s %s\n",
                path, frames + 1, entries, (unsigned)m.present,
                (m.present & SML_METER_IMPORT) ? a : "-", (m.present & SML_METER_EXPORT) ? b : "-",
                (m.present & SML_METER_POWER) ? p : "-", m.manufacturer, m.id);
        }
        ++frames;
    }
    fclose(fp);
    return frames;
}


static void test_easymeter(void)
{
    sml_meter_t m;
    CHECK(decode_file(TEST_DATA_DIR "/easymeter_q3b.bin", &m, 0) == 5);
    CHECK(m.present == (SML_METER_IMPORT | SML_METER_IMPORT_T1 | SML_METER_IMPORT_T2 | SML_METER_POWER |
                        SML_METER_MANUFACTURER | SML_METER_ID));
    char buf[32];
    format(m.importKwh, 4, buf);   CHECK_STR(buf, "34749.6401");
    format(m.importKwh, 7, buf);   CHECK_STR(buf, "34749.6400536");
    format(m.importT1Kwh, 4, buf); CHECK_STR(buf, "27460.81");
    format(m.importT2Kwh, 4, buf); CHECK_STR(buf, "7288.83");
    format(m.powerW, 2, buf);      CHECK_STR(buf, "4042.75");
    CHECK_STR(m.manufacturer, "ESY");
    CHECK_STR(m.id, "999999999"); //anonymized
}


int main(int argc, char ** argv)
{
    if (argc > 1)
    {
        for (int i = 1; i < argc; ++i)
        {
            if (decode_file(argv[i], NULL, 1) == 0)
            {
                printf("FAIL %s: no valid frame\n", argv[i]);
                ++failures;
            }
        }
        return failures ? 1 : 0;
    }

    test_number_format();
    test_get_list();
    test_escaped_payload();
    test_errors();
    test_easymeter();

    printf("%s (%d failures)\n", failures ? "FAILED" : "OK", failures);
    return failures ? 1 : 0;
}
