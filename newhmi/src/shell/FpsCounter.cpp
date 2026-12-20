#include "FpsCounter.h"
#include "../settings/SystemStore.h"

FpsCounter::FpsCounter(SystemStore &s) : store(s)
{
    timer.setInterval(1000);
    connect(&timer, &QTimer::timeout, this, &FpsCounter::second);
    setEnabled(store.value("fpsCounter", false).toBool());
}

void FpsCounter::setEnabled(bool enable)
{
    if (enable == on)
        return;
    on = enable;
    store.setValue("fpsCounter", on);
    for (int i = 0; i < windows.size(); ++i) {
        if (on)
            connectWindow(i);
        else
            disconnect(windows[i].connection);
    }
    for (QAtomicInt &c : counts)
        c.store(0);
    for (int &r : rates)
        r = 0;
    on ? timer.start() : timer.stop();
    emit enabledChanged();
}

void FpsCounter::watch(QObject *window, const QString &kind)
{
    const int k = kind == "effect" ? 1 : kind == "ball" ? 2 : 0;
    windows << Watched{ window, k, QMetaObject::Connection() };
    if (on)
        connectWindow(windows.size() - 1);
}

// QQuickWindow's signal by name (no Qt Quick headers here); direct: counted in the render thread, nothing queued
void FpsCounter::connectWindow(int i)
{
    Watched &w = windows[i];
    if (!w.window)
        return;
    const char *slot = w.kind == 1 ? SLOT(onEffect()) : w.kind == 2 ? SLOT(onBall()) : SLOT(onUi());
    w.connection = connect(w.window.data(), SIGNAL(frameSwapped()), this, slot, Qt::DirectConnection);
}

void FpsCounter::second()
{
    int effectWindows = 0;
    for (const Watched &w : windows)
        effectWindows += w.window && w.kind == 1;
    rates[0] = counts[0].fetchAndStoreRelaxed(0);
    rates[1] = counts[1].fetchAndStoreRelaxed(0) / qMax(1, effectWindows);
    rates[2] = counts[2].fetchAndStoreRelaxed(0);
    emit tick();
}
