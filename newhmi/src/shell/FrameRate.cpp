#include "FrameRate.h"
#include "../common/Log.h"
#include <QtCore/qcoreevent.h>
#include <QtCore/qstringlist.h>
#include <QtGui/qevent.h>

FrameRate::FrameRate()
{
    slowTimer.setSingleShot(true);
    slowTimer.setInterval(500);
    connect(&slowTimer, &QTimer::timeout, [this]() { setFast(false); });
    // Something set 25 fps back once with nothing of the vendor's running that could (car 2026-11-20, 17:24, after
    // the reverse camera; 7 minutes of Android Auto at 25 fps): the 50 fps is asked again every 30 s while it lasts.
    keepFast.setInterval(30000);
    connect(&keepFast, &QTimer::timeout, [this]() { run("/usr/bin/xs-output-control -o 0 -i 1 >/dev/null 2>&1"); });
#ifndef NACHMI_NO_IVI
    shell.setProcessChannelMode(QProcess::ForwardedChannels);  // their output in our log, as before
    shell.start("/bin/sh", QStringList());
#endif
}

FrameRate::~FrameRate()
{
    if (fast_)
        setFast(false);
#ifndef NACHMI_NO_IVI
    shell.waitForBytesWritten(1000);
    shell.closeWriteChannel();
    shell.waitForFinished(3000);  // the end must run before nachmi.cmd restores the vendor HMI
#endif
}

void FrameRate::setAnimating(bool on)
{
    if (on != animating_) {
        animating_ = on;
        emit animatingChanged();
    }
    update();
}

void FrameRate::setTouching(bool down)
{
    if (down == touching_)
        return;
    touching_ = down;
    update();
}

void FrameRate::update()
{
    if (animating_ || touching_) {
        slowTimer.stop();
        if (!fast_)
            setFast(true);
    } else if (fast_) {
        slowTimer.start();
    }
}

// Installed on the app: sees every event, so only the type is checked. A touch reaches several receivers (window,
// items); the state only changes on the first. Mouse: the laptop (Qt Quick's own touch-to-mouse events are skipped).
bool FrameRate::eventFilter(QObject *, QEvent *e)
{
    switch (e->type()) {
    case QEvent::TouchBegin:
        setTouching(true);
        break;
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
        setTouching(false);
        break;
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
        if (static_cast<QMouseEvent *>(e)->source() == Qt::MouseEventNotSynthesized)
            setTouching(e->type() == QEvent::MouseButtonPress);
        break;
    default:
        break;
    }
    return false;
}

void FrameRate::setFast(bool fast)
{
    fast_ = fast;
    fprintf(stderr, "%s frame rate: %s\n", qPrintable(stamp()), fast ? "50 fps" : "vendor rate");
    // both need XDG_RUNTIME_DIR=/tmp for the compositor socket; nachmi.cmd starts us with it.
    // Fast: our name goes on the vendor script's list of who wants which rate (it looks for "aap-hd", its own Android
    // Auto: 50 fps), then the rate is set directly, at once. Without the name the script's next run put 25 fps back
    // while we stayed fast: at the end of every boot (default-cgroup.sh, 46 s after power-on or later) Android Auto
    // lost one frame in six until it was hidden and shown again (car 2026-11-20..23, test/framerate-check.sh).
    // Slow: the script takes the name off and works the rate out. "nachmi end" (run.sh, nachmi.cmd) clears it too.
    run(fast ? "echo nachmi-aap-hd >>/run/framerate-reduction.txt; /usr/bin/xs-output-control -o 0 -i 1"
             : "/usr/bin/ovip-sys-framerate-reduction.sh nachmi-aap-hd end 2>/dev/null");
    if (fast)
        keepFast.start();
    else
        keepFast.stop();
}

void FrameRate::run(const char *command)
{
#ifndef NACHMI_NO_IVI
    if (shell.state() == QProcess::Running) {
        shell.write(QByteArray(command) + '\n');
        return;
    }
    QProcess::startDetached("/bin/sh", QStringList() << "-c" << command);  // the shell is gone: fork as before
#else
    Q_UNUSED(command);
#endif
}
