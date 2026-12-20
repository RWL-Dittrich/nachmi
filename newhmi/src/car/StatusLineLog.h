// Vendor climate status line (car-controls/climate-endpoints.md §3), logged on change only, every second. Not shown:
// when the vendor climate app runs (sensorlog.cmd), these lines say what the raw signal changes meant.
#pragma once
#include <QtCore/qobject.h>
#include <QtCore/qtimer.h>

class StatusLineLog : public QObject {
public:
    StatusLineLog();

private:
    void poll();

    QTimer timer;
    QString last;
};
