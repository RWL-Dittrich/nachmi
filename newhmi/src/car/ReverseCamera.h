// The reverse camera inside our HMI (notes/reverse-camera.md). The vendor's parkaid (ovip-parking-aid, keeps running)
// draws the camera picture into its own surface `v4lcapture`, below our window; the vendor HMI cut a transparent hole
// into its window and drew the overlays over it. We do the same: while the camera is on, main.qml hides everything
// of ours (the window is transparent, alpha buffer in main.cpp) and shows ReverseCamera.qml: top bar with close,
// park-sensor zones, the view choice on VisioPark cars.
// On: car signal 483 SIG_ID_ETAT_ACTIVATION_AVR != 0 or parkaid's renderingStateChanged(true); the car decides reverse,
// the delay and the speed limit. Park sensors: 375-377 rear left/middle/right, 378-380 front, raw -> level (0 nearest)
// as the vendor's COdsModel; 568 trailer (rear zones off). Close: parkaid setRenderingState(false); view:
// setRenderingView(1 auto, 2 standard, 3 zoom, 4 180°).
// shortcut: decoded from the vendor code, never seen on the car; zone levels and colours (PSA convention) are to be
// checked against a recording; no guide lines of ours (parkaid draws its own on the plain camera).
// QML (`camera`): shown, visioPark, view (as setRenderingView: 0 none, 1 auto, 2 standard rear, 3 zoom from above,
// 4 180°; car 2026-11-01: only 2 and 3 seen, auto mode switching between them), zones
// [rearLeft, rearMiddle, rearRight, frontLeft, frontMiddle, frontRight] (level 0 = nearest, -1 = nothing), levels
// [3, 4, 3, 3, 4, 3], trailer; close(), setView(1..4).
// Placement: the vendor shows parkaid's surface in a 1344x648 area at 288,72 (kBuffer: the units of the measured view
// positions; the buffer itself is 1280x720, car 2026-12-20, stretched into that area), views in its top 559 rows. While
// shown we place it at 0,10, 1680x810 (that area x1.25): views x 51-1591, y 10-709,
// left of our column (attach(); CameraFill uses the same placement). NACHMI_CAMERA_PLACE="x,y,w,h" overrides it.
#pragma once
#include <QtCore/qhash.h>
#include <QtCore/qobject.h>
#include <QtCore/qrect.h>
#include <QtCore/qvariant.h>

class IviShell;

class ReverseCamera : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool shown READ shown NOTIFY changed)
    Q_PROPERTY(bool visioPark READ visioPark NOTIFY changed)
    Q_PROPERTY(int view READ view NOTIFY changed)
    Q_PROPERTY(QVariantList zones READ zones NOTIFY changed)
    Q_PROPERTY(QVariantList levels READ levels CONSTANT)
    Q_PROPERTY(bool trailer READ trailer NOTIFY changed)
    Q_PROPERTY(bool parkDemand READ parkDemand NOTIFY changed)  // 381 DMDE_AFFICHAGE: the car asks for the park display
public:
    ReverseCamera();
    static QList<int> ids();
    // vendor COdsModel raw -> zone level (0 nearest), -1 = nothing; `sensor` 0..5 as `zones`
    static int level(int sensor, int raw);
    // where parkaid's surface goes on the screen while shown; its own size and place
    static QRect placement();
    static const QRect kBuffer;
    // shows parkaid's surface while the camera is on (parkaid cannot without the vendor SurfaceManager), hides it after
    void attach(IviShell &shell, const QByteArray &ourWindow);

    bool shown() const { return (signalOn || renderingOn) && !closed; }
    bool visioPark() const { return autoView; }  // parkaid reported auto view switching at least once
    int view() const { return view_; }
    QVariantList zones() const { return zones_; }
    QVariantList levels() const { return QVariantList() << 3 << 4 << 3 << 3 << 4 << 3; }
    bool trailer() const { return trailer_; }
    bool parkDemand() const { return demand_; }

    Q_INVOKABLE void close();
    Q_INVOKABLE void setView(int v);

public slots:
    void onValues(const QHash<int, int> &v);
    void onRendering(bool on);
    void onView(uchar v);
    void onAutoView(bool on);

signals:
    void changed();

private:
    void update(bool wasShown);

    bool signalOn = false, renderingOn = false, closed = false, autoView = false, trailer_ = false, placedShown = false;
    bool demand_ = false;
    int view_ = 0, placedView = 0;
    QVariantList zones_ = QVariantList() << -1 << -1 << -1 << -1 << -1 << -1;
};
