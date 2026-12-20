// The frame-rate counter (Developer settings; owner, 2026-11-06): the frames each of our windows draws per second, on
// every screen. Off it costs nothing: no window is connected, no timer runs, and the readout (main.qml) is not created.
// On, every watched window's frameSwapped (render thread) adds to an atomic count, and once a second tick() hands the
// rates over. Kept in system.json ("fpsCounter").
// QML `frameCounter`: enabled; ui, effect (per effect window), ball; watch(window, "ui" | "effect" | "ball").
#pragma once
#include <QtCore/qatomic.h>
#include <QtCore/qlist.h>
#include <QtCore/qobject.h>
#include <QtCore/qpointer.h>
#include <QtCore/qtimer.h>

class SystemStore;
class QWindow;

class FpsCounter : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(int ui READ ui NOTIFY tick)
    Q_PROPERTY(int effect READ effect NOTIFY tick)
    Q_PROPERTY(int ball READ ball NOTIFY tick)
public:
    explicit FpsCounter(SystemStore &store);
    bool enabled() const { return on; }
    void setEnabled(bool enable);
    int ui() const { return rates[0]; }
    int effect() const { return rates[1]; }
    int ball() const { return rates[2]; }
    Q_INVOKABLE void watch(QObject *window, const QString &kind);

signals:
    void enabledChanged();
    void tick();

private slots:
    void onUi() { counts[0].ref(); }
    void onEffect() { counts[1].ref(); }
    void onBall() { counts[2].ref(); }

private:
    void connectWindow(int i);
    void second();
    struct Watched { QPointer<QObject> window; int kind; QMetaObject::Connection connection; };
    SystemStore &store;
    bool on = false;
    QList<Watched> windows;
    QAtomicInt counts[3];
    int rates[3] = { 0, 0, 0 };
    QTimer timer;
};
