#!/usr/bin/env bash
# Tests the deck logic on a PC, without a board. Needs g++, git, python3 and: pip install pillow streamdeck
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
if [ -n "${IDF_PATH:-}" ]; then CJSON="$IDF_PATH/components/json/cJSON"
else CJSON=out/cJSON; [ -d "$CJSON" ] || git clone -q --depth 1 https://github.com/DaveGamble/cJSON.git "$CJSON"; fi
gcc -O2 -fPIC -I"$CJSON" -c "$CJSON/cJSON.c" -o out/cJSON.o
gcc -O2 -fPIC -I../core -c ../core/stb.c -o out/stb.o
g++ -std=gnu++20 -O2 -fPIC -shared -I../core -I"$CJSON" bindings.cpp ../core/*.cpp out/cJSON.o out/stb.o -o out/deck.so
python3 test_logic.py
python3 test_models.py
python3 test_fill.py
python3 test_info.py
python3 test_native.py
python3 test_holiday.py
