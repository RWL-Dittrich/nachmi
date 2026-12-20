Copied from openauto (opencardev/openauto, see SOURCE; GPLv3, LICENSE) for nachmi-aa: the session (AndroidAutoEntity,
Pinger) and the media sink, sensor and input services. Changes for nachmi:
- Sensor/SensorService: gpsd removed (no location sensor advertised); per-poll log lines removed.
- Qt's QRect and the Configuration interface come from ../compat (no Qt in nachmi-aa).
- Service/MediaSource (microphone) copied unchanged (2026-10-31): the phone does not start without a microphone channel.
- AndroidAutoEntity: driver position left (openauto sends right; the e-208 is left-hand drive), 2026-10-31.
- InputSource/InputSourceService: the input device starts even when the phone asks for a key we do not have (else
  touch would stop working), 2026-10-31.
- AndroidAutoEntity::sendByeBye (2026-11-01): the head unit ends the session (ByeByeRequest USER_SELECTION on the
  control channel); the phone's ByeByeResponse quits it as before. nachmi-aa's "quit" word (car off).
- Service/Bluetooth (BluetoothService, Projection/IBluetoothDevice) copied 2026-11-02 so the phone gets the car's BT
  address and links HFP to it, as under the vendor daemon: Numeric Comparison is the only pairing method offered (the
  vendor's [(2)]); no authentication data is sent after the pairing response (upstream's placeholder PIN). The device
  (address, already paired = true) is in src/main.cpp.
- Now playing (2026-11-02): nachmi's own `src/MediaStatus.cpp` (not copied from openauto) offers aasdk's media playback
  status channel and writes the phone's song for our HMI.
- AndroidAutoEntity pings (2026-11-10): the phone's PingRequest is answered (PingResponse with its timestamp), our own
  ping runs every 5 s from start() (schedulePing, never called in this fork) and is cancelled in stop(); their log
  lines are debug. Before, an idle link (no video, no audio) lost the wireless adapter after 12-14 s.
