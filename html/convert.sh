#!/bin/bash
set -e
cd "$(dirname "$0")"
python3 deflate.py
xxd -i ./index.htmlz > ../main/index_htmlz.c
