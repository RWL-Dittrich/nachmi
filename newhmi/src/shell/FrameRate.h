// Frame rate (ADR-0002, notes/display-framerate.md): the vendor rate (25 fps) unless something animates or a finger
// is on the screen. QML sets frameRate.animating = true/false; touches are seen by this object's app-wide event
// filter (main.cpp), so a tap, a toggle and the start of a scroll already draw at 50 fps (half the 25 fps latency).
// 50 fps starts at once and ends 500 ms after the last animation or touch, so quick taps don't flip the rate back
// and forth. The end does not set 25 fps itself: the vendor script recomputes the rate from its own originators
// (reversing camera, Android Auto, speech), so theirs wins again. While fast we are one of its originators.
// The commands go to one shell started with us: no fork of this big process on the GUI thread at each switch, and
// begin/end run in the order they were asked for.
#pragma once
#include <QtCore/qobject.h>
#include <QtCore/qprocess.h>
#include <QtCore/qtimer.h>

class FrameRate : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool animating READ animating WRITE setAnimating NOTIFY animatingChanged)
public:
    FrameRate();
    ~FrameRate();  // back to the vendor rate if we quit while fast

    bool animating() const { return animating_; }
    void setAnimating(bool on);

signals:
    void animatingChanged();

protected:
    bool eventFilter(QObject *, QEvent *e) override;

private:
    void setTouching(bool down);
    void update();  // fast while animating or touched
    void setFast(bool fast);
    void run(const char *command);

    bool animating_ = false;
    bool touching_ = false;
    bool fast_ = false;
    QTimer slowTimer;
    QTimer keepFast;  // asks for 50 fps again while fast
    QProcess shell;
};
