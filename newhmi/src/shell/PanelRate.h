// The panel's refresh rate and the 60 Hz test (Developer settings; owner, 2026-11-06). The centre display runs at
// 49.65 Hz (pixel clock 71.46 MHz, notes/hardware.md), so Android Auto's 30 fps video judders; at 60 Hz it would not.
// 60 Hz needs ~86 MHz, past what the vendor set and about at the i.MX6 LVDS bridge's 85 MHz single-link limit, and the
// panel's own limit is unknown: so it is only a test. test60() keeps the resolution and timing and only raises the
// pixel clock (FBIOPUT_VSCREENINFO on /dev/fb0); unless keep() comes within 10 s, the old clock is put back, also when
// the picture is gone (nothing to tap then). The old clock is also written to kSaved first: if we end or crash during
// a test, the next start puts it back. Kept (owner, 2026-11-08: "an option in developer settings to enable or disable
// 60 Hz, experimental"): saved in system.json ("panel60") and set again at each start of ours; revert() turns it off.
// When we end, the panel gets the vendor's own clock back (the vendor HMI then runs as before); the glovebox stick
// (nachmi-off) is the way out if a start at 60 Hz ever showed nothing.
// QML `panelRate`: hz (the panel's rate now, 0 = unknown), countdown (s left of a test, 0 = none), testing, message;
// test60(), keep(), revert() (back to the vendor's clock, and off).
#pragma once
#include <QtCore/qobject.h>
#include <QtCore/qstring.h>
#include <QtCore/qtimer.h>
#include <stdint.h>

class SystemStore;

class PanelRate : public QObject {
    Q_OBJECT
    Q_PROPERTY(double hz READ hz NOTIFY changed)
    Q_PROPERTY(int countdown READ countdown NOTIFY changed)
    Q_PROPERTY(bool testing READ testing NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
public:
    explicit PanelRate(SystemStore &store);
    ~PanelRate();
    double hz() const { return hz_; }
    int countdown() const { return countdown_; }
    bool testing() const { return countdown_ > 0; }
    QString message() const { return message_; }
    Q_INVOKABLE void test60();
    Q_INVOKABLE void keep();
    Q_INVOKABLE void revert();

    // the pixel clock (ps per pixel) for a refresh rate with these totals; pure, for the self-test
    static uint32_t pixclockFor(uint32_t htotal, uint32_t vtotal, double hz);
    static int selfTest();  // NACHMI_SELFTEST

signals:
    void changed();

private:
    bool setPixclock(uint32_t ps);  // false (message set) when /dev/fb0 cannot be read or set
    bool set60();                    // the 60 Hz clock for the panel's own timing
    void read();                     // hz_ from /dev/fb0
    void tick();
    static const char *const kSaved;
    double hz_ = 0;
    int countdown_ = 0;
    SystemStore &store;
    uint32_t original = 0;  // the vendor's pixel clock (49.65 Hz)
    QString message_;
    QTimer timer;
};
