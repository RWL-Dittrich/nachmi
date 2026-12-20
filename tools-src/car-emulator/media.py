"""Fake radio core (brsCore) and media service (mms) for the car emulator (notes/radio-stack.md, notes/media-stack.md).

Radio: com.continental_corporation.DBus.radioservices.RadioMessageService /RadioServicesDBusServer,
RadioMessageInterface.radioCommand(ay) -> radioMessage(ay) frames with the car's byte layout (as decoded in
newhmi/src/media/RadioProtocol.cpp); its AudioSource /AudioSource acks AsyncSetSourceState itself, like brsCore.
Every command is printed as "RADIO <hex>".
Media: com.contiautomotive.Multimedia /com/contiautomotive/Multimedia Manager + Playback with a USB stick (library in
an SQLite database in $NACHMI_MMS_DIR/<uuid>.db, laid out as the HMI reads it) and a Bluetooth phone, both plugged
in and out from the web page. Every call is printed as "MMS <call>".
All D-Bus work runs on the GLib main loop; the web side calls in through GLib.idle_add.
"""
import os, sqlite3, struct, zlib
import dbus, dbus.service
from gi.repository import GLib

RADIO_BUS = "com.continental_corporation.DBus.radioservices."
RADIO_IFACE = "com.continental_corporation.DBus.RadioMessageInterface"
MMS = "com.contiautomotive.Multimedia"
FM, DAB = 3, 5  # record bands: 3 FM, 5 DAB+ (as the car reports them)

# (uid, band, PI/SId, kHz or DAB channel, name, ensemble, pty) - FM entries are the car's own list (aarecon)
FM_STATIONS = [(3, FM, 0x83d3, 97600, "100% NL", "", 10), (4, FM, 0x8038, 105000, "1ZWOLLE", "", 28),
               (6, FM, 0x83d1, 95300, "BNR", "", 1), (7, FM, 0x8417, 89800, "FLEVOLND", "", 2)]
DAB_STATIONS = [(2, DAB, 0x82a5, 27, "SLAM!", "DAB+", 10), (0x24, DAB, 0x83c7, 27, "538", "DAB+", 10),
                (0x29, DAB, 0x83c8, 27, "Qmusic", "DAB+", 10), (0x3a, DAB, 0x83c6, 27, "Sky Radio", "DAB+", 15),
                (0x40, DAB, 0x8201, 28, "NPO Radio 1", "NPO", 1), (0x41, DAB, 0x8202, 28, "NPO Radio 2", "NPO", 10),
                (0x42, DAB, 0x8203, 28, "NPO 3FM", "NPO", 11)]
DAB_FOUND_BY_SCAN = [(0x50, DAB, 0x8301, 29, "Classic FM", "Local", 14), (0x51, DAB, 0x8302, 29, "BNR Nieuwsradio", "Local", 1)]
RADIO_TEXT = {"538": "RADIO = 538", "Qmusic": "Qmusic - Doe maar normaal", "NPO Radio 2": "Coldplay - Viva La Vida"}


def u16(v): return struct.pack(">H", v)
def u32(v): return struct.pack(">I", v)
def string(s, pad=0): b = s.encode("utf-8").ljust(pad); return bytes([len(b)]) + b
def frame(op, payload): return bytes([0xE0, op]) + u16(len(payload)) + payload


def entry(index, st):
    uid, band, sid, freq, name, ens, pty = st
    return (u16(index) + u16(uid) + bytes([band]) + u32(sid) + u32(freq) + u16(0x8008 if ens else 0)
            + bytes([0xE3 if ens else 0xFF]) + b"\xff\xff" + string(ens, 16 if ens else 0) + b"\xff\xff" + string(name)
            + bytes([pty]) + b"\x00\x01\x00\x00\x00\x00")


class RadioCore(dbus.service.Object):
    def __init__(self, bus, log):
        super().__init__(bus, "/RadioServicesDBusServer")
        self.log = log
        logos = os.environ.get("NACHMI_RADIO_LOGOS")
        if logos:  # the car's layout: stationLogos/<country>/<id hex>.png (notes/radio-recording-results.md §4)
            os.makedirs(os.path.join(logos, "stationLogos", "NLD"), exist_ok=True)
            for sid, rgb in ((0x83C7, (230, 0, 40)), (0x82A5, (250, 200, 0))):
                write_png(os.path.join(logos, "stationLogos", "NLD", "%04X.png" % sid), rgb)
        self.lists = {1: list(FM_STATIONS), 2: list(DAB_STATIONS)}
        self.presets = {0: DAB_STATIONS[0], 1: DAB_STATIONS[1], 2: DAB_STATIONS[2], 3: DAB_STATIONS[3]}
        self.current = DAB_STATIONS[1]
        self.scan = None

    @dbus.service.signal(RADIO_IFACE, signature="ay")
    def radioMessage(self, data):
        pass

    def send(self, op, payload):
        self.radioMessage(dbus.ByteArray(frame(op, payload)))

    def band_list(self):
        return 1 if self.current[1] == FM else 2

    def status(self, op=0xAA):
        """Station status as the car sends it (radiorec): quality byte, preset index after the ensemble."""
        uid, band, sid, freq, name, ens, pty = self.current
        slot = next((k for k, st in self.presets.items() if st[2] == sid), 0xFFFF)
        quality = 100 if band == DAB else 0x5A
        self.send(op, u32(0x00500000) + u16(uid) + bytes([band]) + u32(freq) + u32(sid) + b"\xe3\xff\xff" + string(name, 16)
                  + bytes([pty]) + bytes([0x1D, 0, 0, 2, quality, 0]) + b"\xff\xff" + string(ens, 16 if ens else 0)
                  + u16(0x8008) + u16(slot) + bytes.fromhex("ffff0001010050030000000" + "2"))
        text = RADIO_TEXT.get(name, "").encode("utf-8")
        if band == FM:  # RDS: fixed length 64, text up to \r
            self.send(0x62, bytes([0, 2]) + u16(64) + text + b"\r" + bytes(5))
        else:
            self.send(0x62, bytes([1, 2]) + u16(len(text)) + text + bytes(5))

    def state(self, s):
        self.send(0xA3, bytes([s]))

    def send_list(self, kind):
        l = self.lists.get(kind, [])
        self.send(0x24, bytes([kind]) + u16(self.current[0]) + u16(len(l)) + u16(len(l))
                  + b"".join(entry(i, st) for i, st in enumerate(l)))

    def send_presets(self):
        p = sorted(self.presets.items())
        self.send(0x43, u16(len(p)) + u16(len(p)) + u16(0) + u16(23) + b"".join(entry(i, st) for i, st in p))

    def tune(self, st):
        self.current = st
        self.status(0x13)

    @dbus.service.method(RADIO_IFACE, in_signature="ay", out_signature="")
    def radioCommand(self, data):
        data = bytes(data)
        self.log("RADIO", data.hex())
        op, p = data[1], data[4:]
        if op in (0xB0, 0xAB):
            self.status(0xAC)
        elif op == 0x40:
            self.send_presets()
        elif op == 0x23:
            self.send_list(p[0])
        elif op == 0x10:  # band: 3 FM, 4 DAB
            self.state(5)
            self.current = self.lists[1 if p[0] == 3 else 2][0]
            self.status(0x11)
            self.state(0)
            self.send(0x25, bytes([self.band_list()]) + u16(len(self.lists[self.band_list()])) + u16(0) + bytes(3))
        elif op == 0x15:
            uid = struct.unpack(">H", p[:2])[0]
            st = next((s for l in self.lists.values() for s in l if s[0] == uid), None)
            if st:
                self.tune(st)
        elif op == 0x16:  # seek (mode 0 up, 1 FM down, 3 DAB down): the next station of the band after a moment
            l = self.lists[self.band_list()]
            i = next((n for n, s in enumerate(l) if s[0] == self.current[0]), 0)
            self.state(3)
            if self.current[1] == FM:
                self.send(0x17, u32(self.current[3] + 100))
            GLib.timeout_add(800, lambda: (self.tune(l[(i + (1 if p[1] == 0 else -1)) % len(l)]), self.state(0)) and False)
        elif op == 0x44:
            slot, uid = struct.unpack(">HH", p[:4])
            st = next((s for l in self.lists.values() for s in l if s[0] == uid), None)
            if st:
                self.presets[slot] = st
                self.send(0x47, u16(len(self.presets)))
        elif op == 0x46:  # managePresetItem(op, src, dst): 3 = delete (notes/wheel-keys-and-presets.md B)
            kind, src, dst = p[0], struct.unpack(">H", p[1:3])[0], struct.unpack(">H", p[3:5])[0]
            if kind == 3:
                self.presets.pop(src, None)
            elif kind == 2 and src in self.presets and dst in self.presets:
                self.presets[src], self.presets[dst] = self.presets[dst], self.presets[src]
            self.send(0x47, u16(len(self.presets)))
            self.status()
        elif op == 0x45:
            slot = struct.unpack(">H", p[:2])[0]
            if slot in self.presets:
                self.tune(self.presets[slot])
        elif op == 0x20:  # station list build: one more station a second, progress and "list changed" each time
            self.scan = list(DAB_FOUND_BY_SCAN) if p[0] == 2 else []
            self.state(4)
            GLib.timeout_add(1000, self.scan_step, p[0])
        elif op == 0x21:
            if self.scan is not None:
                self.send(0x22, bytes([0, p[0]]))
                self.state(0)
            self.scan = None

    def scan_step(self, kind):
        if self.scan is None:
            return False
        if self.scan:
            st = self.scan.pop(0)
            if st not in self.lists[kind]:
                self.lists[kind].append(st)
        self.send(0x25, bytes([kind]) + u16(len(self.lists[kind])) + u16(self.current[0]) + bytes(3))
        self.send(0x22, bytes([100 if not self.scan else 50, kind]))
        if not self.scan:
            self.scan = None
            self.state(0)
            return False
        return True


class RadioAudioSource(dbus.service.Object):
    """brsCore's own IAudioSource: it acks the router itself (aatest6)."""

    def __init__(self, bus, path, log):
        super().__init__(bus, path)
        self.log = log

    @dbus.service.method("org.genivi.audiomanager.IAudioSource", in_signature="usi", out_signature="i")
    def AsyncSetSourceState(self, req, name, state):
        self.log("RADIO", "source state %d" % state)
        GLib.timeout_add(20, lambda: self.AckSetSourceState(req, 0) and False)
        return 0

    @dbus.service.signal("org.genivi.audiomanager.IAudioSource", signature="ui")
    def AckSetSourceState(self, req, result):
        pass


# ----------------------------------------------------------------------------------------------------------- mms
USB_UUID, BT_UUID = "MSC_EMU_0001", "bt_emu_phone"
# (artist, album, [(title, seconds)])
LIBRARY = [("Daft Punk", "Random Access Memories", [("Give Life Back to Music", 274), ("The Game of Love", 321),
                                                     ("Giorgio by Moroder", 544), ("Get Lucky", 369), ("Beyond", 290)]),
           ("Coldplay", "Viva la Vida", [("Life in Technicolor", 149), ("Cemeteries of London", 201), ("Viva la Vida", 242)]),
           ("Massive Attack", "Mezzanine", [("Angel", 380), ("Risingson", 298), ("Teardrop", 330)])]
PHONE_TRACK = {"Title": "By My Side", "Artist": "Phone artist", "Album": "Streaming", "Track Duration": 252375}
CARPLAY_TRACK = {"Title": "Lumière", "Artist": "CarPlay artist", "Album": "On the iPhone", "Track Duration": 201000}


def make_library(path):
    """mms's database as the HMI reads it (MediaPlayer::browse); shortcut: the real schema is to be checked."""
    if os.path.exists(path):
        os.unlink(path)
    db = sqlite3.connect(path)
    db.executescript("""
        CREATE TABLE directorys (directory_id INTEGER PRIMARY KEY, directory TEXT);
        CREATE TABLE basic_track_data (track_id INTEGER PRIMARY KEY, filename TEXT, directory_id INTEGER, class INTEGER, flags INTEGER);
        CREATE TABLE artists (artist_id INTEGER PRIMARY KEY, artist TEXT);
        CREATE TABLE albums (album_id INTEGER PRIMARY KEY, album TEXT);
        CREATE TABLE audio_data (track_id INTEGER PRIMARY KEY, title TEXT, artist_id INTEGER, album_id INTEGER, genre_id INTEGER,
            composer_id INTEGER, year INTEGER, album_art_id INTEGER, track_number INTEGER, disc_number INTEGER,
            track_duration INTEGER, size INTEGER, subtype INTEGER);
        CREATE VIEW audio_combine_view AS SELECT a.track_id, a.title, r.artist, l.album, a.track_number, a.track_duration
            FROM audio_data a LEFT JOIN artists r ON r.artist_id = a.artist_id LEFT JOIN albums l ON l.album_id = a.album_id;
    """)
    tid = 0
    for n, (artist, album, songs) in enumerate(LIBRARY, 1):
        db.execute("INSERT INTO artists VALUES (?, ?)", (n, artist))
        db.execute("INSERT INTO albums VALUES (?, ?)", (n, album))
        db.execute("INSERT INTO directorys VALUES (?, ?)", (n, "/Music/%s/%s" % (artist, album)))
        # directory entries are rows too (class 128), as on the car's databases
        db.execute("INSERT INTO basic_track_data VALUES (?, '..', ?, 128, 0)", (1000 + n, n))
        for k, (title, secs) in enumerate(songs, 1):
            tid += 1
            db.execute("INSERT INTO basic_track_data VALUES (?, ?, ?, 256, 0)", (tid, "%02d %s.mp3" % (k, title), n))
            db.execute("INSERT INTO audio_data VALUES (?, ?, ?, ?, 0, 0, 2013, 0, ?, 1, ?, 0, 0)", (tid, title, n, n, k, secs * 1000))
    db.commit()
    db.close()
    return [(artist, album, t, s) for artist, album, songs in LIBRARY for t, s in songs]


def write_png(path, rgb):
    """A 200x200 single-colour PNG (the cover mms would hand back)."""
    raw = b"".join(b"\x00" + bytes(rgb) * 200 for _ in range(200))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 200, 200, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


class Mms(dbus.service.Object):
    def __init__(self, bus, log, changed):
        super().__init__(bus, "/com/contiautomotive/Multimedia")
        self.log, self.changed = log, changed
        self.dir = os.environ.get("NACHMI_MMS_DIR") or "/tmp/nachmi-emu-mms"
        os.makedirs(self.dir, exist_ok=True)
        self.tracks = make_library(os.path.join(self.dir, USB_UUID + ".db"))
        self.cover = os.path.join(self.dir, "cover.png")
        write_png(self.cover, (42, 157, 255))
        self.usb = self.bt = False
        self.carplay = None  # the iPhone's mms id while CarPlay plays
        self.index, self.playing, self.position = 3, {}, 0
        self.random, self.repeat = 1, 1  # mms: 1 off
        GLib.timeout_add(1000, self.tick)

    def call(self, *what):
        self.log("MMS", " ".join(str(w) for w in what))

    # CarPlay vehicle status (notes/projection-vehicle-data.md §4.2): the iPhone asks with the signal, the HMI answers
    # with SetVehicleInfo; printed as MMS SetVehicleInfo <device> Key=value ...
    @dbus.service.signal(MMS + ".Resourceshare", signature="sbu")
    def VehicleUpdatesStatusChange(self, dev, started, mask):
        pass

    @dbus.service.method(MMS + ".Resourceshare", in_signature="sa(sv)", out_signature="i")
    def SetVehicleInfo(self, dev, info):
        self.call("SetVehicleInfo", dev, " ".join("%s=%s" % (k, v) for k, v in info))
        return 0

    # web side
    def plug_usb(self, on):
        if on == self.usb:
            return
        self.usb = on
        if on:
            self.DeviceConnected(USB_UUID, 1026)
            GLib.timeout_add(300, lambda: (self.DeviceReady(USB_UUID, 1026), self.SyncStatusChange(USB_UUID, 20)) and False)
        else:
            self.playing.pop(USB_UUID, None)
            self.DeviceDisconnected(USB_UUID, 1026)
        self.changed()

    def connect_bt(self, on):
        if on == self.bt:
            return
        self.bt = on
        if on:
            self.DeviceConnected(BT_UUID, 2049)
            GLib.timeout_add(300, lambda: self.DeviceReady(BT_UUID, 2049) and False)
        else:
            self.playing.pop(BT_UUID, None)
            self.DeviceDisconnected(BT_UUID, 2049)
        self.changed()

    def view(self):
        return {"usb": self.usb, "bt": self.bt, "playing": sorted(u for u, p in self.playing.items() if p)}

    # CarPlay (carplay.Phone): the iPhone is an mms device too; its song as TrackChange, then playing
    def carplay_plays(self, dev):
        self.carplay = dev
        self.TrackChange(dev, 256, self.metadata(dev))
        self.PlaybackStatusChange(dev, 256, (1, 1, 1, 0, 1, 1))
        self.PlaybackPosition(dev, dbus.UInt32(12000))

    def metadata(self, uuid):
        if uuid == self.carplay:
            m = CARPLAY_TRACK
        elif uuid == BT_UUID:
            m = PHONE_TRACK
        else:
            artist, album, title, secs = self.tracks[self.index]
            m = {"Title": title, "Artist": artist, "Album": album, "Track Duration": secs * 1000,
                 "Track Number": self.index + 1}
        return dbus.Array([dbus.Struct((k, dbus.Int32(v) if isinstance(v, int) else v), signature="sv") for k, v in m.items()],
                          signature="(sv)")

    def tick(self):
        if self.playing.get(USB_UUID):
            self.position += 1000
            self.PlaybackPosition(USB_UUID, dbus.UInt32(self.position))
        return True

    def set_playing(self, uuid, on):
        self.playing[uuid] = on
        self.status(uuid)
        self.changed()

    def status(self, uuid):  # (state, random, repeat, equalizer, scan, active)
        self.PlaybackStatusChange(uuid, 256, (1 if self.playing.get(uuid) else 2, self.random, self.repeat, 0, 1, 1))

    def track_changed(self, uuid):
        self.position = 0
        self.TrackChange(uuid, 256, self.metadata(uuid))

    # Manager
    @dbus.service.method(MMS + ".Manager", in_signature="i", out_signature="a(ssssiu)")
    def ListDevices(self, req):
        d = []
        if self.usb:
            d.append(("EMU STICK", USB_UUID, "plug:default", "", 1026, 2222134))
        if self.bt:
            d.append(("Test Phone", BT_UUID, "plug:default", "", 2049, 4276235))
        return dbus.Array(d, signature="(ssssiu)")

    @dbus.service.signal(MMS + ".Manager", signature="si")
    def DeviceConnected(self, uuid, kind): pass

    @dbus.service.signal(MMS + ".Manager", signature="si")
    def DeviceReady(self, uuid, kind): pass

    @dbus.service.signal(MMS + ".Manager", signature="si")
    def DeviceDisconnected(self, uuid, kind): pass

    # Playback
    @dbus.service.method(MMS + ".Playback", in_signature="si", out_signature="")
    def Play(self, uuid, ct):
        self.call("Play", uuid)
        self.set_playing(uuid, True)

    @dbus.service.method(MMS + ".Playback", in_signature="si", out_signature="")
    def Pause(self, uuid, ct):
        self.call("Pause", uuid)
        self.set_playing(uuid, False)

    @dbus.service.method(MMS + ".Playback", in_signature="si", out_signature="")
    def NextTrack(self, uuid, ct):
        self.call("NextTrack", uuid)
        if uuid == USB_UUID:
            self.index = (self.index + 1) % len(self.tracks)
        self.track_changed(uuid)

    @dbus.service.method(MMS + ".Playback", in_signature="si", out_signature="")
    def PrevTrack(self, uuid, ct):
        self.call("PrevTrack", uuid)
        if uuid == USB_UUID:
            self.index = (self.index - 1) % len(self.tracks)
        self.track_changed(uuid)

    @dbus.service.method(MMS + ".Playback", in_signature="si", out_signature="")
    def SetPosition(self, uuid, ms):
        self.call("SetPosition", uuid, ms)
        self.position = int(ms)

    # Values as the car's mms takes them (notes/media-recording-results.md): 0 is refused.
    @dbus.service.method(MMS + ".Playback", in_signature="sii", out_signature="")
    def SetRandom(self, uuid, ct, mode):
        self.call("SetRandom", uuid, mode)
        if not 1 <= mode <= 4:
            raise dbus.exceptions.DBusException("mode", name=MMS + ".Plugin.Playback.InvalidArgument")
        self.random = int(mode)
        self.status(uuid)

    @dbus.service.method(MMS + ".Playback", in_signature="sii", out_signature="")
    def SetRepeat(self, uuid, ct, mode):
        self.call("SetRepeat", uuid, mode)
        if not 1 <= mode <= 3:  # USB refuses 4
            raise dbus.exceptions.DBusException("mode", name=MMS + ".Plugin.Playback.InvalidArgument")
        self.repeat = int(mode)
        self.status(uuid)

    @dbus.service.method(MMS + ".Playback", in_signature="siivib", out_signature="", byte_arrays=False)
    def SelectTrack(self, uuid, ct, req, track, position, auto_play):
        self.call("SelectTrack", uuid, req, int(track), track.signature if hasattr(track, "signature") else type(track).__name__)
        if req != 2 or not isinstance(track, dbus.UInt64):  # request 2 = by track id, as 't'
            raise dbus.exceptions.DBusException("request", name=MMS + ".Plugin.Playback.InvalidArgument")
        self.index = max(0, min(len(self.tracks) - 1, int(track) - 1))  # track ids are 1-based in our database
        self.track_changed(uuid)
        self.set_playing(uuid, True)

    @dbus.service.method(MMS + ".Playback", in_signature="siivt", out_signature="a(sv)")
    def GetMetadata(self, uuid, ct, req, track, mask):
        if req in (0, 1, 4) and not isinstance(track, dbus.UInt32):  # the car's mms wants 'u' here
            raise dbus.exceptions.DBusException("track", name=MMS + ".Plugin.Playback.InvalidArgument")
        return self.metadata(uuid) if uuid in (USB_UUID, BT_UUID, self.carplay) else dbus.Array([], signature="(sv)")

    @dbus.service.method(MMS + ".Playback", in_signature="siiiv", out_signature="(sui)")
    def GetArtwork(self, uuid, ct, image_type, req, track):
        self.call("GetArtwork", uuid, image_type, req)
        if uuid == self.carplay and image_type == 0:  # the vendor's request for iPod
            return (self.cover, dbus.UInt32(45), 0)
        if uuid != USB_UUID:
            raise dbus.exceptions.DBusException("no artwork", name=MMS + ".Plugin.Playback.InvalidState")
        return (self.cover, dbus.UInt32(45), 0)

    @dbus.service.method(MMS + ".Playback", in_signature="ss", out_signature="v")
    def GetProperty(self, uuid, key):
        proc = "btsvc_main_9300" if uuid == BT_UUID else "msc-player"
        return dbus.String(proc) if key == "Process Name" else dbus.String("2932")

    @dbus.service.method(MMS + ".Playback", in_signature="s", out_signature="i")
    def GetSyncStatus(self, uuid):
        return 20 if uuid == USB_UUID else 0

    @dbus.service.method(MMS + ".Playback", in_signature="si", out_signature="u")
    def GetPositionEx(self, uuid, ct):
        return dbus.UInt32(self.position)

    @dbus.service.signal(MMS + ".Playback", signature="sia(sv)")
    def TrackChange(self, uuid, ct, meta): pass

    @dbus.service.signal(MMS + ".Playback", signature="si(iiiiii)")
    def PlaybackStatusChange(self, uuid, ct, status): pass

    @dbus.service.signal(MMS + ".Playback", signature="su")
    def PlaybackPosition(self, uuid, ms): pass

    @dbus.service.signal(MMS + ".Playback", signature="si")
    def SyncStatusChange(self, uuid, state): pass


class Media:
    NAMES = (RADIO_BUS + "RadioMessageService", RADIO_BUS + "AudioSource", MMS)

    def __init__(self, bus, log, changed):
        self.names = [dbus.service.BusName(n, bus) for n in self.NAMES]
        self.radio = RadioCore(bus, log)
        self.radio_source = RadioAudioSource(bus, "/AudioSource", log)
        self.mms = Mms(bus, log, changed)

    def view(self):
        v = self.mms.view()
        v["station"] = self.radio.current[4]
        return v
