// Touch (notes/touch-latency.md, ADR-0010): lvds_ts.ko gives the compositor's touch device (Local Gestures) every
// touch 9 touch frames late, to spot 3-finger gestures; Handwriting gets the same 5 slots at once. So we read
// Handwriting with Qt's evdev touch plugin and drop the compositor's touch and pointer events, or every tap
// would arrive twice. NACHMI_TOUCH=wayland (stick file nachmi/touch) keeps the compositor's touch.
#pragma once
#include <QtCore/qobject.h>
#include <functional>

class QEvent;

namespace DirectTouch {
extern const char kDevice[];

// Whether to read the panel directly: before QGuiApplication exists (main sets QT_QPA_GENERIC_PLUGINS).
bool wanted();

// True once the plugin has registered the Handwriting device (it opens it on its own thread, after start-up).
bool loaded();
}

// Drops the compositor's copy only after a direct touch has arrived: if Handwriting stayed silent on some car,
// the late touch still works (and the Restore button with it). The direct copy is 9 frames earlier, so even
// the first tap is not doubled. Touches where `projectionAt(x)` is true belong to the phone projection's own
// surface and are dropped as well.
class DropCompositorTouch : public QObject {
public:
    explicit DropCompositorTouch(std::function<bool(double)> projectionAt) : projectionAt(projectionAt) {}
    bool eventFilter(QObject *, QEvent *e) override;

private:
    std::function<bool(double)> projectionAt;
    bool seenDirect = false;
};
