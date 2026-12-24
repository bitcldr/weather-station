#!/bin/sh
# Runs the device tests on the board. They replace the program and remove the stored settings.
# Usage: tools/test_board.sh [port]. Run tools/flash.sh afterwards.
set -e
cd "$(dirname "$0")/.."
export IDF_TOOLS_PATH="$PWD/esp/tools"
. esp/esp-idf/export.sh >/dev/null 2>&1
idf.py -C firmware/components/device/test_apps -p "${1:-$(ls /dev/cu.usbmodem* | head -1)}" flash
