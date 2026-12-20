// The reverse camera's ground memory ("2D extrapolation"; notes/reverse-camera.md §6). parkaid's VisioPark top view
// leaves the area round the car hatched: it is meant to fill in from what the camera saw as the car moves, but parkaid
// gets no motion input in this firmware, so it never does. We do it: every 100 ms we read the live strip just below
// the hatch back from the screen (/dev/fb0; the picture is already a view from above), measure how far the ground
// moved since the last read (block matching on a 1/4-size grey copy), shift our memory by that and paste the strip.
// The item draws the memory over the hatch; what was never seen stays transparent, so parkaid's hatch shows there.
// QML: CameraFill { view: 0 (main) | 1 (side); active: camera.shown } positions itself (geometry below and
// ReverseCamera::placement()); reset() forgets the memory (view change).
// NACHMI_FB=<file>: read a raw 1920x720 BGRX file instead of /dev/fb0 (laptop). NACHMI_CAMERA_FILL=off: nothing.
// Turns: the left and right half of the strip are matched on their own; when they moved differently the memory is
// also rotated (estimateTurn; from the picture, so no steering angle or scale is needed).
// Sharpness (2026-12-20): full size, and the memory is a canvas plus a pose (canvas -> view): moves and turns only
// change the pose, each strip goes in once, the screen gets it once; the canvas shifts by whole pixels when needed.
// shortcut: on the GUI thread.
#pragma once
#include <QtGui/qimage.h>
#include <QtGui/qtransform.h>
#include <QtCore/qtimer.h>
#include <QtCore/qvector.h>
#include <QtQuick/qquickpainteditem.h>

class CameraFill : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(int view READ view WRITE setView NOTIFY viewChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(int edge READ edge NOTIFY viewChanged)  // y of the hatch's lower edge in the item (where the car's rear is)
public:
    CameraFill();
    ~CameraFill();
    int view() const { return view_; }
    void setView(int v);
    bool active() const { return timer.isActive(); }
    void setActive(bool on);
    int edge() const;
    Q_INVOKABLE void reset();
    void paint(QPainter *p) override;

    // (dx, dy) in grey pixels with cur(x, y) ~ prev(x + dx, y + dy): the ground moved by (-dx, -dy). Searches
    // |dx| < 3, |dy| < 10; dy to a fraction (parabola through the three best). (0, 0) unless it fits clearly better;
    // false (and 0, 0) when nothing fits or the best is at the edge of the search.
    static bool estimate(const QVector<uchar> &prev, const QVector<uchar> &cur, int w, int h, int &dx, double &dy);
    // The same per half, for a turn as well (radians; 0 when going straight or a half finds nothing).
    static bool estimateTurn(const QVector<uchar> &prev, const QVector<uchar> &cur, int w, int h, double &dx,
                             double &dy, double &turn);
    // One read: the pose follows the ground's move g (old view -> new view), the strip (at view row stripY) goes into
    // the canvas through the new pose (only its first `rows` rows; -1 all). True when the canvas had to shift.
    static bool advance(QImage &canvas, QTransform &pose, const QTransform &g, const QImage &strip, int stripY, int rows = -1);

signals:
    void viewChanged();
    void activeChanged();

private slots:
    void tick();

private:
    void place();
    bool grab();
    void grabRows(int n);

    int view_ = 0;
    QTimer timer;
    QRect hatch, band;      // on the screen
    QImage canvas;          // the ground seen so far, ARGB32, alpha 0 = never seen
    QTransform pose;        // canvas -> view (hatch-local) coordinates
    QImage live;            // the band as read this time (its first rows: grabRows)
    const uchar *frame = 0; // the screen buffer this read comes from
    QVector<uchar> grey, greyPrev;
    double moved = 0;
    int ticks = 0, msTotal = 0, skipped = 0, turned = 0, shifts = 0;
};

int cameraFillSelfTest();
