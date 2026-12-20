// Our own small settings that no car service keeps (summer time, units without a read id), as one JSON file next to
// the Sound tab's: $NACHMI_STATE's folder (default /var/lib/nachmi), system.json. Plain JSON, not QSettings (Qt 5.5's
// lock file aborts under a newer glibc, see SoundSettings).
// QML (`systemStore`): reset() removes our stored settings (system.json and the Sound tab's sound.json); the car's
// own settings stay.
#pragma once
#include <QtCore/qobject.h>
#include <QtCore/qvariant.h>

class SystemStore : public QObject {
    Q_OBJECT
public:
    SystemStore();
    QVariant value(const QString &key, const QVariant &fallback = QVariant()) const { return map.value(key, fallback); }
    void setValue(const QString &key, const QVariant &v);
    static QString dir();
    Q_INVOKABLE void reset();

signals:
    void wasReset();

private:
    QVariantMap map;
};
