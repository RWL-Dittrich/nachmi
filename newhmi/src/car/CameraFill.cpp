#include "CameraFill.h"
#include "ReverseCamera.h"
#include "../common/Log.h"
#include <QtCore/qelapsedtimer.h>
#include <QtCore/qfile.h>
#include <QtGui/qguiapplication.h>
#include <QtGui/qpainter.h>
#include <QtGui/qtransform.h>
#include <utility>
#include <fcntl.h>
#include <linux/fb.h>
#include <math.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>  // syscall(SYS_ioctl): the cross headers map ioctl to __ioctl_time64 (not in glibc 2.18)
#include <sys/mman.h>
#include <unistd.h>

// parkaid's views in its 1344x648 buffer (ReverseCamera::kBuffer; fb dump 14:36 and photo 13:08): left x, top y,
// width, hatched rows on
// top, live rows used below them (kept clear of our view choice at the bottom left; the first kMargin not read).
struct ViewGeometry { int x, y, w, hatch, band; };
// main hatch edge from the fb dump of 2026-11-01 16:00 (the blue brackets at screen y 403; 279 left stripes in the
// strip we read); side as before, it worked well (its stripes end at screen 482, our strip starts lower)
static const ViewGeometry kViews[] = { { 41, 0, 861, 314, 150 }, { 953, 0, 330, 405, 120 } };
static const int kDown = 4;  // grey copy at 1/4 size
static const int kHalf = 2;  // memory and live strip at 1/2 size (the GPU scales it up when drawing)
// screen rows between the hatch and the band we read: the hatch edge is only known to ±12 px, and hatch rows in the
// band would be carried into the memory as stripes; these rows fill from the band like the hatch (and we draw them)
static const int kMargin = 24;

static void log(const QString &s) { logLine("camera", s); }

// The screen, mapped once: /dev/fb0 (1920x1440, two buffers; yoffset is the one on the panel) or NACHMI_FB.
struct Screen {
    int fd = -1, line = 0, width = 0, height = 0;
    uchar *base = 0;
    size_t size = 0;
    bool open()
    {
        if (fd >= 0)
            return base;
        QByteArray path = qEnvironmentVariableIsSet("NACHMI_FB") ? qgetenv("NACHMI_FB") : QByteArray("/dev/fb0");
        fd = ::open(path.constData(), O_RDONLY);
        if (fd < 0) {
            log("fill: cannot open " + QString(path));
            return false;
        }
        fb_var_screeninfo v;
        fb_fix_screeninfo f;
        if (syscall(SYS_ioctl, fd, FBIOGET_VSCREENINFO, &v) == 0 && syscall(SYS_ioctl, fd, FBIOGET_FSCREENINFO, &f) == 0) {
            line = f.line_length; width = v.xres; height = v.yres; size = f.smem_len;
            log(QString("fill: %1 %2x%3 virtual %4 bpp %5 line %6").arg(QString(path)).arg(v.xres).arg(v.yres)
                .arg(v.yres_virtual).arg(v.bits_per_pixel).arg(f.line_length));
            if (v.bits_per_pixel != 32)
                return false;
        } else {  // a raw file
            line = 1920 * 4; width = 1920; height = 720; size = lseek(fd, 0, SEEK_END);
        }
        void *m = mmap(0, size, PROT_READ, MAP_SHARED, fd, 0);
        base = m == MAP_FAILED ? 0 : (uchar *)m;
        if (!base)
            log("fill: mmap failed");
        return base;
    }
    const uchar *shown()  // the buffer on the panel now
    {
        fb_var_screeninfo v;
        int y = syscall(SYS_ioctl, fd, FBIOGET_VSCREENINFO, &v) == 0 ? v.yoffset : 0;
        return (size_t)(y + height) * line <= size ? base + (size_t)y * line : base;
    }
} static screen;

CameraFill::CameraFill()
{
    // the half-size memory scaled up by the GPU; the off-screen test platform has no GL for an FBO (it crashed there)
    if (QGuiApplication::platformName() != "offscreen")
        setRenderTarget(QQuickPaintedItem::FramebufferObject);
    timer.setInterval(100);
    connect(&timer, &QTimer::timeout, this, &CameraFill::tick);
    place();
}

CameraFill::~CameraFill() {}

void CameraFill::setView(int v)
{
    if (v == view_ || v < 0 || v > 1)
        return;
    view_ = v;
    place();
    reset();
    emit viewChanged();
}

// Our item over the hatch, the band under it: parkaid's geometry through our placement of its surface.
void CameraFill::place()
{
    const ViewGeometry &g = kViews[view_];
    QRect p = ReverseCamera::placement();
    double s = p.width() / double(ReverseCamera::kBuffer.width());
    int x = p.x() + qRound(g.x * s), w = qRound(g.w * s), y = p.y() + qRound(g.y * s), h = qRound(g.hatch * s);
    hatch = QRect(x, y, w, h + kMargin);  // what we draw
    band = QRect(x, y + h + kMargin, w / kDown * kDown, (qRound(g.band * s) - kMargin) / kDown * kDown);
    setX(x); setY(y); setWidth(w); setHeight(hatch.height());
}

int CameraFill::edge() const { return hatch.height() - kMargin; }

void CameraFill::setActive(bool on)
{
    if (on == active())
        return;
    if (on && qgetenv("NACHMI_CAMERA_FILL") != "off" && screen.open()) {
        reset();
        ticks = msTotal = turned = 0;
        moved = 0;
        timer.start();
        log(QString("fill: view %1 on, hatch %2,%3 %4x%5, band %6 rows").arg(view_).arg(hatch.x()).arg(hatch.y())
            .arg(hatch.width()).arg(hatch.height()).arg(band.height()));
    } else if (!on) {
        timer.stop();
        if (ticks)
            log(QString("fill: view %1 off, %2 reads, %3 ms each, ground moved %4 px, %5 turning").arg(view_).arg(ticks)
                .arg(msTotal / ticks).arg(qRound(moved)).arg(turned));
    }
    emit activeChanged();
}

void CameraFill::reset()
{
    memory = QImage(hatch.width() / kHalf, (hatch.height() + band.height()) / kHalf, QImage::Format_ARGB32_Premultiplied);
    memory.fill(Qt::transparent);
    back = memory;
    back.detach();
    live = QImage(band.width() / kHalf, band.height() / kHalf, QImage::Format_ARGB32_Premultiplied);
    greyPrev.clear();
    carryX = carryY = 0;
    update();
}

// The band from the screen into `live` (every other row and pixel), and its grey copy (2x2 of those).
bool CameraFill::grab()
{
    const uchar *fb = screen.shown();
    if (band.right() >= screen.width || band.bottom() >= screen.height || band.left() < 0 || band.top() < 0)
        return false;
    const int d = kDown / kHalf, lw = live.width(), gw = lw / d, gh = live.height() / d;
    grey.fill(0, gw * gh);
    QVector<int> sum(gw);
    QVector<uint> row(band.width());
    for (int y = 0; y < live.height(); ++y) {
        memcpy(row.data(), fb + (size_t)(band.y() + y * kHalf) * screen.line + band.x() * 4, band.width() * 4);
        uint *dst = (uint *)live.scanLine(y);
        if (y % d == 0)
            sum.fill(0);
        for (int x = 0; x < lw; ++x) {
            uint c = row[x * kHalf] | 0xff000000u;  // BGRX little-endian = 0xXXRRGGBB
            dst[x] = c;
            sum[x / d] += ((c >> 16 & 0xff) + 2 * (c >> 8 & 0xff) + (c & 0xff)) >> 2;
        }
        if (y % d == d - 1)
            for (int x = 0; x < gw; ++x)
                grey[(y / d) * gw + x] = sum[x] / (d * d);
    }
    return true;
}

bool CameraFill::estimate(const QVector<uchar> &prev, const QVector<uchar> &cur, int w, int h, int &dx, double &dy)
{
    const int mx = 3, my = 10;
    double best = 1e9, zero = 0, at[2 * my + 1];
    int bx = 0, by = 0;
    for (int sy = -my; sy <= my; ++sy) {
        double rowBest = 1e9;
        for (int sx = -mx; sx <= mx; ++sx) {
            long d = 0, n = 0;
            for (int y = qMax(0, -sy); y < qMin(h, h - sy); ++y)
                for (int x = qMax(0, -sx); x < qMin(w, w - sx); ++x, ++n)
                    d += abs(cur[y * w + x] - prev[(y + sy) * w + x + sx]);
            double m = n ? double(d) / n : 1e9;
            if (sx == 0 && sy == 0)
                zero = m;
            if (m < best) { best = m; bx = sx; by = sy; }
            if (m < rowBest) rowBest = m;
        }
        at[sy + my] = rowBest;
    }
    dx = 0; dy = 0;
    if (best > 40 || abs(bx) == mx || abs(by) == my)  // no match (view change, glare, a torn read) or out of range
        return false;
    if (best > zero * 0.9)  // no clear move
        return true;
    dx = bx; dy = by;
    if (by > -my && by < my) {
        double a = at[by + my - 1], b = at[by + my], c = at[by + my + 1], q = a - 2 * b + c;
        if (q > 0)
            dy += 0.5 * (a - c) / q;
    }
    return true;
}

// Left and right half on their own: when the car turns, the ground moves more on one side. turn (radians, clockwise
// on the screen) = how much more the right half moved down than the left, over their distance. Falls back to the whole
// strip without a turn when a half finds nothing.
bool CameraFill::estimateTurn(const QVector<uchar> &prev, const QVector<uchar> &cur, int w, int h, double &dx,
                              double &dy, double &turn)
{
    int half = w / 2;
    auto part = [&](const QVector<uchar> &src, int from) {
        QVector<uchar> v(half * h);
        for (int y = 0; y < h; ++y)
            memcpy(v.data() + y * half, src.constData() + y * w + from, half);
        return v;
    };
    int lx, rx;
    double ly, ry;
    turn = 0;
    if (estimate(part(prev, 0), part(cur, 0), half, h, lx, ly) && estimate(part(prev, w - half), part(cur, w - half), half, h, rx, ry)
        && (lx || ly || rx || ry)) {
        dx = (lx + rx) / 2.0;
        dy = (ly + ry) / 2.0;
        turn = (ry - ly) / (w - half);
        return true;
    }
    int ix;
    bool ok = estimate(prev, cur, w, h, ix, dy);
    dx = ix;
    return ok;
}

void CameraFill::tick()
{
    QElapsedTimer t;
    t.start();
    if (!grab())
        return;
    const int d = kDown / kHalf, gw = live.width() / d, gh = live.height() / d;
    const int mh = hatch.height() / kHalf;  // memory rows we draw; the rows below hold the previous read
    ++ticks;
    if (greyPrev.size() == grey.size()) {
        double dx, dy, turn;
        if (!estimateTurn(greyPrev, grey, gw, gh, dx, dy, turn) && ++skipped < 3)
            return;  // try the next read against the same previous one
        carryX += dx * d; carryY += dy * d;  // in memory pixels
        QPainter p(&back);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(0, 0, back.width(), mh, Qt::transparent);
        p.setClipRect(0, 0, back.width(), mh);
        bool shifted = false;
        if (fabs(turn) < 0.003) {  // straight: memory(x, y) = memory(x + ix, y + iy), whole pixels, no blur
            int ix = qRound(carryX), iy = qRound(carryY);
            carryX -= ix; carryY -= iy;
            if (ix || iy) {
                p.drawImage(-ix, -iy, memory);
                moved += kHalf * sqrt(double(ix * ix + iy * iy));
                shifted = true;
            }
        } else {  // turning: memory(p) = memory(c + R(turn)(p - c) + t), c = the strip's centre
            double cx = memory.width() / 2.0, cy = mh + live.height() / 2.0;
            QTransform f = QTransform::fromTranslate(-cx, -cy) * QTransform().rotateRadians(turn)
                           * QTransform::fromTranslate(cx + carryX, cy + carryY);
            moved += kHalf * sqrt(carryX * carryX + carryY * carryY);
            carryX = carryY = 0;
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.setTransform(f.inverted());
            p.drawImage(0, 0, memory);
            ++turned;
            shifted = true;
        }
        p.end();
        if (shifted) {
            std::swap(memory, back);
            update();
        }
    }
    skipped = 0;
    for (int y = 0; y < live.height() && hatch.height() / kHalf + y < memory.height(); ++y)
        memcpy(memory.scanLine(hatch.height() / kHalf + y), live.constScanLine(y), live.bytesPerLine());
    greyPrev = grey;
    msTotal += t.elapsed();
}

void CameraFill::paint(QPainter *p)
{
    p->drawImage(QRectF(0, 0, width(), height()), memory, QRectF(0, 0, memory.width(), hatch.height() / kHalf));
}

// Moves a textured grey picture by known steps and checks that estimate finds them.
int cameraFillSelfTest()
{
    const int w = 64, h = 40, big = 96;
    QVector<uchar> world(big * big);
    for (int y = 0; y < big; ++y)
        for (int x = 0; x < big; ++x)
            world[y * big + x] = uchar(128 + 60 * sin(x * 0.37 + y * 0.11) + 50 * cos(y * 0.29 - x * 0.07 * (y % 5)));
    auto view = [&](int ox, int oy) {
        QVector<uchar> v(w * h);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                v[y * w + x] = world[(y + oy) * big + x + ox];
        return v;
    };
    int fails = 0;
    const int cases[][2] = { { 0, 0 }, { 0, 5 }, { 2, 7 }, { -1, -4 }, { 0, 9 } };
    for (const auto &c : cases) {
        int dx;
        double dy;
        bool found = CameraFill::estimate(view(20, 20), view(20 + c[0], 20 + c[1]), w, h, dx, dy);
        if (!found || dx != c[0] || fabs(dy - c[1]) > 0.5) {
            fprintf(stderr, "camera fill self-test: moved %d,%d, found %d,%.2f\n", c[0], c[1], dx, dy);
            ++fails;
        }
    }
    // a turn: the current strip is the previous one rotated by 0.03 rad about its centre and moved 4 rows
    {
        const int tw = 96, th = 40, tb = 200;
        QVector<uchar> w2(tb * tb);
        for (int y = 0; y < tb; ++y)
            for (int x = 0; x < tb; ++x)
                w2[y * tb + x] = uchar(128 + 60 * sin(x * 0.37 + y * 0.11) + 50 * cos(y * 0.29 - x * 0.07 * (y % 5)));
        auto sample = [&](double a, double ty) {
            QVector<uchar> v(tw * th);
            for (int y = 0; y < th; ++y)
                for (int x = 0; x < tw; ++x) {
                    double px = x - tw / 2.0, py = y - th / 2.0;
                    int sx = qRound(100 + cos(a) * px - sin(a) * py), sy = qRound(100 + sin(a) * px + cos(a) * py + ty);
                    v[y * tw + x] = w2[sy * tb + sx];
                }
            return v;
        };
        double dx, dy, turn;
        bool found = CameraFill::estimateTurn(sample(0, 0), sample(0.03, 4), tw, th, dx, dy, turn);
        if (!found || fabs(dy - 4) > 0.7 || fabs(turn - 0.03) > 0.012) {
            fprintf(stderr, "camera fill self-test: turned 0.03 moved 4, found dx %.2f dy %.2f turn %.3f\n", dx, dy, turn);
            ++fails;
        }
    }
    fprintf(stderr, "camera fill self-test: %s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
