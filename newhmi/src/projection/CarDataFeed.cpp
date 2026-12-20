#include "CarDataFeed.h"
#include "VendorCarPlay.h"
#include "../car/Position.h"
#include "../common/Log.h"
#include <QtCore/qdatetime.h>
#include <QtCore/qfile.h>
#include <QtCore/qsavefile.h>
#include <QtQml/qqmlpropertymap.h>
#include <cmath>

CarDataFeed::CarDataFeed(Position &position, QQmlPropertyMap &carData, VendorCarPlay &carPlay)
    : position(position), carData(carData), carPlay(carPlay),
      file(qEnvironmentVariableIsSet("NACHMI_AA_CAR_FILE") ? QString(qgetenv("NACHMI_AA_CAR_FILE"))
                                                           : QString("/tmp/nachmi-aa-car"))
{
    QFile::remove(file);  // a stale one from an earlier run
    connect(&timer, &QTimer::timeout, this, &CarDataFeed::tick);
    timer.start(1000);
}

CarDataFeed::~CarDataFeed()
{
    QFile::remove(file);
}

// ddmm.mmmm,N / dddmm.mmmm,E
static QByteArray coord(double deg, int degDigits, char pos, char neg)
{
    double a = std::fabs(deg);
    int d = int(a);
    double m = (a - d) * 60;
    return QByteArray::number(d).rightJustified(degDigits, '0') + QByteArray::number(m, 'f', 4).rightJustified(7, '0')
        + ',' + (deg < 0 ? neg : pos);
}

static QByteArray sentence(const QByteArray &body)
{
    quint8 sum = 0;
    for (char c : body)
        sum ^= quint8(c);
    return '$' + body + '*' + QByteArray::number(sum, 16).toUpper().rightJustified(2, '0') + "\r\n";
}

QByteArray CarDataFeed::gga(double lat, double lon, double alt, int satellites, const QDateTime &utc)
{
    return sentence("GPGGA," + utc.toString("hhmmss.zzz").left(9).toLatin1() + ',' + coord(lat, 2, 'N', 'S') + ','
                    + coord(lon, 3, 'E', 'W') + ",1," + QByteArray::number(satellites).rightJustified(2, '0')
                    + ",1.0," + QByteArray::number(alt, 'f', 1) + ",M,,M,,");
}

QByteArray CarDataFeed::rmc(double lat, double lon, double speedMs, double heading, const QDateTime &utc)
{
    return sentence("GPRMC," + utc.toString("hhmmss.zzz").left(9).toLatin1() + ",A," + coord(lat, 2, 'N', 'S') + ','
                    + coord(lon, 3, 'E', 'W') + ',' + QByteArray::number(speedMs * 1.943844, 'f', 1) + ','
                    + QByteArray::number(heading, 'f', 1) + ',' + utc.toString("ddMMyy").toLatin1() + ",,,A");
}

// A known fix gives known sentences (checksums from a separate Python XOR).
bool CarDataFeed::selfTest()
{
    QDateTime t(QDate(2026, 11, 1), QTime(20, 9, 15, 300), Qt::UTC);
    return gga(52.25, 5.505, 10.32, 7, t)
            == "$GPGGA,200915.30,5215.0000,N,00530.3000,E,1,07,1.0,10.3,M,,M,,*" + QByteArray("4C\r\n")
        && rmc(-52.25, -5.505, 10, 290.797, t)
            == "$GPRMC,200915.30,A,5215.0000,S,00530.3000,W,19.4,290.8,011126,,,A*" + QByteArray("61\r\n");
}

void CarDataFeed::tick()
{
    const QVariantMap &p = position.values;
    const bool fix = position.fix();
    QByteArray out = "fix=" + QByteArray(fix ? "1" : "0") + '\n';
    auto put = [&out](const char *key, const QVariant &v) {
        if (v.isValid())  // as a number: GENIVI's byte keys would print as characters
            out += QByteArray(key) + '=' + QByteArray::number(v.toDouble(), 'g', 12) + '\n';
    };
    if (fix) {
        put("lat", p.value("32"));
        put("lon", p.value("33"));
        put("alt", p.value("34"));
        put("heading", p.value("48"));
        put("speed", p.value("49"));
        put("accuracy", p.value("131"));
        put("satUsed", p.value("192"));
        put("satView", p.value("194"));
    }
    put("soc", carData.value("soc"));
    put("odometer", carData.value("odometer"));
    put("range", carData.value("range"));
    put("outsideTemp", carData.value("outsideTemp"));
    put("capacityWh", carData.value("capacityWh"));  // Energy's learned usable capacity
    if (carData.value("lowBattery").isValid())
        put("lowBattery", carData.value("lowBattery").toBool() ? 1 : 0);
    if (carData.value("parkingBrake").isValid())
        put("parkingBrake", carData.value("parkingBrake").toBool() ? 1 : 0);
    put("yawRate", carData.value("yawRate"));  // deg/s, + = turning left (GENIVI, assumed)
    QSaveFile f(file);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(out);
        f.commit();
    }

    if (fix) {
        const QDateTime now = QDateTime::currentDateTimeUtc();
        const double lat = p.value("32").toDouble(), lon = p.value("33").toDouble();
        carPlay.setLocation(gga(lat, lon, p.value("34").toDouble(), p.value("192").toInt(), now),
                            rmc(lat, lon, p.value("49").toDouble(), p.value("48").toDouble(), now));
    }
    carPlay.setVehicleInfo(carData.value("outsideTemp"), carData.value("range"), carData.value("lowBattery"));
}
