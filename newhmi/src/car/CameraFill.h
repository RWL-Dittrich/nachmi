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
// shortcut: on the GUI thread; a turn resamples the memory (smooth), so long turns blur it a little.
#pragma once
#include <QtGui/qimage.h>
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

signals:
    void viewChanged();
    void activeChanged();

private slots:
    void tick();

private:
    void place();
    bool grab();

    int view_ = 0;
    QTimer timer;
    QRect hatch, band;      // on the screen
    QImage memory, back;    // hatch + band rows at half size, ARGB32, alpha 0 = never seen; back: the next one
    QImage live;            // the band as read this time
    QVector<uchar> grey, greyPrev;
    double carryX = 0, carryY = 0, moved = 0;
    int ticks = 0, msTotal = 0, skipped = 0, turned = 0;
};

int cameraFillSelfTest();
