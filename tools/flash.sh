#!/bin/sh
# Builds the firmware and writes it to the board. Usage: tools/flash.sh [port]
set -e
cd "$(dirname "$0")/.."
export IDF_TOOLS_PATH="$PWD/esp/tools"
. esp/esp-idf/export.sh >/dev/null 2>&1
idf.py -C firmware -p "${1:-$(ls /dev/cu.usbmodem* | head -1)}" flash
