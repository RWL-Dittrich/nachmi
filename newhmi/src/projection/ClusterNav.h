// The phone's turn-by-turn guidance on the instrument cluster's own navigation widget, in place of the vendor
// navigation (which does not run with our HMI). nachmi-aa writes the phone's guidance to /tmp/nachmi-aa-nav
// (NACHMI_AA_NAV; tools-src/nachmi-aa/src/NavStatus.h has the format), read here every 500 ms; each change goes to the
// cluster as the vendor navigation's export frames would (NavExport.h): every message whose values changed, at once,
// and all of them again once a second while guidance runs (the vendor sends on change only; whether the cluster
// times out without repeats is not known); once more with the "no guidance" values when it ends. Over the Sensor
// Framework peer connection (setSignals, as CarOrders). Only when car writes are on (ADR-0020: the default; "none"
// or an id list without 91 turns it off) and the build is not the headless logger. Idea of feeding the cluster's
// widget from the phone: nac_unchained feature 06 (github.com/Omelnyk55/nac_unchained, author Omelnyk55); this code
// is our own.
#pragma once
#include "NavExport.h"
#include <QtCore/qhash.h>
#include <QtCore/qobject.h>
#include <QtCore/qtimer.h>

class ClusterNav : public QObject {
    Q_OBJECT
public:
    // send: whether the messages may go to the car; families: NavExport::families(NACHMI_CLUSTER_NAV)
    ClusterNav(bool send, int families, QObject *parent = nullptr);
    static int selfTest();  // NACHMI_SELFTEST: 0 if ok

private:
    void read();
    void send(bool all);  // all: every message, else those that changed
    QTimer poll, repeat;
    QByteArray last;
    NavGuidance now;
    bool sendOn;
    int families;
    NavExport exporter;
    QHash<QString, QByteArray> sent;  // per message: the bytes last sent
    QHash<QString, int> failures;
};
