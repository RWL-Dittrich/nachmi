#include "SystemStore.h"
#include "../common/Log.h"
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qjsondocument.h>

QString SystemStore::dir()
{
    return qEnvironmentVariableIsSet("NACHMI_STATE") ? QFileInfo(QString(qgetenv("NACHMI_STATE"))).absolutePath()
                                                     : QString("/var/lib/nachmi");
}

static QString file() { return SystemStore::dir() + "/system.json"; }

SystemStore::SystemStore()
{
    QFile f(file());
    if (f.open(QIODevice::ReadOnly))
        map = QJsonDocument::fromJson(f.readAll()).toVariant().toMap();
}

void SystemStore::setValue(const QString &key, const QVariant &v)
{
    map[key] = v;
    QDir().mkpath(dir());
    QFile f(file());
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(QJsonDocument::fromVariant(map).toJson());
    else
        logLine("settings", "cannot write " + file());
}

void SystemStore::reset()
{
    map.clear();
    QFile::remove(file());
    QFile::remove(dir() + "/sound.json");
    logLine("settings", "nachmi settings reset");
    emit wasReset();
}
