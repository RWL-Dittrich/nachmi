#include "DirectTouch.h"
#include "../common/Log.h"
#include <QtGui/qevent.h>
#include <QtGui/qtouchdevice.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/syscall.h>
#include <unistd.h>

const char DirectTouch::kDevice[] = "/dev/input/handwriting0";
static const char kTouchName[] = "Continental Handwriting";  // EVIOCGNAME, which the plugin uses as device name

bool DirectTouch::wanted()
{
    if (qgetenv("NACHMI_TOUCH") == "wayland" || qEnvironmentVariableIsSet("NACHMI_HEADLESS"))
        return false;
    int fd = open(kDevice, O_RDONLY | O_NONBLOCK);
    if (fd < 0) {
        fprintf(stderr, "%s touch: cannot open %s, using the compositor's (late) touch\n", qPrintable(stamp()), kDevice);
        return false;
    }
    // same check as the plugin: it reads nothing from a device another process has grabbed
    // (syscall, not ioctl(): the cross headers map ioctl to __ioctl_time64, which the unit's glibc 2.18 lacks)
    bool free = syscall(SYS_ioctl, fd, EVIOCGRAB, 1) == 0;
    if (free)
        syscall(SYS_ioctl, fd, EVIOCGRAB, 0);
    close(fd);
    if (!free)
        fprintf(stderr, "%s touch: %s is grabbed, using the compositor's (late) touch\n", qPrintable(stamp()), kDevice);
    return free;
}

bool DirectTouch::loaded()
{
    static bool loaded = false;
    for (int i = 0; !loaded && i < QTouchDevice::devices().size(); ++i)
        loaded = QTouchDevice::devices().at(i)->name() == kTouchName;
    return loaded;
}

bool DropCompositorTouch::eventFilter(QObject *, QEvent *e)
{
    // Installed on the app, so this sees every event: decide by type first, no casts for the rest.
    switch (e->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TouchCancel: {
        QTouchEvent *t = static_cast<QTouchEvent *>(e);
        // right of our column the touches are the projection's (its own surface takes them)
        if (projectionAt(t->touchPoints().isEmpty() ? -1 : t->touchPoints().first().screenPos().x())) {
            e->accept();
            return true;
        }
        if (t->device()->name() == kTouchName) {
            if (!seenDirect)
                fprintf(stderr, "%s touch: first direct touch, dropping the compositor's from now on\n", qPrintable(stamp()));
            seenDirect = true;
            return false;
        }
        break;
    }
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseMove: {
        QMouseEvent *m = static_cast<QMouseEvent *>(e);
        if (projectionAt(m->screenPos().x())) {
            e->accept();
            return true;
        }
        // Qt Quick's own touch-to-mouse events (MouseArea) are marked synthesized; the compositor's are not
        if (m->source() != Qt::MouseEventNotSynthesized)
            return false;
        break;
    }
    default:
        return false;
    }
    if (!seenDirect)
        return false;
    e->accept();  // accepted, so Qt does not turn the dropped touch into mouse events either
    return true;
}
