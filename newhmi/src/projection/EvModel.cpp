#include "EvModel.h"
#include "../common/Log.h"
#include <QtCore/qfile.h>
#include <QtCore/qlist.h>
#include <QtCore/qsavefile.h>
#include <cmath>
#include <cstring>

namespace EvModel {

double wheelPower(double v)
{
    return qMax((135.0 + 1.4 * v + 0.43 * v * v) * v, 0.0);  // make-ev-model.py ROAD_LOAD
}

double drivetrainLoss(double v, double p, double share)
{
    return 100 + 8 * v + 0.4 * v * v + share * p + 6e-7 * p * p;
}

double auxPower(double t, double perK)
{
    return 300 + qMin(perK * qMax(18 - t, 0.0), 7000.0) + 40 * qMax(t - 24, 0.0);
}

// protobuf, wire level (as make-ev-model.py)
struct Field { int id, wire; quint64 n; QByteArray data; };  // wire 0: n; 5: n = the float's bits; 2: data

static bool parse(const QByteArray &b, QList<Field> &out)
{
    int i = 0;
    auto varint = [&b, &i](quint64 &n) {
        n = 0;
        for (int s = 0; i < b.size() && s < 64; s += 7) {
            const quint8 c = quint8(b[i++]);
            n |= quint64(c & 0x7f) << s;
            if (c < 0x80)
                return true;
        }
        return false;
    };
    while (i < b.size()) {
        quint64 k, n = 0;
        if (!varint(k))
            return false;
        Field f{ int(k >> 3), int(k & 7), 0, QByteArray() };
        if (f.wire == 0) {
            if (!varint(f.n))
                return false;
        } else if (f.wire == 5) {
            if (i + 4 > b.size())
                return false;
            quint32 bits;
            std::memcpy(&bits, b.constData() + i, 4);  // little-endian, as both the laptop and the unit
            f.n = bits;
            i += 4;
        } else if (f.wire == 2) {
            if (!varint(n) || n > quint64(b.size() - i))
                return false;
            f.data = b.mid(i, int(n));
            i += int(n);
        } else {
            return false;
        }
        out << f;
    }
    return true;
}

static QByteArray varint(quint64 n)
{
    QByteArray out;
    do {
        out += char((n & 0x7f) | (n > 0x7f ? 0x80 : 0));
        n >>= 7;
    } while (n);
    return out;
}

static QByteArray u(int f, double x)  // uint64, rounded as Python's round(); 0 left out, as the Ford's encoder does
{
    const quint64 n = quint64(std::nearbyint(x));
    return n ? varint(quint64(f) << 3) + varint(n) : QByteArray();
}

static QByteArray m(int f, const QByteArray &data)
{
    return varint(quint64(f) << 3 | 2) + varint(quint64(data.size())) + data;
}

static QByteArray fl(int f, quint32 bits)  // a float, by its bits; 0 left out
{
    return bits ? varint(quint64(f) << 3 | 5) + QByteArray(reinterpret_cast<const char *>(&bits), 4) : QByteArray();
}

static double asFloat(quint32 bits)
{
    float x;
    std::memcpy(&x, &bits, 4);
    return x;
}

bool rewrite(const QByteArray &in, double share, double perK, QByteArray &out)
{
    QList<Field> batch, model;
    if (!parse(in, batch) || batch.size() != 1 || batch[0].id != 23 || batch[0].wire != 2 || !parse(batch[0].data, model))
        return false;
    QByteArray made;
    bool loss = false, aux = false;
    for (const Field &f : model) {
        if (f.wire != 2)
            return false;
        QList<Field> in1;
        if (f.id == 3) {  // rows of (speed, points of (wheel power, loss))
            if (!parse(f.data, in1))
                return false;
            QByteArray rows;
            for (const Field &row : in1) {
                QList<Field> in2;
                if (row.id != 7 || row.wire != 2 || !parse(row.data, in2))
                    return false;
                quint32 speed = 0;
                QByteArray points;
                for (const Field &x : in2) {
                    QList<Field> in3;
                    if (x.id == 1 && x.wire == 5) {
                        speed = quint32(x.n);
                    } else if (x.id == 2 && x.wire == 2 && parse(x.data, in3)) {
                        double p = 0;
                        for (const Field &y : in3)
                            if (y.id == 1 && y.wire == 0)
                                p = double(y.n);
                        points += m(2, u(1, p) + m(2, u(1, drivetrainLoss(asFloat(speed), p, share))));
                    } else {
                        return false;
                    }
                }
                rows += m(7, fl(1, speed) + points);
            }
            made += m(3, rows);
            loss = true;
        } else if (f.id == 7) {  // one entry per outside temperature
            if (!parse(f.data, in1) || in1.isEmpty() || in1[0].id != 1 || in1[0].wire != 5)
                return false;
            const quint32 t = quint32(in1[0].n);
            made += m(7, fl(1, t) + m(2, QByteArray()) + m(3, QByteArray()) + m(4, u(1, auxPower(asFloat(t), perK))));
            aux = true;
        } else {
            made += m(f.id, f.data);
        }
    }
    if (!loss || !aux)
        return false;
    out = m(23, made);
    return true;
}

void update(const QString &path, double share, double perK, double km)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QByteArray in = f.readAll();
    f.close();
    QByteArray out;
    const QString what = QString("loss share %1, auxiliary %2 W/K below 18 °C (%3)").arg(share, 0, 'f', 3).arg(perK, 0, 'f', 0)
                             .arg(km > 0 ? QString("learned from %1 km").arg(km, 0, 'f', 0) : QString("defaults"));
    if (!rewrite(in, share, perK, out)) {
        logLine("energy", "maps model: " + path + " is not in the expected layout, left as it is; " + what);
        return;
    }
    if (out != in) {
        QSaveFile s(path);
        if (!s.open(QIODevice::WriteOnly) || s.write(out) != out.size() || !s.commit()) {
            logLine("energy", "maps model: cannot write " + path);
            return;
        }
    }
    logLine("energy", QString("maps model: %1; %2 kWh/100 km at 90 km/h and 10 °C").arg(what)
                          .arg((wheelPower(25) + drivetrainLoss(25, wheelPower(25), share) + auxPower(10, perK)) / 25 / 36, 0, 'f', 1));
}

// A small model in the layout of make-ev-model.py: written with one pair of numbers, rewritten with another and back.
bool selfTest()
{
    auto flt = [](float x) { quint32 b; std::memcpy(&b, &x, 4); return b; };
    auto make = [&flt](double share, double perK) {
        QByteArray rows, aux;
        for (float v : { 0.0f, 12.5f, 33.3f }) {
            QByteArray points;
            for (int p = 0; p < 3 * 2100; p += 2100)
                points += m(2, u(1, p) + m(2, u(1, drivetrainLoss(v, p, share))));
            rows += m(7, fl(1, flt(v)) + points);
        }
        for (float t : { -22.5f, 7.5f, 27.5f })
            aux += m(7, fl(1, flt(t)) + m(2, QByteArray()) + m(3, QByteArray()) + m(4, u(1, auxPower(t, perK))));
        return m(23, m(1, QByteArray("battery")) + m(2, QByteArray("road")) + m(3, rows) + m(4, QByteArray("dc")) + aux
                         + m(8, QByteArray("times")) + m(9, QByteArray("\x12\x00", 2)));
    };
    const QByteArray a = make(0.124, 381), b = make(0.2, 300);
    QByteArray out, back, bad;
    const bool ok = rewrite(a, 0.124, 381, out) && out == a && rewrite(a, 0.2, 300, out) && out == b && out != a
                    && rewrite(out, 0.124, 381, back) && back == a && !rewrite(QByteArray("nonsense"), 0.1, 300, bad)
                    && !rewrite(m(23, m(1, QByteArray("battery"))), 0.1, 300, bad) && bad.isEmpty();
    logLine("energy", QString("maps model self-check %1").arg(ok ? "ok" : "FAILED"));
    return ok;
}

}
