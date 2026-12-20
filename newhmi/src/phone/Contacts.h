// The phone's contacts, the car's favourites and the phone's call list (design: PhoneScreen, PhoneContacts;
// notes/bluetooth-calls.md "Contacts"). The vendor's cbManager (com.contiautomotive.conn.cb,
// /com/contiautomotive/conn/cb/CbObject, keeps running under our HMI) keeps them in SQLite files and has btsvc download
// them from the phone (PBAP) when a client asks: we ask as the stopped vendor address book did,
// cbmSetStatus(0xffffffff, 2, 1, "PIM_PHONE_BOOK", -1), when the phone connects and after each call, and re-read the
// files (read-only, opened per read: a sync replaces them) when its cbmStatusEvent says a download finished.
// Files (cbmGetConfigData): m_dbContactBookPath cb<MAC>.db (origin PIM_PHONE_BOOK), m_dbCallHistoryPath cb<MAC>_ch.db
// (PIM_INCOMING/OUTGOING/MISSED_CALLS), m_dbInternalPath cbInternal.db (favourites PIM_ORIGIN_FAVORITE_<user>). One
// table name_table; numbers packed as "n1 n2 " with types "count t1 t2 ".
// shortcut: the packing and the per-type call origins are read from the vendor's SQL text, not from a car file;
// PIM_MIXED_CALLS rows show without a kind. The missed count resets when Recents is opened, not kept across starts.
// QML (`contacts`): list ([{name, numbers: [{kind, number}]}], sorted), favourites ([{name, number}]), recents
// ([{name, number, kind "missed"|"incoming"|"outgoing"|"", time (ms)}], newest first), count (-1 = not read yet),
// syncing, missed; nameFor(number) ("" if unknown), seenRecents(), sync().
#pragma once
#include <QtCore/qobject.h>
#include <QtCore/qvariant.h>
#include <QtDBus/qdbusmessage.h>

class Contacts : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)
    Q_PROPERTY(QVariantList favourites READ favourites NOTIFY changed)
    Q_PROPERTY(QVariantList recents READ recents NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(bool syncing READ syncing NOTIFY changed)
    Q_PROPERTY(int missed READ missed NOTIFY changed)
public:
    Contacts();
    void start();
    QVariantList list() const { return list_; }
    QVariantList favourites() const { return favs_; }
    QVariantList recents() const { return recents_; }
    int count() const { return count_; }
    bool syncing() const { return syncing_; }
    int missed() const;

    Q_INVOKABLE QString nameFor(const QString &number) const;
    Q_INVOKABLE void seenRecents();
    Q_INVOKABLE void sync();  // ask cbManager to download the phone book and calls (also called after each call)
    // "n1 n2 " + "2 3 1 " -> [{kind, number}] (public for the self-check)
    static QVariantList numbers(const QString &packed, const QString &types);

signals:
    void changed();

private slots:
    void onStatus(const QDBusMessage &m);
    void onConnection(const QDBusMessage &m);

private:
    void paths();
    void read();
    QString bookPath, callsPath, internalPath;
    QVariantList list_, favs_, recents_;
    QHash<QString, QString> byTail;  // the last 7 digits of each number -> name (the vendor's caller lookup)
    int count_ = -1;
    bool syncing_ = false;
    qint64 seen = 0;  // missed calls after this time count
};
