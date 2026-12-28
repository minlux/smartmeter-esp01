#!/usr/bin/env python3
# Signiertes Image fuer OTA-Updates (Update-Server und PUT /firmware)
#
# Aufruf (automatisch beim Build, siehe CMakeLists.txt): sign_firmware.py build/smartmeter.bin
#
# Erzeugt daneben smartmeter.signed.bin: das Image, dahinter die RSA-Signatur (SHA256, PKCS#1 v1.5,
# 256 Byte) und deren Laenge als uint32 little-endian. Die Firmware prueft das in ota.cpp.
#
# Privater Schluessel: $SMARTMETER_SIGNING_KEY, sonst signing/private.key (nicht in git).
# Fehlt er, wird nur smartmeter.bin gebaut (per Kabel flashbar, aber nicht per OTA).
# Nach dem Signieren wird die Signatur mit dem oeffentlichen Schluessel aus main/ota_key.h
# geprueft. So faellt auf, wenn privater Schluessel und Firmware nicht zusammenpassen.
#
# Benoetigt: openssl
import hashlib
import os
import re
import struct
import subprocess
import sys

PROJECT_DIR = os.path.dirname(os.path.abspath(__file__))
KEY = os.environ.get("SMARTMETER_SIGNING_KEY") or os.path.join(PROJECT_DIR, "signing", "private.key")
SHA256_DIGEST_INFO = bytes.fromhex("3031300d060960864801650304020105000420") # ASN.1-Kopf vor dem Hash (PKCS#1 v1.5)


def public_key():
    """n und e aus main/ota_key.h"""
    with open(os.path.join(PROJECT_DIR, "main", "ota_key.h")) as f:
        text = f.read()
    body = re.search(r"ota_key_n\[\d*\]\s*=\s*\{(.*?)\}", text, re.S).group(1)
    n = int.from_bytes(bytes(int(h, 16) for h in re.findall(r"0x([0-9a-fA-F]{2})", body)), "big")
    e = int(re.search(r"#define\s+OTA_KEY_E\s+\(?(\d+)", text).group(1))
    return n, e


def signature_ok(image, signature):
    """wie ota_verify() auf dem ESP"""
    n, e = public_key()
    k = (n.bit_length() + 7) // 8
    if len(signature) != k:
        return False
    em = pow(int.from_bytes(signature, "big"), e, n).to_bytes(k, "big")
    t = SHA256_DIGEST_INFO + hashlib.sha256(image).digest()
    return em == b"\x00\x01" + b"\xff" * (k - len(t) - 3) + b"\x00" + t


def main(bin_path):
    signed_path = os.path.splitext(bin_path)[0] + ".signed.bin"
    if os.path.exists(signed_path):
        os.remove(signed_path) # no stale image of an earlier build
    if not os.path.isfile(KEY):
        print("SMARTMETER: kein privater Schluessel (%s), %s wird nicht gebaut" % (KEY, os.path.basename(signed_path)))
        return 0

    with open(bin_path, "rb") as f:
        image = f.read()
    signature = subprocess.run(["openssl", "dgst", "-sha256", "-sign", KEY], input=image,
                               capture_output=True, check=True).stdout

    if not signature_ok(image, signature):
        print("SMARTMETER: Signatur passt nicht zum Schluessel in main/ota_key.h (%s)" % KEY)
        return 1

    with open(signed_path, "wb") as f:
        f.write(image + signature + struct.pack("<I", len(signature)))
    print("SMARTMETER: signiert %s (%d Byte)" % (signed_path, len(image) + len(signature) + 4))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
