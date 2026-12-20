#include "RadioProtocol.h"
#include <stdio.h>

namespace radio {

QByteArray u16(int v)
{
    QByteArray b;
    b.append(char((v >> 8) & 0xff)).append(char(v & 0xff));
    return b;
}

QByteArray u32(quint32 v)
{
    return u16(int(v >> 16)) + u16(int(v & 0xffff));
}

QByteArray command(quint8 op, const QByteArray &payload)
{
    QByteArray f;
    f.append(char(0xd0)).append(char(op));
    return f + u16(payload.size()) + payload;
}

int messageOp(const QByteArray &frame)
{
    return frame.size() >= 4 && quint8(frame[0]) == 0xe0 ? quint8(frame[1]) : 0;
}

QByteArray payload(const QByteArray &frame)
{
    return frame.mid(4);
}

// Reads big-endian fields; any read past the end sets `bad` and returns 0, so parsers check once at the end.
struct Reader {
    const QByteArray &b;
    int pos;
    bool bad = false;
    Reader(const QByteArray &data, int start = 0) : b(data), pos(start) {}
    bool has(int n) { if (pos + n > b.size()) bad = true; return !bad; }
    int u8() { return has(1) ? quint8(b[pos++]) : 0; }
    int u16() { if (!has(2)) return 0; int v = (quint8(b[pos]) << 8) | quint8(b[pos + 1]); pos += 2; return v; }
    quint32 u32() { quint32 hi = quint32(u16()); return (hi << 16) | quint32(u16()); }
    void skip(int n) { if (has(n)) pos += n; }
    QString str() {  // u8 length + UTF-8 bytes ("5A Fryslân"), trailing blanks and NULs removed
        int n = u8();
        if (!has(n)) return QString();
        QString s = QString::fromUtf8(b.mid(pos, n));
        pos += n;
        while (s.endsWith(' ') || s.endsWith(QChar(0)))
            s.chop(1);
        return s;
    }
};

// Common part of list and preset entries (aarecon e0 24 / e0 43):
// index u16, uid u16, band u8, id u32, freq u32, ensemble id u16, ECC u8, ffff, ensemble str, ffff, name str, pty u8,
// 6 bytes
static Station readEntry(Reader &r)
{
    Station s;
    s.index = r.u16();
    s.uid = r.u16();
    s.band = r.u8();
    s.id = r.u32();
    s.freq = r.u32();
    r.skip(2 + 1 + 2);
    s.ensemble = r.str();
    r.skip(2);
    s.name = r.str();
    s.pty = r.u8();
    r.skip(6);  // flags, not decoded (one changes on the preset playing now)
    return s;
}

bool parseList(const QByteArray &p, int &listType, int &currentIndex, QList<Station> &out)
{
    Reader r(p);
    listType = r.u8();
    currentIndex = r.u16();
    r.u16();  // total
    int count = r.u16();
    if (r.bad)
        return false;
    for (int i = 0; i < count; i++) {
        Station s = readEntry(r);
        if (r.bad)
            break;
        out << s;
    }
    return true;
}

bool parsePresets(const QByteArray &p, QList<Station> &out)
{
    Reader r(p);
    r.u16();
    int count = r.u16();
    r.u16();  // first
    r.u16();  // last
    if (r.bad)
        return false;
    for (int i = 0; i < count; i++) {
        Station s = readEntry(r);
        if (r.bad)
            break;
        out << s;
    }
    return true;
}

// u32 update bitmap, uid u16, band u8, freq u32, id u32, ECC u8, ffff, name str, pty u8,
// 6 bytes [?, ?, announcement, audio type, average signal quality, ?], ffff, ensemble str, ensemble id u16,
// preset index u16 (ffff none)
bool parseStatus(const QByteArray &p, Station &s)
{
    Reader r(p);
    r.skip(4);
    s.uid = r.u16();
    s.band = r.u8();
    s.freq = r.u32();
    s.id = r.u32();
    r.skip(1 + 2);
    s.name = r.str();
    s.pty = r.u8();
    r.skip(4);
    s.quality = r.u8();
    r.skip(1 + 2);
    s.ensemble = r.str();
    r.u16();
    int preset = r.u16();
    s.presetIndex = r.bad || preset == 0xffff ? -1 : preset;
    return s.uid >= 0 && r.pos > 14;
}

// source u8, state u8 (0 unavailable, 1 acquiring, 2 available), length u16, text, 5 bytes
bool parseRadioText(const QByteArray &p, int &source, QString &text)
{
    Reader r(p);
    source = r.u8();
    int state = r.u8();
    int n = r.u16();
    if (r.bad)
        return false;
    QByteArray t = p.mid(r.pos, qMin(n, p.size() - r.pos));  // RDS: length 64, text only up to \r
    int end = t.indexOf('\r');
    if (end >= 0)
        t.truncate(end);
    end = t.indexOf('\0');
    if (end >= 0)
        t.truncate(end);
    text = state == 2 ? QString::fromUtf8(t).trimmed() : QString();
    return true;
}

bool parseBuildProgress(const QByteArray &p, int &percent, int &listType)
{
    Reader r(p);
    percent = r.u8();
    listType = r.u8();
    return !r.bad;
}

bool parseU32(const QByteArray &p, quint32 &value)
{
    Reader r(p);
    value = r.u32();
    return !r.bad;
}

bool parseListChanged(const QByteArray &p, int &listType, int &count)
{
    Reader r(p);
    listType = r.u8();
    count = r.u16();
    return !r.bad;
}

QString ptyName(int pty)
{
    static const char *names[] = { "", "News", "Current affairs", "Information", "Sport", "Education", "Drama",
                                   "Culture", "Science", "Varied", "Pop", "Rock", "Easy listening", "Light classical",
                                   "Classical", "Other music", "Weather", "Finance", "Children", "Social affairs",
                                   "Religion", "Phone-in", "Travel", "Leisure", "Jazz", "Country", "National music",
                                   "Oldies", "Folk", "Documentary", "Alarm test", "Alarm" };
    return pty > 0 && pty < 32 ? QString(names[pty]) : QString();
}

// ---------------------------------------------------------------------------------------------------- self-test
// The bus log cuts long frames, sometimes mid-byte; fromHex reads an odd-length string from the end, so drop the half byte.
static QByteArray hex(const char *h) { QByteArray s(h); s.truncate(s.size() & ~1); return QByteArray::fromHex(s); }

static int fail(const char *what, const QString &got)
{
    fprintf(stderr, "radio selftest: FAIL %s (got %s)\n", what, qPrintable(got));
    return 1;
}

int radioSelfTest()
{
    // Frames recorded on the car (work/stick-archive/2026-10-30-aarecon/aarecon/dbus.log).
    if (command(0xb0, hex("020e")).toHex() != "d0b00002020e")
        return fail("init command", command(0xb0, hex("020e")).toHex());
    if (command(0x40, u16(0) + u16(23) + hex("01")).toHex() != "d04000050000001701")
        return fail("preset range command", "");

    Station st;
    QByteArray status = hex("e0aa004d005000000024050000001b000083c7e3ffff10353338202020202020202020202020200a1d0000026400ffff104441422b20202020202020202020202080080001ffff00010100500300000002");
    if (messageOp(status) != 0xaa || !parseStatus(payload(status), st))
        return fail("status parse", "");
    if (st.name != "538" || st.uid != 0x24 || st.id != 0x83c7 || !st.isDab() || st.ensemble != "DAB+" || ptyName(st.pty) != "Pop")
        return fail("status fields", QString("%1 uid %2 id %3 band %4 ens %5 pty %6").arg(st.name).arg(st.uid)
                    .arg(st.id, 0, 16).arg(st.band).arg(st.ensemble).arg(st.pty));

    QByteArray list = hex("e0240310010004001500150000000303000083d300017d400000ffffff00ffff0831303025204e4c200a01000002000000010004030000803800019a280000ffffff00ffff08315a574f4c4c45201c0100000000000002000603000083d1000174440000ffffff00ffff08424e5220202020200101000002000000030007030000841700015ec80000ffffff00ffff08464c45564f4c4e440201000000000000040001030000171e00017b4c0000ffffff00ffff082020474f4e47202000000000000");
    int type = -1, cur = -1;
    QList<Station> fm;
    if (!parseList(payload(list), type, cur, fm) || type != kListFm || cur != 4 || fm.size() < 4)
        return fail("FM list", QString("type %1 cur %2 n %3").arg(type).arg(cur).arg(fm.size()));
    if (fm[0].name != "100% NL" || fm[0].freq != 97600 || fm[0].uid != 3 || fm[1].freq != 105000 || fm[2].name != "BNR"
        || fm[3].name != "FLEVOLND" || !fm[0].isFm())
        return fail("FM entries", fm[0].name + " " + QString::number(fm[0].freq) + " " + fm[2].name);

    QByteArray presets = hex("e043010b00050005000000170000000205000082a50000001b8008e3ffff104441422b202020202020202020202020ffff05534c414d210a0001000000000001002405000083c70000001b8008e3ffff104441422b202020202020202020202020ffff033533380a0001000000020002002905000083c80000001b8008e3ffff104441422b202020202020202020202020ffff06516d757369630a0001000000000003003a05000083c60000001b8008e3ffff104441422b202020202020202020202");
    QList<Station> pr;
    if (!parsePresets(payload(presets), pr) || pr.size() < 3)
        return fail("presets", QString::number(pr.size()));
    if (pr[0].name != "SLAM!" || pr[0].index != 0 || pr[1].name != "538" || pr[1].uid != 0x24 || pr[2].name != "Qmusic"
        || pr[2].index != 2 || pr[1].ensemble != "DAB+")
        return fail("preset entries", pr[0].name + "/" + pr[1].name + "/" + pr[2].name);

    // FM status (radiorec 2026-10-31): 1ZWOLLE 105.0, PI 8038, quality 0x62, no preset
    QByteArray fmStatus = hex("e0aa003500000000000403" "00019a28" "00008038" "00ffff" "08315a574f4c4c4520" "0a" "ff0001016200" "ffff00" "0000ffff");
    if (!parseStatus(payload(fmStatus), st) || st.name != "1ZWOLLE" || st.freq != 105000 || !st.isFm() || st.quality != 0x62
        || st.presetIndex != -1 || !st.ensemble.isEmpty())
        return fail("FM status", QString("%1 %2 q %3 preset %4").arg(st.name).arg(st.freq).arg(st.quality).arg(st.presetIndex));
    // DAB status with a UTF-8 ensemble ("5A Fryslân") and preset index 1
    QByteArray utf = hex("e0aa0034" "00000000" "008e05" "00000000" "000083c7" "e3ffff" "03353338" "0a" "000000006400" "ffff"
                         "0b354120467279736cc3a26e" "8008" "0001");
    if (!parseStatus(payload(utf), st) || st.ensemble != QString::fromUtf8("5A Frysl\xc3\xa2n") || st.presetIndex != 1 || st.quality != 100)
        return fail("UTF-8 ensemble / preset index", st.ensemble + " " + QString::number(st.presetIndex));
    int src = -1;
    QString text;
    QByteArray rt = hex("e06200140102000b524144494f203d203533380000000000");
    if (!parseRadioText(payload(rt), src, text) || src != 1 || text != "RADIO = 538")
        return fail("radio text", text);
    if (!parseRadioText(payload(hex("e0620009010000000000000000")), src, text) || !text.isEmpty())
        return fail("empty radio text", text);
    // RDS: length 64, text up to \r (radiorec)
    QByteArray rds = hex("e0620035" "00020040" "4a6520686f6f7274205061756c20436172726163" "6b206d657420446f6e277420536865642041205465"
                         "61720d" "0000000000");
    if (!parseRadioText(payload(rds), src, text) || src != 0 || text != "Je hoort Paul Carrack met Don't Shed A Tear")
        return fail("RDS radio text", text);

    int count = 0;
    if (!parseListChanged(payload(hex("e02500080100150004010000")), type, count) || type != kListFm || count != 0x15)
        return fail("list changed", QString::number(count));
    fprintf(stderr, "radio selftest: ok\n");
    return 0;
}

}  // namespace radio
