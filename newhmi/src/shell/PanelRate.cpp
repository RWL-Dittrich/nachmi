#include "PanelRate.h"
#include "../common/Log.h"
#include "../settings/SystemStore.h"
#include <QtCore/qfile.h>
#include <cmath>
#include <cstdio>
#include <fcntl.h>
#include <sys/syscall.h>  // syscall(SYS_ioctl): the cross headers map ioctl to __ioctl_time64 (not in glibc 2.18)
#include <unistd.h>

// struct fb_var_screeninfo (linux/fb.h; the unit's sysroot has no kernel headers): 40 x u32, a fixed kernel ABI
namespace {
struct FbVar {
    uint32_t xres, yres, xres_virtual, yres_virtual, xoffset, yoffset, bits_per_pixel, grayscale;
    uint32_t bitfields[12];  // red, green, blue, transp: offset, length, msb_right each
    uint32_t nonstd, activate, height, width, accel_flags;
    uint32_t pixclock, left_margin, right_margin, upper_margin, lower_margin, hsync_len, vsync_len;
    uint32_t sync, vmode, rotate, colorspace, reserved[4];
};
static_assert(sizeof(FbVar) == 160, "fb_var_screeninfo is 160 bytes");
const unsigned long kGet = 0x4600, kPut = 0x4601;  // FBIOGET_VSCREENINFO, FBIOPUT_VSCREENINFO
const uint32_t kActivateForce = 128;               // FB_ACTIVATE_NOW (0) | FB_ACTIVATE_FORCE
const char kFb[] = "/dev/fb0";

long fbIoctl(int fd, unsigned long request, FbVar *v) { return syscall(SYS_ioctl, fd, request, v); }
uint32_t htotal(const FbVar &v) { return v.xres + v.left_margin + v.right_margin + v.hsync_len; }
uint32_t vtotal(const FbVar &v) { return v.yres + v.upper_margin + v.lower_margin + v.vsync_len; }
double rate(const FbVar &v) { return v.pixclock ? 1e12 / (double(v.pixclock) * htotal(v) * vtotal(v)) : 0; }
}

const char *const PanelRate::kSaved = "/tmp/nachmi-panel-pixclock";  // tmpfs: gone with the unit's restart
static const char kOriginal[] = "/tmp/nachmi-panel-original";  // the vendor's clock, from before our first change

static void panelLog(const QString &s) { logLine("panel", s); }

PanelRate::PanelRate(SystemStore &s) : store(s)
{
    timer.setInterval(1000);
    connect(&timer, &QTimer::timeout, this, &PanelRate::tick);
    QFile saved(kSaved);
    if (saved.open(QIODevice::ReadOnly)) {  // a test that never ended (we crashed or were stopped in it)
        const uint32_t ps = saved.readAll().trimmed().toUInt();
        saved.close();
        panelLog(QString("a test was left unfinished: pixel clock back to %1 ps").arg(ps));
        if (ps)
            setPixclock(ps);
        QFile::remove(kSaved);
    }
    // the vendor's clock: as we found it, unless an earlier run of ours since the unit started had changed it
    QFile saved0(kOriginal);
    if (saved0.open(QIODevice::ReadOnly)) {
        original = saved0.readAll().trimmed().toUInt();
    } else {
        FbVar v{};
        const int fd = open(kFb, O_RDONLY);
        if (fd >= 0 && fbIoctl(fd, kGet, &v) == 0 && v.pixclock) {
            original = v.pixclock;
            if (saved0.open(QIODevice::WriteOnly)) {
                saved0.write(QByteArray::number(original));
                saved0.close();
            }
        }
        if (fd >= 0)
            close(fd);
    }
    read();
    if (store.value("panel60", false).toBool() && hz_ > 0 && hz_ < 55) {
        panelLog("60 Hz on (Developer settings)");
        set60();
    }
}

PanelRate::~PanelRate()
{
    if (testing()) {
        revert();
    } else if (hz_ > 55 && original) {  // the vendor's clock for whoever comes next (the setting stays on)
        panelLog("we end: the vendor's clock back");
        setPixclock(original);
    }
}

uint32_t PanelRate::pixclockFor(uint32_t h, uint32_t v, double hz)
{
    return uint32_t(std::lround(1e12 / (double(h) * v * hz)));
}

void PanelRate::read()
{
    FbVar v{};
    const int fd = open(kFb, O_RDONLY);
    hz_ = fd >= 0 && fbIoctl(fd, kGet, &v) == 0 ? rate(v) : 0;
    if (fd >= 0)
        close(fd);
}

bool PanelRate::setPixclock(uint32_t ps)
{
    const int fd = open(kFb, O_RDWR);
    FbVar v{};
    if (fd < 0 || fbIoctl(fd, kGet, &v) != 0) {
        message_ = QString("No %1: not on the car").arg(kFb);
        if (fd >= 0)
            close(fd);
        return false;
    }
    v.pixclock = ps;
    v.activate = kActivateForce;
    const bool ok = fbIoctl(fd, kPut, &v) == 0;
    FbVar now{};
    fbIoctl(fd, kGet, &now);
    close(fd);
    hz_ = rate(now);
    panelLog(QString("pixel clock %1 ps asked: %2, now %3 ps = %4 Hz").arg(ps).arg(ok ? "set" : "refused")
            .arg(now.pixclock).arg(hz_, 0, 'f', 2));
    if (!ok)
        message_ = "The driver refused the 60 Hz clock";
    return ok;
}

bool PanelRate::set60()
{
    FbVar v{};
    const int fd = open(kFb, O_RDONLY);
    const bool got = fd >= 0 && fbIoctl(fd, kGet, &v) == 0;
    if (fd >= 0)
        close(fd);
    if (!got) {
        message_ = QString("No %1: not on the car").arg(kFb);
        return false;
    }
    panelLog(QString("to 60 Hz: %1x%2, totals %3x%4, %5 Hz now").arg(v.xres).arg(v.yres).arg(htotal(v)).arg(vtotal(v))
            .arg(rate(v), 0, 'f', 2));
    return setPixclock(pixclockFor(htotal(v), vtotal(v), 60));
}

void PanelRate::test60()
{
    if (testing())
        return;
    if (!original) {
        message_ = QString("No %1: not on the car").arg(kFb);
        emit changed();
        return;
    }
    QFile saved(kSaved);  // put back by our next start if we end in the test
    if (saved.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        saved.write(QByteArray::number(original));
        saved.close();
    }
    message_.clear();
    if (!set60()) {
        QFile::remove(kSaved);
        emit changed();
        return;
    }
    countdown_ = 10;
    timer.start();
    emit changed();
}

void PanelRate::tick()
{
    if (--countdown_ > 0) {
        emit changed();
        return;
    }
    panelLog("60 Hz test: not confirmed within 10 s");
    revert();
}

void PanelRate::keep()
{
    if (!testing())
        return;
    timer.stop();
    countdown_ = 0;
    QFile::remove(kSaved);
    store.setValue("panel60", true);
    panelLog(QString("60 Hz kept: %1 Hz, and at each start (Developer settings)").arg(hz_, 0, 'f', 2));
    emit changed();
}

void PanelRate::revert()
{
    timer.stop();
    countdown_ = 0;
    if (original)
        setPixclock(original);
    QFile::remove(kSaved);
    store.setValue("panel60", false);
    emit changed();
}

// The 60 Hz clock gives 60 Hz back and is faster than the 49.65 Hz one (the car: 1.439 Mpx a frame, ~86.4 MHz)
int PanelRate::selfTest()
{
    const uint32_t h = 2000, v = 720, ps60 = pixclockFor(h, v, 60);
    const double back = 1e12 / (double(ps60) * h * v);
    const bool ok = std::fabs(back - 60) < 0.01 && pixclockFor(h, v, 49.65) > ps60;
    fprintf(stderr, "panel rate selftest: %s\n", ok ? "ok" : "FAILED");
    return ok ? 0 : 1;
}
