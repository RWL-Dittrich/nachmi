#include "Contacts.h"
#include "../common/DBus.h"
#include "../common/Log.h"
#include <QtCore/qdatetime.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qregexp.h>
#include <algorithm>
#include <QtCore/qstringlist.h>
#include <QtDBus/qdbusconnection.h>
#include <QtSql/qsqldatabase.h>
#include <QtSql/qsqlerror.h>
#include <QtSql/qsqlquery.h>

static const char kCb[] = "com.contiautomotive.conn.cb";  // service and interface
static const char kCbPath[] = "/com/contiautomotive/conn/cb/CbObject";
static const char kTs[] = "com.contiautomotive.TelephonyService";
static const char kTsPath[] = "/com/contiautomotive/TelephonyService/TSObject";

static void log(const QString &s) { logLine("contacts", s); }

// the last 7 digits, as the vendor's caller lookup compares them (libPhoneAL 0x37f0aff4); shorter numbers whole
static QString tail(const QString &number)
{
    QString d = number;
    d.remove(QRegExp("[^0-9]"));
    return d.length() > 6 ? d.right(7) : d;
}

QVariantList Contacts::numbers(const QString &packed, const QString &types)
{
    static const char *const kinds[] = { "phone", "home", "work", "mobile", "work mobile", "fax", "pager", "other" };
    const QStringList n = packed.split(' ', QString::SkipEmptyParts);
    QStringList t = types.split(' ', QString::SkipEmptyParts);
    if (!t.isEmpty())
        t.removeFirst();  // the count
    QVariantList out;
    for (int i = 0; i < n.size(); ++i) {
        const int k = i < t.size() ? t[i].toInt() : 0;
        out << QVariantMap{ { "kind", kinds[k >= 0 && k <= 7 ? k : 0] }, { "number", n[i] } };
    }
    return out;
}

Contacts::Contacts()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(kCb, kCbPath, kCb, "cbmStatusEvent", this, SLOT(onStatus(QDBusMessage)));
    bus.connect(kTs, kTsPath, QString(kTs) + ".PluginManager", "DeviceConnectionChanged", this, SLOT(onConnection(QDBusMessage)));
}

void Contacts::start()
{
    paths();
}

void Contacts::paths()
{
    // the files of the phone connected now (cb<MAC>.db); the paths change with the phone
    auto config = [this](const char *key, QString *out, bool last) {
        callAsync("contacts", kCb, kCbPath, kCb, "cbmGetConfigData", { QString(key) }, this, [this, out, last](const QDBusMessage &r) {
            if (r.type() == QDBusMessage::ReplyMessage && r.arguments().size() >= 2 && r.arguments().at(0).toUInt() == 0)
                *out = r.arguments().at(1).toString();
            if (last)
                read();
        });
    };
    config("m_dbContactBookPath", &bookPath, false);
    config("m_dbCallHistoryPath", &callsPath, false);
    config("m_dbInternalPath", &internalPath, true);
}

void Contacts::sync()
{
    syncing_ = true;
    emit changed();
    callAsync("contacts", kCb, kCbPath, kCb, "cbmSetStatus",
              { uint(0xffffffff), uint(2), uint(1), QString("PIM_PHONE_BOOK"), QVariant::fromValue(qlonglong(-1)) }, this);
}

void Contacts::onConnection(const QDBusMessage &m)
{
    // DeviceConnectionChanged(s phoneId, i state): 2 = connected
    if (m.arguments().size() >= 2 && m.arguments().at(1).toInt() == 2) {
        log("phone connected: sync");
        paths();
        sync();
    }
}

void Contacts::onStatus(const QDBusMessage &m)
{
    // cbmStatusEvent(u type, u status, s origin, u tid, x contactId): type 1 download (1 started, 2 finished, 4 failed,
    // 5 first step done, 7 photos done, 9 the phone's file opened), 3 availability (1 yes, 2 no)
    const QList<QVariant> a = m.arguments();
    if (a.size() < 5)
        return;
    const uint type = a[0].toUInt(), status = a[1].toUInt();
    const QString origin = a[2].toString();
    log(QString("event %1,%2 %3 %4").arg(type).arg(status).arg(origin).arg(a[4].toLongLong()));
    if (type == 1 && status == 9) {  // a phone's file opened: its paths
        paths();
    } else if (type == 1 && (status == 2 || status == 5 || status == 7)) {
        syncing_ = status == 5;  // contacts are in, photos still coming
        read();
    } else if (type == 1 && status == 1) {
        syncing_ = true;
        emit changed();
    } else if (type == 1 && status == 4) {
        syncing_ = false;
        emit changed();
    } else if (type == 3 && status == 1) {
        read();
    } else if (type == 3 && status == 2 && origin == "PIM_PHONE_BOOK") {  // the phone went away
        list_.clear();
        favs_.clear();
        recents_.clear();
        byTail.clear();
        count_ = -1;
        emit changed();
    }
}

// Opens one file read-only, runs `sql`, gives each row to `row`; the connection is closed again at once.
template <typename F>
static bool query(const QString &file, const QString &sql, F row)
{
    if (file.isEmpty() || !QFileInfo(file).exists())
        return false;
    bool ok = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", "contacts-read");
        db.setDatabaseName(file);
        db.setConnectOptions("QSQLITE_OPEN_READONLY");
        if (db.open()) {
            QSqlQuery q(db);
            ok = q.exec(sql);
            if (!ok)
                log(QString("%1: %2").arg(QFileInfo(file).fileName()).arg(q.lastError().text()));
            while (ok && q.next())
                row(q);
            db.close();
        } else {
            log(QString("%1: %2").arg(file).arg(db.lastError().text()));
        }
    }
    QSqlDatabase::removeDatabase("contacts-read");
    return ok;
}

static QString nameOf(const QSqlQuery &q, int formatted, int first, int family)
{
    const QString f = q.value(formatted).toString().trimmed();
    return !f.isEmpty() ? f : (q.value(first).toString() + " " + q.value(family).toString()).trimmed();
}

void Contacts::read()
{
    QVariantList people, favs, calls;
    QHash<QString, QString> names;
    const bool book = query(bookPath, "SELECT name_formattedname, name_firstname, name_familyname, phonenumber_number, "
                                      "phonenumber_type FROM name_table WHERE origin = 'PIM_PHONE_BOOK'",
                            [&](const QSqlQuery &q) {
        const QString name = nameOf(q, 0, 1, 2);
        const QVariantList n = numbers(q.value(3).toString(), q.value(4).toString());
        if (name.isEmpty() || n.isEmpty())
            return;
        people << QVariantMap{ { "name", name }, { "numbers", n } };
        for (const QVariant &v : n)
            names.insert(tail(v.toMap().value("number").toString()), name);
    });
    std::sort(people.begin(), people.end(), [](const QVariant &a, const QVariant &b) {
        return QString::localeAwareCompare(a.toMap().value("name").toString(), b.toMap().value("name").toString()) < 0;
    });
    query(internalPath, "SELECT name_formattedname, name_firstname, name_familyname, phonenumber_number, phonenumber_type "
                        "FROM name_table WHERE origin LIKE 'PIM_ORIGIN_FAVORITE%'", [&](const QSqlQuery &q) {
        const QVariantList n = numbers(q.value(3).toString(), q.value(4).toString());
        if (!n.isEmpty())
            favs << QVariantMap{ { "name", nameOf(q, 0, 1, 2) }, { "number", n.first().toMap().value("number") } };
    });
    query(callsPath, "SELECT origin, name_formattedname, name_firstname, name_familyname, phonenumber_number, contact_date "
                     "FROM name_table WHERE origin IN ('PIM_INCOMING_CALLS', 'PIM_OUTGOING_CALLS', 'PIM_MISSED_CALLS', "
                     "'PIM_MIXED_CALLS') ORDER BY contact_date DESC", [&](const QSqlQuery &q) {
        const QString origin = q.value(0).toString();
        const QString number = q.value(4).toString().split(' ', QString::SkipEmptyParts).value(0);
        QString name = nameOf(q, 1, 2, 3);
        if (name.isEmpty())
            name = names.value(tail(number));
        const QDateTime t = QDateTime::fromString(q.value(5).toString(), "yyyy-MM-dd HH:mm:ss");
        calls << QVariantMap{ { "name", name }, { "number", number },
                              { "kind", origin == "PIM_MISSED_CALLS" ? "missed" : origin == "PIM_INCOMING_CALLS" ? "incoming"
                                        : origin == "PIM_OUTGOING_CALLS" ? "outgoing" : "" },
                              { "time", t.isValid() ? double(t.toMSecsSinceEpoch()) : 0.0 } };
    });
    list_ = people;
    favs_ = favs;
    recents_ = calls;
    byTail = names;
    count_ = book ? people.size() : -1;
    log(QString("%1 contacts, %2 favourites, %3 calls").arg(people.size()).arg(favs.size()).arg(calls.size()));
    emit changed();
}

QString Contacts::nameFor(const QString &number) const
{
    return number.isEmpty() ? QString() : byTail.value(tail(number));
}

int Contacts::missed() const
{
    int n = 0;
    for (const QVariant &v : recents_) {
        const QVariantMap c = v.toMap();
        n += c.value("kind") == "missed" && c.value("time").toDouble() > seen;
    }
    return n;
}

void Contacts::seenRecents()
{
    seen = QDateTime::currentMSecsSinceEpoch();
    emit changed();
}
