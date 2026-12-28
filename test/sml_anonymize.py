#!/usr/bin/env python3
"""Anonymize an SML recording before it is committed (meter number, server id).

Replaces byte sequences in the payload of each frame, then recomputes the CRC of each
SML message and the CRC of the frame. The replacement must have the same length.

    test/sml_anonymize.py <in> <out.bin> --replace <hex>=<hex> [--replace ...]

<in> is a binary recording (*.bin) or a hex dump (text, frames may be split over lines).
Without --replace the CRCs are only checked. Example (Easymeter, server id and 1-0:0.0.0):

    test/sml_anonymize.py log.txt test/data/easymeter_q3b.bin \\
        --replace 0b06455359010712345678=0b0645535901ffffffff \\
        --replace 0a313233343536373839=0a393939393939393939

Tip: find the values with `xxd -p -c 1000 <in>` around the OBIS codes 0100000000ff
(meter number) and 0100600100ff (server id), and in the serverId of the messages.
"""
import argparse
import sys


def crc_x25(data):
    crc = 0xFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ 0x8408 if crc & 1 else crc >> 1
    return crc ^ 0xFFFF


def read_tl(p, i):
    b = p[i]
    t, l, h = (b >> 4) & 7, b & 15, 1
    while b & 0x80:
        b = p[i + h]
        h += 1
        l = (l << 4) | (b & 15)
    return t, l, h


def skip(p, i):
    t, l, h = read_tl(p, i)
    if t == 7:
        i += h
        for _ in range(l):
            i = skip(p, i)
        return i
    if l == 0 and h == 1:  # end of message
        return i + 1
    return i + l


def load(path):
    data = open(path, 'rb').read()
    try:
        text = data.decode('ascii')
        return bytes.fromhex(''.join(text.split()))
    except (UnicodeDecodeError, ValueError):
        return data


def split_frames(raw):
    frames, i = [], 0
    while True:
        s = raw.find(b'\x1b\x1b\x1b\x1b\x01\x01\x01\x01', i)
        if s < 0:
            return frames
        e = raw.find(b'\x1b\x1b\x1b\x1b\x1a', s + 8)
        if e < 0 or e + 8 > len(raw):
            return frames
        frames.append(raw[s:e + 8])
        i = e + 8


def process(frame, replacements):
    if crc_x25(frame[:-2]) != frame[-2] | (frame[-1] << 8):
        raise ValueError('frame CRC error (in the input)')
    if b'\x1b\x1b\x1b\x1b' in frame[8:-8]:
        raise ValueError('escape sequence in the payload: not supported')
    pad = frame[-3]
    payload = bytearray(frame[8:-8])
    count = 0
    for old, new in replacements:
        count += bytes(payload).count(old)
        payload = bytearray(bytes(payload).replace(old, new))
    i, n = 0, len(payload) - pad
    while i < n:
        if payload[i] == 0:
            i += 1
            continue
        start = i
        t, l, h = read_tl(payload, i)
        if t != 7 or l < 5:
            raise ValueError('invalid message at %d' % i)
        j = i + h
        for _ in range(4):
            j = skip(payload, j)
        if payload[j] == 0x63:  # crc16: low byte first (as the frame CRC)
            crc = crc_x25(payload[start:j])
            if not replacements and (payload[j + 1] | (payload[j + 2] << 8)) != crc:
                raise ValueError('message CRC error at %d' % start)
            payload[j + 1], payload[j + 2] = crc & 0xFF, crc >> 8
        i = start
        i = skip(payload, i)
    out = frame[:8] + bytes(payload) + frame[-8:-2]
    crc = crc_x25(out)
    return out + bytes([crc & 0xFF, crc >> 8]), count


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('input')
    ap.add_argument('output')
    ap.add_argument('--replace', action='append', default=[], metavar='OLD=NEW')
    args = ap.parse_args()
    replacements = []
    for r in args.replace:
        old, new = (bytes.fromhex(x) for x in r.split('='))
        if len(old) != len(new):
            sys.exit('replacement must have the same length: ' + r)
        replacements.append((old, new))

    frames = split_frames(load(args.input))
    if not frames:
        sys.exit('no frame found')
    out, total = b'', 0
    for f in frames:
        data, count = process(f, replacements)
        out += data
        total += count
    open(args.output, 'wb').write(out)
    print('%d frames, %d replacements, %d bytes' % (len(frames), total, len(out)))


if __name__ == '__main__':
    main()
