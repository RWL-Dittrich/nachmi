#!/bin/sh
# EV energy model (nachmi-aa sensor 23, openauto/cross/aasdk-ev.patch): our EnergyModelData proto reads the
# aa-proxy-rs model format, and replacing the battery part (as SensorService::sendCarData does) leaves every curve
# field it does not declare byte for byte. Uses a made-up model, and work/ev-model.bin too when it is there.
# With work/ford-ev-model.bin: scripts/make-ev-model.py makes the e-208 model from it (its own asserts: same layout,
# Ford and e-208 consumption and charging time in range) and that model is checked too.
set -e
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../..
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
[ -f ~/nachmi/work/ford-ev-model.bin ] && python3 -I "$R/scripts/make-ev-model.py" ~/nachmi/work/ford-ev-model.bin "$TMP/e208.bin"
(cd "$(cd "$(dirname "$0")" && pwd -P)/../../aasdk/protobuf" && protoc --python_out="$TMP" aap_protobuf/service/sensorsource/message/*.proto)
python3 -I - "$TMP" ~/nachmi/work/ev-model.bin "$TMP/e208.bin" <<'EOF'
import os, sys
sys.path.insert(0, sys.argv[1])
from aap_protobuf.service.sensorsource.message import SensorBatch_pb2 as B

def varint(n):
    out = b""
    while True:
        out += bytes([(n & 0x7f) | (0x80 if n > 0x7f else 0)]); n >>= 7
        if not n: return out
def ld(field, data): return varint(field << 3 | 2) + varint(len(data)) + data

# battery: 2 (unknown) 3175, energy 1000, capacity 2000; model: curves 2, 3 and 9 unknown
battery = ld(2, b"\x08" + varint(3175)) + ld(3, b"\x08" + varint(1000)) + ld(4, b"\x08" + varint(2000))
made_up = ld(23, ld(1, battery) + ld(2, ld(1, b"\x0d\x00\x00\x80\x3f")) + ld(3, ld(7, b"\x0d\x00\x00\x00\x40"))
                 + ld(9, ld(2, b"curve")))
models = [("made-up", made_up)]
for path in sys.argv[2:]:
    if os.path.exists(path): models.append((os.path.basename(path), open(path, "rb").read()))

for name, raw in models:
    orig = B.SensorBatch(); orig.ParseFromString(raw)
    assert len(orig.energy_model_data) == 1, name
    sent = B.SensorBatch()
    m = sent.energy_model_data.add(); m.CopyFrom(orig.energy_model_data[0])
    m.battery.capacity.wh = 46000; m.battery.energy.wh = 23000; m.battery.outside_temperature = 12.5
    back = B.SensorBatch(); back.ParseFromString(sent.SerializeToString())
    b = back.energy_model_data[0].battery
    assert (b.capacity.wh, b.energy.wh, b.outside_temperature) == (46000, 23000, 12.5), (name, b)
    # everything else unchanged: the model without its battery, and the battery without the three values set
    def rest(batch):
        x = B.SensorBatch(); x.CopyFrom(batch); e = x.energy_model_data[0]
        bb = type(e.battery)(); bb.CopyFrom(e.battery)
        for f in ("capacity", "energy", "outside_temperature"): bb.ClearField(f)
        e.ClearField("battery")
        return e.SerializeToString(), bb.SerializeToString()
    assert rest(orig) == rest(back), name
    print(f"ev-check: {name}: {len(raw)} bytes, curves kept, battery {b.energy.wh}/{b.capacity.wh} Wh")
EOF
echo "ev-check: OK"
