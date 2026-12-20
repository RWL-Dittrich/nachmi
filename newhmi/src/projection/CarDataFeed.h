// Car data for the phones (notes/projection-vehicle-data.md). Once a second it hands the GPS position (Position)
// and the car values in carData (soc, range, outsideTemp, lowBattery, parkingBrake, yawRate from SensorReader;
// capacityWh from Energy) to:
// - nachmi-aa (our Android Auto): a key=value state file, NACHMI_AA_CAR_FILE (default /tmp/nachmi-aa-car), written
//   atomically; nachmi-aa's SensorService reads it like the night-mode file. A key is left out while unknown.
// - CarPlay (VendorCarPlay): NMEA $GPGGA/$GPRMC sentences and the vehicle status (outside temperature, range,
//   range warning), which the vendor's CarPlay and drive apps used to send.
#pragma once
#include <QtCore/qobject.h>
#include <QtCore/qtimer.h>

class Position;
class QQmlPropertyMap;
class VendorCarPlay;

class CarDataFeed : public QObject {
    Q_OBJECT
public:
    CarDataFeed(Position &position, QQmlPropertyMap &carData, VendorCarPlay &carPlay);
    ~CarDataFeed();

    // NMEA 0183 sentences with checksum and CRLF; time in UTC. Public for the self-check.
    static QByteArray gga(double lat, double lon, double alt, int satellites, const QDateTime &utc);
    static QByteArray rmc(double lat, double lon, double speedMs, double heading, const QDateTime &utc);
    static bool selfTest();

private:
    void tick();
    Position &position;
    QQmlPropertyMap &carData;
    VendorCarPlay &carPlay;
    QString file;
    QTimer timer;
};
