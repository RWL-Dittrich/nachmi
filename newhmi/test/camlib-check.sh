#!/bin/sh
# The camera library preloaded into parkaid (tools-src/nachmi-cam, ADR-0021): its own self-test, on the laptop.
D=$(cd "$(dirname "$0")" && pwd)
sh "$D/../../tools-src/nachmi-cam/test.sh" | grep -q "nachmi-cam test: OK" && echo "camlib-check: OK" || { echo "camlib-check: FAIL"; sh "$D/../../tools-src/nachmi-cam/test.sh"; exit 1; }
