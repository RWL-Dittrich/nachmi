// The binary protocol of the car's radio core brsCore (notes/radio-stack.md §3): commands go in
// RadioMessageInterface.radioCommand(ay), messages come back in the radioMessage(ay) signal. Pure functions, no
// D-Bus: self-tested with bytes recorded on the car (radioSelfTest, test/climate-check.sh runs NACHMI_SELFTEST).
// Frame: <d0 command | e0 message> <op> <length u16 BE> <payload, big-endian>.
#pragma once
#include <QtCore/qbytearray.h>
#include <QtCore/qlist.h>
#include <QtCore/qstring.h>

namespace radio {

// Bands as brsCore names them in commands (ITuner EBandCommand) and lists (EListType).
enum Band { kMw = 1, kLw = 2, kFm = 3, kDab = 4 };
enum ListType { kListAm = 0, kListFm = 1, kListDab = 2, kListPresets = 3 };

// One station as brsCore reports it in lists (e0 24), presets (e0 43) and the station status (e0 aa).
struct Station {
    int index = -1;     // place in the list, or the preset number (0-based)
    int uid = -1;       // brsCore's handle: tune with it, store it as a preset
    int band = 0;       // record band: 3 FM, 4 DAB, 5 DAB+ (seen), 1/2 AM
    quint32 id = 0;     // RDS PI or DAB SId (logos are named after it)
    quint32 freq = 0;   // kHz on FM/AM; on DAB a channel number (1b = 27 seen)
    QString name;       // PS name / DAB service label, trailing blanks removed
    QString ensemble;   // DAB ensemble label, empty on FM
    int pty = 0;        // programme type 0..31
    int quality = -1;   // status only: average signal quality 0..100 (FM 47..98 seen; DAB 100 or 0)
    int presetIndex = -1;  // status only: the preset slot this station is stored in, -1 none
    bool isDab() const { return band == 4 || band == 5; }
    bool isFm() const { return band == 3; }
};

QByteArray command(quint8 op, const QByteArray &payload = QByteArray());
QByteArray u16(int v);
QByteArray u32(quint32 v);

// Message op of a frame from brsCore (0 when it is not an e0 message), and its payload.
int messageOp(const QByteArray &frame);
QByteArray payload(const QByteArray &frame);

// e0 24 list contents: header (list type, current index, total, count), then stations. Returns false if malformed;
// entries decoded before a cut-off are kept (the bus log cuts long frames).
bool parseList(const QByteArray &payload, int &listType, int &currentIndex, QList<Station> &out);
// e0 43 preset list: header (u16, u16, first, last), then stations whose index is the preset number.
bool parsePresets(const QByteArray &payload, QList<Station> &out);
// e0 11 (after a band switch) / e0 13 (after a tune) / e0 aa (every ~0.5 s) station status: the station playing
// now (vendor decoder tunerTuneInformation, notes/radio-recording-results.md §2).
bool parseStatus(const QByteArray &payload, Station &out);
// e0 61 / e0 62 radio text: source (0 RDS, 1 DLS) and the text, empty when the station sends none. RDS sends a
// fixed length of 64 but only the text up to \r.
bool parseRadioText(const QByteArray &payload, int &source, QString &text);
// e0 25 list changed: list type and its entry count.
bool parseListChanged(const QByteArray &payload, int &listType, int &count);
// e0 22 list build progress: percent (0 after a cancel) and list type.
bool parseBuildProgress(const QByteArray &payload, int &percent, int &listType);
// e0 a2 / a3 tuner state: 0 idle, 1 tuning, 3 seeking, 4 list build, 5 band change.
enum TunerState { kIdle = 0, kTuning = 1, kSeeking = 3, kBuilding = 4, kBandChange = 5 };
// e0 17 search indication (FM seek): the frequency passed, kHz.
bool parseU32(const QByteArray &payload, quint32 &value);

// Programme type name (RDS PTY, European table), "" for 0.
QString ptyName(int pty);

int radioSelfTest();

}  // namespace radio
