// Climate orders from our buttons (ADR-0009, car-controls/climate-endpoints.md §2.2), sent over the Sensor Framework
// peer connection. QML: carOrders.send(id, 1) on finger down, send(id, 0) on finger up; carOrders.canWrite(id).
// Off unless NACHMI_WRITES lists order ids ("262,265") or says "all".
#pragma once
#include <QtCore/qhash.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>

class SensorReader;

class CarOrders : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString writeIds READ writeIdsText CONSTANT)
public:
    CarOrders(SensorReader &reader, const QByteArray &allowed);

    Q_INVOKABLE bool canWrite(int id) const { return writeIds.contains(id); }
    // One button edge, value 1 = finger down, 0 = up. Unknown ids are rejected (QML is not trusted with the car).
    Q_INVOKABLE void send(int id, int value);
    // Every held button released, waiting for each send (at quit).
    void releaseAll();

private:
    void sendOrder(int id, int value, bool block);
    QString writeIdsText() const;

    SensorReader &reader;
    QList<int> writeIds;  // ids NACHMI_WRITES allows
    QList<int> pressed;
    int pressCount = 0;  // numbers each press, so a timer knows its own press
    QHash<int, int> pressOf;  // order id -> number of its current press
};
