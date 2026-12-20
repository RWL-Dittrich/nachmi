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
// memory and live strip at full size (owner, 2026-12-20: the built-up ground was "very blurry"; at 1/2 size on
// 2026-11-01 a read took 104-118 ms, now 28-30 ms)
static const int kHalf = 1;
// free canvas round the view (hatch + band) in canvas pixels: room for the ground to move and turn before the canvas
// is shifted (by whole pixels: no resampling)
static const int kRoom = 256;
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
    // drawn through the pose by the GPU; the off-screen test platform has no GL for an FBO (it crashed there)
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
        ticks = msTotal = turned = shifts = 0;
        moved = 0;
        timer.start();
        log(QString("fill: view %1 on, hatch %2,%3 %4x%5, band %6 rows").arg(view_).arg(hatch.x()).arg(hatch.y())
            .arg(hatch.width()).arg(hatch.height()).arg(band.height()));
    } else if (!on) {
        timer.stop();
        if (ticks)
            log(QString("fill: view %1 off, %2 reads, %3 ms each, ground moved %4 px, %5 turning, %6 canvas shifts").arg(view_)
                .arg(ticks).arg(msTotal / ticks).arg(qRound(moved)).arg(turned).arg(shifts));
    }
    emit activeChanged();
}

void CameraFill::reset()
{
    canvas = QImage(hatch.width() / kHalf + 2 * kRoom, (hatch.height() + band.height()) / kHalf + 2 * kRoom,
                    QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    pose = QTransform::fromTranslate(-kRoom, -kRoom);
    live = QImage(band.width() / kHalf, band.height() / kHalf, QImage::Format_ARGB32_Premultiplied);
    greyPrev.clear();
    update();
}

// The view's coordinates (V): x across the hatch, y down from its top; the strip we read sits at y = stripY. `pose`
// maps canvas pixels to V. A move g (old V -> new V) only changes the pose, so what the canvas holds is never
// resampled again: each strip goes in once (through the inverse pose), the screen gets it once (paint, through the
// pose). When the view would leave the canvas, the canvas shifts by whole pixels (an exact copy). True if it shifted.
bool CameraFill::advance(QImage &canvas, QTransform &pose, const QTransform &g, const QImage &strip, int stripY, int rows)
{
    pose = pose * g;
    const QRectF view(0, 0, strip.width(), stripY + strip.height());
    const QRectF need = pose.inverted().mapRect(view);
    bool shifted = false;
    if (!QRectF(canvas.rect()).contains(need)) {  // re-centre the view's area, whole pixels
        const int sx = qRound(need.center().x() - canvas.width() / 2.0), sy = qRound(need.center().y() - canvas.height() / 2.0);
        QImage fresh(canvas.size(), canvas.format());
        fresh.fill(Qt::transparent);
        QPainter q(&fresh);
        q.setCompositionMode(QPainter::CompositionMode_Source);
        q.drawImage(-sx, -sy, canvas);
        q.end();
        canvas = fresh;
        pose = QTransform::fromTranslate(sx, sy) * pose;  // canvas point c' was c' + s before
        shifted = true;
    }
    // nearest pixel, no smoothing: a straight move is then a plain copy, a turn a cheap lookup (car 2026-12-20: the whole
    // strip smoothed took 110-122 ms a read on the main view); the screen pass (paint) smooths once
    QPainter q(&canvas);
    q.setCompositionMode(QPainter::CompositionMode_Source);
    q.setTransform(pose.inverted());
    q.drawImage(QPointF(0, stripY), strip, QRectF(0, 0, strip.width(), rows < 0 ? strip.height() : qMin(rows, strip.height())));
    return shifted;
}

// The grey copy of the band (kDown x kDown blocks: one screen row of each block, 4 pixels averaged). The screen is
// uncached memory and slow to read (car 2026-12-20: the whole main band at full size, 110-122 ms a read), so only
// every kDown-th row; the rows that go into the memory come after the estimate (grabRows).
bool CameraFill::grab()
{
    frame = screen.shown();
    if (band.right() >= screen.width || band.bottom() >= screen.height || band.left() < 0 || band.top() < 0)
        return false;
    const int gw = band.width() / kDown, gh = band.height() / kDown;
    grey.resize(gw * gh);
    QVector<uint> row(band.width());
    for (int gy = 0; gy < gh; ++gy) {
        memcpy(row.data(), frame + (size_t)(band.y() + gy * kDown) * screen.line + band.x() * 4, band.width() * 4);
        for (int gx = 0; gx < gw; ++gx) {
            int sum = 0;
            for (int i = 0; i < kDown; ++i) {
                uint c = row[gx * kDown + i];  // BGRX little-endian = 0xXXRRGGBB
                sum += ((c >> 16 & 0xff) + 2 * (c >> 8 & 0xff) + (c & 0xff)) >> 2;
            }
            grey[gy * gw + gx] = sum / kDown;
        }
    }
    return true;
}

// The first n rows of the band into `live` (every kHalf-th row and pixel), from the same frame as grab().
void CameraFill::grabRows(int n)
{
    QVector<uint> row(band.width());
    for (int y = 0; y < qMin(n, live.height()); ++y) {
        memcpy(row.data(), frame + (size_t)(band.y() + y * kHalf) * screen.line + band.x() * 4, band.width() * 4);
        uint *dst = (uint *)live.scanLine(y);
        for (int x = 0; x < live.width(); ++x)
            dst[x] = row[x * kHalf] | 0xff000000u;
    }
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
    const int d = kDown / kHalf, gw = band.width() / kDown, gh = band.height() / kDown;
    const int stripY = hatch.height() / kHalf;  // V rows above the strip: what we draw
    ++ticks;
    QTransform g;  // old V -> new V; none for the first read (the strip just goes in)
    int rows = -1;  // strip rows to put in: only those that reach the hatch before the next read
    if (greyPrev.size() == grey.size()) {
        double dx, dy, turn;
        if (!estimateTurn(greyPrev, grey, gw, gh, dx, dy, turn) && ++skipped < 3)
            return;  // try the next read against the same previous one
        dx *= d; dy *= d;  // in V pixels
        if (fabs(turn) < 0.003)
            turn = 0;
        else
            ++turned;
        // the old view at p is the ground now at c + R(turn)(p - c) + (dx, dy) ... seen from the new one: g = f^-1
        const double cx = live.width() / 2.0, cy = stripY + live.height() / 2.0;
        g = (QTransform::fromTranslate(-cx, -cy) * QTransform().rotateRadians(turn) * QTransform::fromTranslate(cx + dx, cy + dy)).inverted();
        moved += kHalf * sqrt(dx * dx + dy * dy);
        // rows further down go in again at the next read anyway; a turn lifts the strip's ends by turn * w / 2
        rows = int(ceil(3 * (fabs(dy) + fabs(turn) * live.width() / 2))) + 16;
    }
    skipped = 0;
    grabRows(rows < 0 ? live.height() : rows);
    if (advance(canvas, pose, g, live, stripY, rows))
        ++shifts;
    greyPrev = grey;
    update();
    msTotal += t.elapsed();
}

void CameraFill::paint(QPainter *p)
{
    // only the part of the canvas the item shows goes to the GPU
    const QRect need = pose.inverted().mapRect(QRectF(0, 0, width() / kHalf, height() / kHalf)).toAlignedRect().adjusted(-1, -1, 1, 1) & canvas.rect();
    if (need.isEmpty())
        return;
    p->setRenderHint(QPainter::SmoothPixmapTransform);
    p->setTransform(QTransform::fromTranslate(need.x(), need.y()) * pose * QTransform::fromScale(kHalf, kHalf), true);
    p->drawImage(0, 0, canvas.copy(need));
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
    // the ground built up over 40 reads while turning (0.01 rad and 3 rows a read, as a reverse round a corner)
    // stays sharp: every pixel was resampled at most twice. The old way (the memory rotated each read) blurred it.
    {
        const int w = 120, stripY = 80, sh = 24, tb = 600;
        QImage world(tb, tb, QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < tb; ++y)
            for (int x = 0; x < tb; ++x)  // sharp checks: the worst case for blur
                world.setPixel(x, y, ((x / 3 + y / 3) % 2) ? 0xffffffff : 0xff000000);
        // the strip a camera sees after n reads: the world under the view's strip rows, moved and turned n times
        QTransform toWorld = QTransform::fromTranslate(tb / 2.0 - w / 2.0, tb / 2.0 - stripY);  // V -> world, read 0
        auto look = [&](const QTransform &vw) {
            QImage s(w, sh, QImage::Format_ARGB32_Premultiplied);
            for (int y = 0; y < sh; ++y)
                for (int x = 0; x < w; ++x) {
                    QPointF q = vw.map(QPointF(x + 0.5, stripY + y + 0.5));
                    s.setPixel(x, y, world.pixel(qBound(0, int(q.x()), tb - 1), qBound(0, int(q.y()), tb - 1)));
                }
            return s;
        };
        QImage canvas(w + 2 * kRoom, stripY + sh + 2 * kRoom, QImage::Format_ARGB32_Premultiplied);
        canvas.fill(Qt::transparent);
        QTransform pose = QTransform::fromTranslate(-kRoom, -kRoom);
        CameraFill::advance(canvas, pose, QTransform(), look(toWorld), stripY);
        const double cx = w / 2.0, cy = stripY + sh / 2.0;
        for (int i = 0; i < 40; ++i) {
            QTransform f = QTransform::fromTranslate(-cx, -cy) * QTransform().rotateRadians(0.01) * QTransform::fromTranslate(cx, cy + 3);
            toWorld = f * toWorld;  // new V -> old V -> world
            CameraFill::advance(canvas, pose, f.inverted(), look(toWorld), stripY);
        }
        // the hatch rows now, from our memory, against the world: mean difference over the pixels we filled
        long diff = 0, n = 0;
        QImage shown(w, stripY, QImage::Format_ARGB32_Premultiplied);
        shown.fill(Qt::transparent);
        QPainter sp(&shown);
        sp.setRenderHint(QPainter::SmoothPixmapTransform);
        sp.setTransform(pose);
        sp.drawImage(0, 0, canvas);
        sp.end();
        for (int y = 0; y < stripY; ++y)
            for (int x = 0; x < w; ++x) {
                QRgb c = shown.pixel(x, y);
                if (qAlpha(c) < 255)
                    continue;
                QPointF q = toWorld.map(QPointF(x + 0.5, y + 0.5));
                diff += abs(qGray(c) - qGray(world.pixel(qBound(0, int(q.x()), tb - 1), qBound(0, int(q.y()), tb - 1))));
                ++n;
            }
        const double mean = n ? double(diff) / n : 255;
        // a 3 px checkerboard (127 = noise): this way 44 grey steps off, the old way (rotated each read) 112 (measured)
        if (n < w * stripY / 2 || mean > 70) {
            fprintf(stderr, "camera fill self-test: ground after 40 turning reads %.1f grey steps off (%ld px)\n", mean, n);
            ++fails;
        }
    }
    fprintf(stderr, "camera fill self-test: %s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
