"""Fake cbManager for the car emulator (nachmi's phone app, newhmi/src/phone/Contacts; notes/bluetooth-calls.md
"Contacts"): com.contiautomotive.conn.cb /com/contiautomotive/conn/cb/CbObject with cbmGetCurrentBTDevice,
cbmGetConfigData (the three file paths) and cbmSetStatus; a download request (type 2) is answered like the car:
events (2,1,MAC), (1,1,MAC), then (1,2,MAC,count), (3,1,PIM_PHONE_BOOK), (3,1,PIM_MIXED_CALLS). The files are SQLite
in a temporary folder, one name_table each, numbers packed as on the car ("n1 n2 " / "count t1 t2 "): ten contacts,
three favourites, five calls. Printed "CB <call> <args>".
"""
import os, sqlite3, tempfile
import dbus, dbus.service
from gi.repository import GLib

CB = "com.contiautomotive.conn.cb"
MAC = "112233445566"
COLUMNS = "id INTEGER PRIMARY KEY, origin, name_firstname, name_familyname, name_formattedname, phonenumber_number, " \
          "phonenumber_type, contact_date"
PEOPLE = [("Mam", "", [("0611111111", 3), ("0201234567", 1)]), ("Lars", "de Boer", [("0612345678", 3)]),
          ("Lieke", "Hoekstra", [("0687654321", 3), ("0201234567", 2)]), ("Marco", "Visser", [("0623456789", 3)]),
          ("Martijn", "(garage)", [("0513987654", 2)]), ("Anna", "Bakker", [("0634567890", 3)]),
          ("Bram", "Jansen", [("0645678901", 3)]), ("Eva", "de Vries", [("0656789012", 3)]),
          ("Sanne", "Smit", [("0667890123", 3)]), ("Tom", "Mulder", [("0678901234", 3)])]
CALLS = [("PIM_MISSED_CALLS", "0611111111", "2026-11-02 08:12:00"), ("PIM_INCOMING_CALLS", "0687654321", "2026-11-01 18:40:00"),
         ("PIM_OUTGOING_CALLS", "0513987654", "2026-11-01 09:05:00"), ("PIM_MISSED_CALLS", "0699999999", "2026-10-31 20:15:00"),
         ("PIM_OUTGOING_CALLS", "0611111111", "2026-10-30 12:00:00")]


def pack(numbers):
    return "".join(n + " " for n, _ in numbers), "%d " % len(numbers) + "".join("%d " % t for _, t in numbers)


def write(path, rows):
    tmp = path + ".new"
    if os.path.exists(tmp):
        os.remove(tmp)
    db = sqlite3.connect(tmp)
    db.execute("CREATE TABLE name_table (%s)" % COLUMNS)
    db.executemany("INSERT INTO name_table (origin, name_firstname, name_familyname, name_formattedname, phonenumber_number, "
                   "phonenumber_type, contact_date) VALUES (?, ?, ?, ?, ?, ?, ?)", rows)
    db.commit()
    db.close()
    os.replace(tmp, path)  # a sync replaces the file, as the car's does


class CbManager(dbus.service.Object):
    def __init__(self, bus):
        super().__init__(bus, "/com/contiautomotive/conn/cb/CbObject")
        self.dir = tempfile.mkdtemp(prefix="nachmi-emu-cb-")
        self.paths = {"m_dbPath": self.dir, "m_dbContactBookPath": os.path.join(self.dir, "cb%s.db" % MAC),
                      "m_dbCallHistoryPath": os.path.join(self.dir, "cb%s_ch.db" % MAC),
                      "m_dbInternalPath": os.path.join(self.dir, "cbInternal.db")}
        self.store(len(PEOPLE) - 1)  # the last vendor session left one contact fewer

    def store(self, n):
        people = PEOPLE[:n]
        write(self.paths["m_dbContactBookPath"], [("PIM_PHONE_BOOK", f, l, "", *pack(nums), "") for f, l, nums in people])
        write(self.paths["m_dbInternalPath"], [("PIM_ORIGIN_FAVORITE_1", f, l, "", *pack(nums[:1]), "") for f, l, nums in PEOPLE[:3]])
        write(self.paths["m_dbCallHistoryPath"], [(o, "", "", "", n + " ", "1 3 ", t) for o, n, t in CALLS])
        self.count = n

    def _say(self, *what):
        print("CB " + " ".join(str(w) for w in what), flush=True)

    @dbus.service.method(CB, in_signature="", out_signature="us")
    def cbmGetCurrentBTDevice(self):
        return 0, MAC

    @dbus.service.method(CB, in_signature="s", out_signature="us")
    def cbmGetConfigData(self, key):
        return (0, self.paths[key]) if key in self.paths else (1, "")

    @dbus.service.method(CB, in_signature="uuusx", out_signature="u")
    def cbmSetStatus(self, tid, kind, status, origin, contact):
        self._say("cbmSetStatus", int(tid), int(kind), int(status), origin, int(contact))
        if int(kind) == 2 and int(status) == 1:
            self.cbmStatusEvent(2, 1, MAC, tid, -1)
            self.cbmStatusEvent(1, 1, MAC, 0, 0)
            GLib.timeout_add(300, self._done)
        return 0

    def _done(self):
        self.store(len(PEOPLE))
        self.cbmStatusEvent(1, 2, MAC, 0, self.count)
        self.cbmStatusEvent(3, 1, "PIM_PHONE_BOOK", 0, 0)
        self.cbmStatusEvent(3, 1, "PIM_MIXED_CALLS", 0, 0)
        return False

    @dbus.service.signal(CB, signature="uusux")
    def cbmStatusEvent(self, kind, status, origin, tid, contact):
        pass


class ContactBook:
    def __init__(self, bus):
        self.names = [dbus.service.BusName(CB, bus)]
        self.cb = CbManager(bus)
