#include "WheelKeys.h"
#include "../common/Log.h"
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

static void log(const QString &s) { logLine("keys", s); }

WheelKeys::WheelKeys()
    : path(qEnvironmentVariableIsSet("NACHMI_WHEEL_KEYS") ? QString(qgetenv("NACHMI_WHEEL_KEYS")) : QString("/dev/vuc_key"))
{
    retry.setInterval(1000);  // the vendor retries 4 times, 1 s apart
    connect(&retry, &QTimer::timeout, this, &WheelKeys::tryOpen);
}

WheelKeys::~WheelKeys()
{
    if (fd >= 0)
        ::close(fd);
}

void WheelKeys::start()
{
    tryOpen();
}

void WheelKeys::tryOpen()
{
    if (fd >= 0)
        return;
    fd = ::open(path.toLocal8Bit().constData(), O_RDONLY | O_NONBLOCK);
    if (fd < 0) {
        if (++tries <= 4) {
            retry.start();
        } else {
            retry.stop();
            log("cannot open " + path);
        }
        return;
    }
    retry.stop();
    notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, &WheelKeys::readRecord);
    log("reading " + path);
}

QString WheelKeys::keyName(int code)
{
    switch (code) {
    case 10: return "seekUp";
    case 11: return "seekDown";
    case 15: return "list";
    case 16: return "ok";     // thumbwheel push (INFO_HDC_OK_AUDIO)
    case 22: return "phone";  // INFO_HDC_TEL
    case 9:
    case 17: return "source";
    case 27: return "mute";
    case 30: return "voice";  // INFO_HDC_RECO_VOC: the assistant key (Google Assistant / Siri)
    default: return QString();
    }
}

// The keys under the screen (INFO_FMUX_*, libHmiCommon EHnetFlux): one menu each. Which physical key sends which code
// is from the enum, not seen on the car yet ("keys: panel ..." lines show it).
QString WheelKeys::panelName(int code)
{
    switch (code) {
    case 0: return "climate";      // INFO_FMUX_CLIMATE
    case 1: return "navigation";   // INFO_FMUX_NAV
    case 2: return "car";          // INFO_FMUX_DRIVE
    case 3: return "media";        // INFO_FMUX_MEDIA
    case 4:                        // INFO_FMUX_WEB
    case 5:                        // INFO_FMUX_CONFIG
    case 36: return "apps";        // INFO_FMUX_MENU
    case 6: return "phoneMenu";    // INFO_FMUX_PHONE (not the wheel's phone key, 22)
    case 33: return "energy";      // INFO_FMUX_HYBRID
    default: return QString();
    }
}

void WheelKeys::readRecord()
{
    unsigned char b[16];
    ssize_t n = ::read(fd, b, sizeof b);
    if (n <= 0) {
        if (n < 0 && (errno == EAGAIN || errno == EINTR))
            return;
        // A FIFO whose writer left (tests; the real device never ends), or a read error: reopen. Left open, an error
        // would wake us again at once, forever (100 % CPU on the GUI thread).
        if (n < 0)
            log(QString("read failed: %1, reopening").arg(strerror(errno)));
        notifier->setEnabled(false);
        notifier->deleteLater();  // we are in its signal
        notifier = 0;
        ::close(fd);
        fd = -1;
        tries = 0;
        retry.start();
        return;
    }
    log(QByteArray(reinterpret_cast<char *>(b), int(n)).toHex());
    if (n < 4)
        return;
    // Rotary (b1 2): the e-208's thumbwheel is rotary 1 (INFO_HDC_MOLETTE_RAD), one record per notch, b3 the signed
    // step; the car has no seek keys, the wheel is its seek. The vendor maps step < 0 to IPLUS (next).
    if (b[1] == 2) {
        if (b[2] == 0 && b[3] != 0)
            emit volumeKey();  // the knob (rotary 0)
        if (b[2] == 1 && b[3] != 0)
            emit pressed(static_cast<signed char>(b[3]) < 0 ? "seekUp" : "seekDown", "short");
        return;
    }
    if (b[1] != 1)
        return;
    int key = b[2];
    int press = static_cast<signed char>(b[3]);
    // a key under the screen acts on the press itself (no wait for the release); its later records are ignored
    QString panel = panelName(key);
    if (!panel.isEmpty()) {
        if (press == 0) {
            log(QString("panel %1 (code %2)").arg(panel).arg(key));
            emit pressed(panel, "short");
        }
        return;
    }
    QString name = keyName(key);
    if (name.isEmpty()) {
        if (press == 0)
            log(QString("code %1 not mapped").arg(key));
        if (press == 0 && (key == 12 || key == 13))
            emit volumeKey();  // the wheel's volume up / down
        return;
    }
    bool isShort = press == 1 || press == 5, isLong = press == 2 || press == 6;
    if (press == 0) {  // a new press starts
        lastKey = -1;
        lastLong = false;
        return;
    }
    if (isLong && !(lastKey == key && lastLong)) {
        lastKey = key;
        lastLong = true;
        emit pressed(name, "long");
    } else if (isShort && lastKey != key && !lastLong) {
        lastKey = key;
        emit pressed(name, "short");
    } else if (press == 9) {  // released: the next press counts again
        lastKey = -1;
        lastLong = false;
    }
}
