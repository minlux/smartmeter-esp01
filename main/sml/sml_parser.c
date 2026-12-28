//-----------------------------------------------------------------------------
/*!
   \file
   \brief SML parser: TLV decoding of a complete, CRC-checked SML frame and extraction of
          the meter values (OBIS). See sml_parser.h.
*/
//-----------------------------------------------------------------------------

/* -- Includes ------------------------------------------------------------ */
#include <string.h>
#include "sml_parser.h"


/* -- Defines ------------------------------------------------------------- */
#define SML_TYPE_OCTETS         (0u)
#define SML_TYPE_BOOL           (4u)
#define SML_TYPE_SIGNED         (5u)
#define SML_TYPE_UNSIGNED       (6u)
#define SML_TYPE_LIST           (7u)

#define SML_TAG_GET_LIST_RES    (0x00000701u)
#define SML_MAX_DEPTH           (8u)        //nesting of lists, which are skipped


/* -- Types --------------------------------------------------------------- */
typedef struct
{
    const uint8_t * p;
    const uint8_t * end;
} cursor_t;

typedef struct
{
    sml_value_type_t type;
    int64_t i;
    uint64_t u;
    const uint8_t * octets;
    size_t octetsLen;
} scalar_t;

typedef struct
{
    sml_meter_t * meter;
    bool powerFrom16;   //power was taken from 16.7.0 (preferred over 1.7.0)
} decode_ctx_t;


/* -- Implementation ------------------------------------------------------ */

static bool is_esc(const uint8_t * p)
{
    return (p[0] == 0x1B) && (p[1] == 0x1B) && (p[2] == 0x1B) && (p[3] == 0x1B);
}


int sml_unescape(const uint8_t * frame, size_t len, uint8_t * payload, size_t size)
{
    static const uint8_t version[4] = { 0x01, 0x01, 0x01, 0x01 };
    if ((len < 16) || !is_esc(frame) || (memcmp(&frame[4], version, 4) != 0)) return SML_PARSE_ERROR_FRAME;

    size_t n = 0;
    size_t i = 8;
    while ((i + 4) <= len)
    {
        if (is_esc(&frame[i]))
        {
            if ((i + 8) > len) return SML_PARSE_ERROR_FRAME;
            if (is_esc(&frame[i + 4])) //escaped data: 4 x 0x1B
            {
                if ((n + 4) > size) return SML_PARSE_ERROR_BUFFER;
                memmove(&payload[n], &frame[i], 4);
                n += 4;
                i += 8;
                continue;
            }
            if (frame[i + 4] == 0x1A) //end: 1A, number of padding bytes, CRC
            {
                const size_t pad = frame[i + 5];
                if ((pad > 3) || (pad > n)) return SML_PARSE_ERROR_FRAME;
                return (int)(n - pad);
            }
            return SML_PARSE_ERROR_FRAME;
        }
        if ((n + 4) > size) return SML_PARSE_ERROR_BUFFER;
        memmove(&payload[n], &frame[i], 4); //payload may be the frame buffer itself (n <= i)
        n += 4;
        i += 4;
    }
    return SML_PARSE_ERROR_FRAME;
}


//read a TL field. type: 0..7, len: number of elements (list) or bytes incl. TL bytes, hdr: number of TL bytes
static bool read_tl(cursor_t * c, uint8_t * type, size_t * len, size_t * hdr)
{
    if (c->p >= c->end) return false;
    uint8_t b = c->p[0];
    *type = (uint8_t)((b >> 4) & 0x07u);
    size_t l = b & 0x0Fu;
    size_t h = 1;
    while (b & 0x80u)
    {
        if (((c->p + h) >= c->end) || (h >= 4)) return false;
        b = c->p[h++];
        l = (l << 4) | (b & 0x0Fu);
    }
    c->p += h;
    *len = l;
    *hdr = h;
    return true;
}


//skip one element (incl. all children of a list)
static bool skip_element(cursor_t * c, unsigned int depth)
{
    uint8_t type;
    size_t len, hdr;
    if (!read_tl(c, &type, &len, &hdr)) return false;
    if (type == SML_TYPE_LIST)
    {
        if (depth >= SML_MAX_DEPTH) return false;
        for (size_t i = 0; i < len; ++i)
        {
            if (!skip_element(c, depth + 1)) return false;
        }
        return true;
    }
    if ((len == 0) && (hdr == 1) && (type == SML_TYPE_OCTETS)) return true; //0x00: end of message
    if (len < hdr) return false;
    const size_t dataLen = len - hdr;
    if (dataLen > (size_t)(c->end - c->p)) return false;
    c->p += dataLen;
    return true;
}


//read a scalar element (octets, bool, int). a list is skipped (type NONE), 0x01 gives type NONE
static bool read_scalar(cursor_t * c, scalar_t * v)
{
    memset(v, 0, sizeof(*v));
    const cursor_t start = *c;
    uint8_t type;
    size_t len, hdr;
    if (!read_tl(c, &type, &len, &hdr)) return false;
    if (type == SML_TYPE_LIST)
    {
        *c = start;
        return skip_element(c, 0);
    }
    if (len < hdr) return false; //0x00 (end of message) is not expected here
    const size_t dataLen = len - hdr;
    if (dataLen > (size_t)(c->end - c->p)) return false;
    const uint8_t * const data = c->p;
    c->p += dataLen;
    if (dataLen == 0) return true; //0x01: not present

    switch (type)
    {
    case SML_TYPE_OCTETS:
        v->type = SML_VALUE_OCTETS;
        v->octets = data;
        v->octetsLen = dataLen;
        break;
    case SML_TYPE_BOOL:
        v->type = SML_VALUE_BOOL;
        v->i = (data[0] != 0);
        break;
    case SML_TYPE_SIGNED:
    case SML_TYPE_UNSIGNED:
    {
        if (dataLen > 8) return false;
        uint64_t u = 0;
        for (size_t i = 0; i < dataLen; ++i) u = (u << 8) | data[i];
        if (type == SML_TYPE_SIGNED)
        {
            if ((dataLen < 8) && (data[0] & 0x80u)) u |= ~(uint64_t)0 << (8u * dataLen); //sign extension
            v->type = SML_VALUE_SIGNED;
            v->i = (int64_t)u;
        }
        else
        {
            v->type = SML_VALUE_UNSIGNED;
            v->u = u;
        }
        break;
    }
    default: //unknown type: ignore
        break;
    }
    return true;
}


//read a list TL, returns the number of elements (or -1, if it is not a list)
static int read_list(cursor_t * c)
{
    uint8_t type;
    size_t len, hdr;
    if (!read_tl(c, &type, &len, &hdr) || (type != SML_TYPE_LIST)) return -1;
    return (int)len;
}


static bool skip_elements(cursor_t * c, int count)
{
    for (int i = 0; i < count; ++i)
    {
        if (!skip_element(c, 1)) return false;
    }
    return true;
}


//SML_ListEntry: objName, status, valTime, unit, scaler, value, valueSignature
static bool parse_entry(cursor_t * c, sml_entry_cb_t cb, void * arg)
{
    const int count = read_list(c);
    if (count < 6) return false;

    sml_entry_t entry;
    memset(&entry, 0, sizeof(entry));
    scalar_t v;
    if (!read_scalar(c, &v)) return false; //objName
    if (v.type == SML_VALUE_OCTETS) memcpy(entry.obis, v.octets, (v.octetsLen < 6) ? v.octetsLen : 6);
    if (!skip_element(c, 1)) return false; //status
    if (!skip_element(c, 1)) return false; //valTime
    if (!read_scalar(c, &v)) return false; //unit
    if (v.type == SML_VALUE_UNSIGNED) entry.unit = (uint8_t)v.u;
    if (!read_scalar(c, &v)) return false; //scaler
    if (v.type == SML_VALUE_SIGNED) entry.scaler = (int8_t)v.i;
    if (!read_scalar(c, &v)) return false; //value
    entry.type = v.type;
    entry.i = v.i;
    entry.u = v.u;
    entry.octets = v.octets;
    entry.octetsLen = v.octetsLen;
    if (!skip_elements(c, count - 6)) return false; //valueSignature (and more)

    if (cb) cb(arg, &entry);
    return true;
}


//SML_GetList.Res: clientId, serverId, listName, actSensorTime, valList, listSignature, actGatewayTime
static int parse_get_list_res(cursor_t * c, sml_entry_cb_t cb, void * arg)
{
    const int count = read_list(c);
    if (count < 5) return -1;
    if (!skip_elements(c, 4)) return -1;
    const int entries = read_list(c); //valList
    if (entries < 0) return -1;
    for (int i = 0; i < entries; ++i)
    {
        if (!parse_entry(c, cb, arg)) return -1;
    }
    if (!skip_elements(c, count - 5)) return -1;
    return entries;
}


//SML message: transactionId, groupNo, abortOnError, messageBody (tag, body), crc16, endOfSmlMsg
static int parse_message(cursor_t * c, sml_entry_cb_t cb, void * arg)
{
    const int count = read_list(c);
    if (count < 4) return -1;
    if (!skip_elements(c, 3)) return -1;
    if (read_list(c) != 2) return -1; //messageBody
    scalar_t tag;
    if (!read_scalar(c, &tag) || (tag.type != SML_VALUE_UNSIGNED)) return -1;
    int entries = 0;
    if (tag.u == SML_TAG_GET_LIST_RES)
    {
        entries = parse_get_list_res(c, cb, arg);
        if (entries < 0) return -1;
    }
    else if (!skip_element(c, 1))
    {
        return -1;
    }
    if (!skip_elements(c, count - 4)) return -1; //crc16, endOfSmlMsg
    return entries;
}


int sml_parse_frame(const uint8_t * frame, size_t len, uint8_t * work, size_t size, sml_entry_cb_t cb, void * arg)
{
    const int n = sml_unescape(frame, len, work, size);
    if (n < 0) return n;

    cursor_t c = { work, work + n };
    int entries = 0;
    while (c.p < c.end)
    {
        if (c.p[0] == 0x00) //fill byte
        {
            ++c.p;
            continue;
        }
        const int e = parse_message(&c, cb, arg);
        if (e < 0) return SML_PARSE_ERROR_FORMAT;
        entries += e;
    }
    return entries;
}


/* -- Meter values -------------------------------------------------------- */

static bool to_number(const sml_entry_t * entry, int8_t exponentShift, sml_number_t * number)
{
    if (entry->type == SML_VALUE_SIGNED)
    {
        number->m = entry->i;
    }
    else if ((entry->type == SML_VALUE_UNSIGNED) && (entry->u <= (uint64_t)INT64_MAX))
    {
        number->m = (int64_t)entry->u;
    }
    else
    {
        return false;
    }
    number->e = (int8_t)(entry->scaler + exponentShift);
    return true;
}


static void set_energy(decode_ctx_t * ctx, const sml_entry_t * entry, sml_number_t * dst, uint32_t flag)
{
    if ((entry->unit == SML_UNIT_WATT_HOUR) && to_number(entry, -3, dst)) ctx->meter->present |= flag; //Wh -> kWh
}


static void set_power(decode_ctx_t * ctx, const sml_entry_t * entry, sml_number_t * dst, uint32_t flag)
{
    if ((entry->unit == SML_UNIT_WATT) && to_number(entry, 0, dst)) ctx->meter->present |= flag;
}


static void set_text(char * dst, size_t size, const uint8_t * src, size_t len)
{
    bool printable = (len > 0);
    for (size_t i = 0; i < len; ++i)
    {
        if ((src[i] < 0x20) || (src[i] > 0x7E) || (src[i] == '"') || (src[i] == '\\')) printable = false; //safe for JSON
    }
    size_t n = 0;
    if (printable)
    {
        for (size_t i = 0; (i < len) && ((n + 1) < size); ++i) dst[n++] = (char)src[i];
    }
    else
    {
        static const char digits[] = "0123456789abcdef";
        for (size_t i = 0; (i < len) && ((n + 2) < size); ++i)
        {
            dst[n++] = digits[src[i] >> 4];
            dst[n++] = digits[src[i] & 0x0F];
        }
    }
    dst[n] = 0;
}


static bool is_upper(uint8_t c)
{
    return (c >= 'A') && (c <= 'Z');
}


//meter number: a server id according to DIN 43863-5 (10 bytes: 0x0A, medium, 3 letters manufacturer,
//fabrication block, 4 bytes number) is shown as printed on the meter (e.g. "1APA0112345678"),
//other printable ids as text, anything else as hex
static void set_id(char * dst, size_t size, const uint8_t * src, size_t len)
{
    if ((len == 10) && (src[0] == 0x0A) && (src[1] <= 9) && is_upper(src[2]) && is_upper(src[3]) && is_upper(src[4]) &&
        (src[5] <= 99) && (size >= 15))
    {
        uint32_t number = ((uint32_t)src[6] << 24) | ((uint32_t)src[7] << 16) | ((uint32_t)src[8] << 8) | src[9];
        if (number <= 99999999u)
        {
            size_t n = 0;
            dst[n++] = (char)('0' + src[1]);
            dst[n++] = (char)src[2];
            dst[n++] = (char)src[3];
            dst[n++] = (char)src[4];
            dst[n++] = (char)('0' + (src[5] / 10u));
            dst[n++] = (char)('0' + (src[5] % 10u));
            for (int i = 7; i >= 0; --i)
            {
                dst[n + (size_t)i] = (char)('0' + (number % 10u));
                number /= 10u;
            }
            dst[n + 8] = 0;
            return;
        }
    }
    set_text(dst, size, src, len);
}


static void decode_entry(void * arg, const sml_entry_t * entry)
{
    decode_ctx_t * const ctx = (decode_ctx_t *)arg;
    sml_meter_t * const m = ctx->meter;
    const uint8_t * const o = entry->obis;

    //manufacturer 129-129:199.130.3
    if ((o[0] == 0x81) && (o[1] == 0x81) && (o[2] == 0xC7) && (o[3] == 0x82) && (o[4] == 0x03))
    {
        if (entry->type == SML_VALUE_OCTETS)
        {
            set_text(m->manufacturer, sizeof(m->manufacturer), entry->octets, entry->octetsLen);
            m->present |= SML_METER_MANUFACTURER;
        }
        return;
    }
    if ((o[0] != 0x01) && (o[0] != 0x00)) return; //A: electricity (1) or abstract (0)
    const uint8_t C = o[2], D = o[3], E = o[4];

    //meter number 1-0:0.0.0 or 1-0:96.1.0 (the first one found)
    if ((((C == 0) && (D == 0) && (E == 0)) || ((C == 96) && (D == 1) && (E == 0))) &&
        (entry->type == SML_VALUE_OCTETS) && !(m->present & SML_METER_ID))
    {
        set_id(m->id, sizeof(m->id), entry->octets, entry->octetsLen);
        m->present |= SML_METER_ID;
        return;
    }
    if (o[0] != 0x01) return;

    if (D == 8) //energy
    {
        if (C == 1)
        {
            if (E == 0) set_energy(ctx, entry, &m->importKwh, SML_METER_IMPORT);
            else if (E == 1) set_energy(ctx, entry, &m->importT1Kwh, SML_METER_IMPORT_T1);
            else if (E == 2) set_energy(ctx, entry, &m->importT2Kwh, SML_METER_IMPORT_T2);
        }
        else if (C == 2)
        {
            if (E == 0) set_energy(ctx, entry, &m->exportKwh, SML_METER_EXPORT);
            else if (E == 1) set_energy(ctx, entry, &m->exportT1Kwh, SML_METER_EXPORT_T1);
            else if (E == 2) set_energy(ctx, entry, &m->exportT2Kwh, SML_METER_EXPORT_T2);
        }
    }
    else if ((D == 7) && (E == 0)) //power
    {
        if (C == 16)
        {
            set_power(ctx, entry, &m->powerW, SML_METER_POWER);
            if (m->present & SML_METER_POWER) ctx->powerFrom16 = true;
        }
        else if ((C == 1) && !ctx->powerFrom16)
        {
            set_power(ctx, entry, &m->powerW, SML_METER_POWER);
        }
        else if (C == 36) set_power(ctx, entry, &m->powerL1W, SML_METER_POWER_L1);
        else if (C == 56) set_power(ctx, entry, &m->powerL2W, SML_METER_POWER_L2);
        else if (C == 76) set_power(ctx, entry, &m->powerL3W, SML_METER_POWER_L3);
    }
}


int sml_meter_decode(const uint8_t * frame, size_t len, uint8_t * work, size_t size, sml_meter_t * meter)
{
    memset(meter, 0, sizeof(*meter));
    decode_ctx_t ctx = { meter, false };
    const int result = sml_parse_frame(frame, len, work, size, &decode_entry, &ctx);
    if (result < 0) memset(meter, 0, sizeof(*meter)); //no partial results of a broken frame
    return result;
}


size_t sml_number_format(sml_number_t number, unsigned int maxDecimals, char * buffer, size_t size)
{
    char tmp[48];
    bool negative = (number.m < 0);
    uint64_t mag = negative ? (uint64_t)0 - (uint64_t)number.m : (uint64_t)number.m;
    int decimals = (number.e < 0) ? -number.e : 0;

    //round to maxDecimals (half away from zero)
    while (decimals > (int)maxDecimals)
    {
        const bool roundUp = ((mag % 10u) >= 5u) && (decimals == (int)maxDecimals + 1);
        mag /= 10u;
        if (roundUp) ++mag;
        --decimals;
    }
    //remove trailing zeros of the decimals
    while ((decimals > 0) && ((mag % 10u) == 0u))
    {
        mag /= 10u;
        --decimals;
    }

    //digits in reverse order
    size_t n = 0;
    if ((number.e > 0) && (mag != 0))
    {
        for (int i = 0; (i < number.e) && (n < 20); ++i) tmp[n++] = '0';
    }
    int d = 0;
    do
    {
        tmp[n++] = (char)('0' + (mag % 10u));
        mag /= 10u;
        if (++d == decimals) tmp[n++] = '.';
    } while (((mag != 0) || (d < decimals)) && (n < (sizeof(tmp) - 3)));
    if (tmp[n - 1] == '.') tmp[n++] = '0';
    //"-0" is "0"
    bool zero = true;
    for (size_t i = 0; i < n; ++i)
    {
        if ((tmp[i] != '0') && (tmp[i] != '.')) zero = false;
    }
    if (negative && !zero) tmp[n++] = '-';

    //reverse into the buffer
    size_t len = 0;
    while ((len < n) && ((len + 1) < size))
    {
        buffer[len] = tmp[n - 1 - len];
        ++len;
    }
    if (size > 0) buffer[len] = 0;
    return len;
}
