#!/bin/sh
# Makes the EV energy model for Google Maps EV routing (nachmi-aa sensor 23): downloads aa-proxy-rs's capture of a Ford
# (GPL-2.0-only, github.com/aa-proxy/aa-proxy-rs; downloaded, never kept in our tree) to work/ford-ev-model.bin and
# turns it into an e-208 model, work/ev-model.bin (make-ev-model.py). stick-push.sh puts that on the stick as
# nachmi/aa/ev-model.bin, which turns sensor 23 on (notes/projection-vehicle-data.md §10, §11).
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
REV=13b5cf6f8a51cee99e04108f9d489106bea61c90
SHA=9f730cbbf5dc1ba40d3c9ad59df0ce7a0227a5a4c66264916103efb7609be8f4
OUT=~/nachmi/work/ford-ev-model.bin
curl -sfL -o "$OUT.tmp" "https://raw.githubusercontent.com/aa-proxy/aa-proxy-rs/$REV/src/protos/ford_ev_model.bin"
echo "$SHA  $OUT.tmp" | sha256sum -c --quiet || { rm -f "$OUT.tmp"; echo "fetch-ev-model: checksum mismatch"; exit 1; }
mv "$OUT.tmp" "$OUT"
python3 -I "$ROOT/scripts/make-ev-model.py" "$OUT" ~/nachmi/work/ev-model.bin
