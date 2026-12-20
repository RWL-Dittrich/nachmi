// The radio (FM, DAB, AM) through the car's radio core brsCore, which keeps running and keeps playing when our HMI
// stops the vendor radio app (notes/radio-stack.md). brsCore holds the tuner, the station lists and the presets;
// we only send its commands and show its messages (protocol: RadioProtocol). Audio: AudioRoute source 1.
// Station logos are the vendor's PNGs on the eMMC: /media/datastore/radio/stationLogos/<country>/<PI or SId, 4 hex>.png,
// the home country first, then its neighbours (neighbourhoodLogos/<country>/, symlinks) (notes/radio-recording-results.md
// §4). NACHMI_RADIO_LOGOS overrides the folder, NACHMI_RADIO_COUNTRY the home country (default NLD).
// QML (`radio`): available, band ("FM", "DAB", "AM"), name, ensemble, programme, text, frequency (kHz), signal (0-100,
// -1 unknown), logo, favourite, seeking, updating, updateCount, updateProgress (%), presets (8 slots: slot, uid, name,
// logo, empty, current), stations
// (current band: uid, name, sub, logo, favourite, current); setBand(b), seek(+1/-1), tune(uid), recall(slot),
// store(slot[, uid]), addFavourite([uid]), removeFavourite([uid]), stepPreset(+1/-1), updateList(), cancelUpdate().
#pragma once
#include "RadioProtocol.h"
#include <QtCore/qhash.h>
#include <QtCore/qmap.h>
#include <QtCore/qobject.h>
#include <QtCore/qtimer.h>
#include <QtCore/qvariant.h>

class RadioTuner : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(QString band READ band NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString ensemble READ ensemble NOTIFY changed)
    Q_PROPERTY(QString programme READ programme NOTIFY changed)
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(int frequency READ frequency NOTIFY changed)
    Q_PROPERTY(int signal READ signal NOTIFY changed)
    Q_PROPERTY(int updateProgress READ updateProgress NOTIFY changed)
    Q_PROPERTY(QString logo READ logo NOTIFY changed)
    Q_PROPERTY(bool favourite READ favourite NOTIFY changed)
    Q_PROPERTY(bool seeking READ seeking NOTIFY changed)
    Q_PROPERTY(bool updating READ updating NOTIFY changed)
    Q_PROPERTY(int updateCount READ updateCount NOTIFY changed)
    Q_PROPERTY(QVariantList presets READ presets NOTIFY listsChanged)
    Q_PROPERTY(QVariantList stations READ stations NOTIFY listsChanged)
public:
    static const int kSlots = 8;  // favourites on our screen (design MediaScreen: 4 x 2); brsCore keeps 24

    RadioTuner();
    bool available() const { return available_; }
    QString band() const;
    QString name() const { return current.name; }
    QString ensemble() const { return current.ensemble; }
    QString programme() const { return radio::ptyName(current.pty); }
    QString text() const { return text_; }
    int frequency() const { return current.isDab() ? 0 : int(current.freq); }
    int signal() const { return current.quality; }
    int updateProgress() const { return updateProgress_; }
    QString logo() const { return logoFor(current.id); }
    bool favourite() const;
    bool seeking() const { return seeking_; }
    bool updating() const { return updating_; }
    int updateCount() const { return updateCount_; }
    QVariantList presets() const;
    QVariantList stations() const;

    Q_INVOKABLE void start();  // after the startup screen (main.qml): listen and send the client init
    Q_INVOKABLE void setBand(const QString &band);
    Q_INVOKABLE void seek(int direction);
    Q_INVOKABLE void tune(int uid);
    Q_INVOKABLE void recall(int slot);
    Q_INVOKABLE void store(int slot, int uid = -1);  // uid -1: the playing station
    Q_INVOKABLE int addFavourite(int uid = -1);      // into the first free slot; returns it, -1 if none is free
    Q_INVOKABLE int removeFavourite(int uid = -1);   // the slot it was in, -1 if it was none
    Q_INVOKABLE void stepPreset(int direction);      // next / previous stored preset (steering-wheel seek, as the vendor)
    Q_INVOKABLE void updateList();
    Q_INVOKABLE void cancelUpdate();

signals:
    void changed();
    void listsChanged();

public slots:
    void onMessage(const QByteArray &frame);

private:
    void send(quint8 op, const QByteArray &payload = QByteArray());
    void loadLogos();
    QString logoFor(quint32 id) const;
    QVariantMap stationMap(const radio::Station &s) const;
    int listOf(int band) const;  // the brsCore list type for a station band
    bool isFavourite(const radio::Station &s) const;
    QString nameOf(int uid) const;
    quint32 stationIdOf(int uid) const;

    bool available_ = false;
    radio::Station current;
    QString text_;
    QHash<int, QList<radio::Station> > lists;  // list type -> stations
    QMap<int, radio::Station> presets_;        // slot -> station
    QHash<QString, QString> logos;             // upper-case hex PI/SId -> file
    bool seeking_ = false, updating_ = false;
    int updateCount_ = 0;
    int updateProgress_ = 0;
    int updateList_ = radio::kListDab;
    QTimer seekTimeout, updateQuiet, listQuery;
};
