#include "LogDump.h"
#include "../common/Log.h"
#include <QtCore/qdatetime.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qprocess.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qtemporarydir.h>
#include <algorithm>
#include <QtGui/qguiapplication.h>
#include <cstdio>

static void log(const QString &s) { logLine("logs", s); }

QString LogDump::stickIn(const QString &mounts)
{
    for (const QString &line : mounts.split('\n')) {
        const QStringList f = line.split(' ');
        if (f.size() > 2 && f[2] == "vfat")
            return QString(f[1]).replace("\\040", " ");  // /proc/mounts writes a space in a path as \040
    }
    return QString();
}

void LogDump::setProgress(double p)
{
    if (p != progress_) {
        progress_ = p;
        emit progressChanged();
    }
}

QVariantList LogDump::drivesIn(const QString &dir, qint64 *bytes)
{
    QVariantList out;
    qint64 all = 0;
    int shown = 0;
    QList<int> runs;
    for (const QString &name : QDir(dir).entryList(QStringList() << "run-*", QDir::Dirs))
        if (name.mid(4).toInt() > 0)
            runs << name.mid(4).toInt();
    std::sort(runs.begin(), runs.end(), [](int a, int b) { return a > b; });
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (int run : runs) {
        const QString d = QString("%1/run-%2").arg(dir).arg(run);
        qint64 size = 0;
        for (const QFileInfo &f : QDir(d).entryInfoList(QDir::Files))
            size += f.size();
        all += size;
        const QFileInfo mark(d + "/drive");
        if (!mark.exists() || shown++ >= 20)
            continue;

        QFile f(mark.filePath());
        const QStringList v = f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()).simplified().split(' ') : QStringList();
        qint64 start = v.size() == 2 ? v[0].toLongLong() * 1000 : 0;
        qint64 seconds = v.size() == 2 ? v[1].toLongLong() : 0;
        if (start <= 0) {  // a mark from before 2026-11-13 is empty: made when the car came on, run.log written to the end
            start = mark.lastModified().toMSecsSinceEpoch();
            seconds = qMax<qint64>(0, (QFileInfo(d + "/run.log").lastModified().toMSecsSinceEpoch() - start) / 1000);
        }
        QVariantMap m;
        m["run"] = run;
        m["start"] = double(start);
        m["seconds"] = double(seconds);
        m["mb"] = size / 1048576.0;
        // run.sh rewrites the newest boot's mark every 30 s while the car is on
        m["now"] = run == runs.first() && qAbs(now - mark.lastModified().toMSecsSinceEpoch()) < 90000;
        m["sweep"] = QFile::exists(d + "/sweep.log");
        out << m;
    }
    if (bytes)
        *bytes = all;
    return out;
}

void LogDump::refresh()
{
    QString dir = QString::fromLocal8Bit(qgetenv("NACHMI_LOGS"));
    if (dir.isEmpty())
        dir = QDir("/mnt/mmc_ovip_rw/nachmi/logs").exists() ? "/mnt/mmc_ovip_rw/nachmi/logs" : "/Data/mnt-wt/nachmi/logs";
    qint64 bytes = 0;
    drives_ = drivesIn(dir, &bytes);
    usedMb_ = bytes / 1048576.0;
    emit drivesChanged();
}

bool LogDump::takeDrive(int &left, bool &counted)
{
    if (counted)
        return true;
    if (left <= 0)
        return false;
    --left;
    counted = true;
    return true;
}

void LogDump::setSweepLeft(int drives)
{
    left_ = qBound(0, drives, int(kSweepDrives));
    emit sweepChanged();
    startSweep(false);
}

void LogDump::setCarOn(bool on)
{
    carOn_ = on;
    startSweep(false);
}

void LogDump::setSweepOn(bool on)
{
    if (on == sweepOn())
        return;
    if (on) {
        left_ = counted_ ? kSweepDrives - 1 : kSweepDrives;  // a boot that had its sweep already took its one
        log(QString("sweep: on for %1 drives").arg(left_));
        emit sweepChanged();
        startSweep(true);
        return;
    }
    log("sweep: switched off");
    left_ = 0;
    endSweep();
}

void LogDump::endSweep()
{
    if (sweep) {
        sweep->disconnect(this);
        sweep->kill();
        sweep->deleteLater();
        sweep = nullptr;
    }
    emit sweepChanged();
}

// asked: the switch was just put on, so a boot that had its sweep already (switched off, then on) gets one again
void LogDump::startSweep(bool asked)
{
    if (sweep || !carOn_ || (counted_ && !asked))
        return;
    const QString dir = QGuiApplication::applicationDirPath(), bin = dir + "/sigsweep";
    if (!QFile::exists(bin)) {
        if (left_ > 0) {
            left_ = 0;
            emit sweepChanged();
            emit done("Signal sweep is not in this build");
        }
        return;
    }
    if (!takeDrive(left_, counted_))
        return;
    QFile::setPermissions(bin, QFile::permissions(bin) | QFile::ExeOwner);  // current/ is copied without the x bit
    sweep = new QProcess(this);
    sweep->setStandardOutputFile(dir + "/sweep.log", QIODevice::Append);  // run.sh saves it with the HMI's outputs
    sweep->setStandardErrorFile(dir + "/sweep.log", QIODevice::Append);
    connect(sweep, static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished), this, [this](int code, QProcess::ExitStatus) {
        log(QString("sweep: ended by itself, exit %1").arg(code));  // 3 h, 20 MB, or no Sensor Framework
        endSweep();
    });
    connect(sweep, static_cast<void (QProcess::*)(QProcess::ProcessError)>(&QProcess::error), this,  // Qt 5.5: no errorOccurred
            [this](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart || !sweep)
            return;
        log("sweep: did not start");
        endSweep();
        emit done("Signal sweep did not start");
    });
    log(QString("sweep: started, to %1/sweep.log; %2 more drive(s) after this one").arg(dir).arg(left_));
    sweep->start(bin, QStringList() << "10800");
    emit sweepChanged();
}

void LogDump::save()
{
    if (proc)
        return;
    QFile f("/proc/mounts");
    const QString stick = f.open(QIODevice::ReadOnly) ? stickIn(QString::fromLocal8Bit(f.readAll())) : QString();
    if (stick.isEmpty()) {
        emit done("No USB stick found");
        return;
    }
    const QString script = QGuiApplication::applicationDirPath() + "/savelogs.sh";
    if (!QFile::exists(script)) {
        emit done("Saving logs failed: savelogs.sh is missing");
        return;
    }
    proc = new QProcess(this);
    setProgress(0);
    emit busyChanged();
    connect(proc, &QProcess::readyReadStandardOutput, this, [this]() {
        while (proc->canReadLine()) {
            const QStringList n = QString::fromLatin1(proc->readLine()).trimmed().section(' ', 1).split('/');  // "step 3/7"
            if (n.size() == 2 && n[1].toInt() > 0)
                setProgress(qBound(0.0, n[0].toDouble() / n[1].toInt(), 1.0));
        }
    });
    log(QString("saving to %1").arg(stick));
    connect(proc, static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished), this,
            [this, stick](int code, QProcess::ExitStatus how) {
        const bool ok = how == QProcess::NormalExit && code == 0;
        log(QString("saved to %1: %2").arg(stick).arg(ok ? "ok" : QString("failed, exit %1").arg(code)));
        proc->deleteLater();
        proc = nullptr;
        emit busyChanged();
        refresh();  // the script cleared what it saved
        emit done(ok ? "Logs saved to USB (NACHMI-BOOT)" : "Saving logs failed: not everything is on the stick");
    });
    proc->start("/bin/sh", QStringList() << script << stick << "quiet");
}

int LogDump::selfTest()
{
    const QString car = "ubi0_51 / ubifs ro,relatime 0 0\n"
                        "tmpfs /tmp tmpfs rw,relatime 0 0\n"
                        "/dev/sda1 /media/CC5D-BE82 vfat ro,relatime,fmask=0022 0 0\n";
    bool ok = stickIn(car) == "/media/CC5D-BE82" && stickIn("ubi0_51 / ubifs ro 0 0\n").isEmpty()
              && stickIn("/dev/sdb1 /media/MY\\040STICK vfat rw 0 0") == "/media/MY STICK";
    const char *why = ok ? "ok" : "stick mount not found";
    // 7 drives (run-2: an empty mark, as before 2026-11-13) and a boot without one, 1000 bytes each; a sweep in run-7
    QTemporaryDir tmp;
    auto put = [&](const QString &name, const QByteArray &text) {
        QFile f(tmp.path() + "/" + name);
        return f.open(QIODevice::WriteOnly) && f.write(text) == text.size();
    };
    for (int run = 1; run <= 8 && ok; ++run) {
        ok = QDir(tmp.path()).mkdir(QString("run-%1").arg(run)) && put(QString("run-%1/hmi-1.out").arg(run), QByteArray(1000, 'x'));
        if (run != 8)
            ok = ok && put(QString("run-%1/drive").arg(run), run == 2 ? QByteArray() : QByteArray::number(1700000000 + run) + " 600\n");
    }
    ok = ok && put("run-7/sweep.log", QByteArray(500, 's'));
    int left = kSweepDrives, swept = 0;
    for (int boot = 0; boot < 7; ++boot) {
        bool counted = false;
        swept += takeDrive(left, counted) && takeDrive(left, counted);  // twice: a boot counts once
    }
    if (ok && !(swept == 5 && left == 0)) {
        ok = false;
        why = "sweep drive count wrong";
    }
    qint64 bytes = 0;
    const QVariantList d = drivesIn(tmp.path(), &bytes);
    if (ok && !(d.size() == 7 && d[0].toMap()["run"].toInt() == 7 && d[4].toMap()["run"].toInt() == 3
                && d[0].toMap()["sweep"].toBool() && !d[1].toMap()["sweep"].toBool()
                && d[0].toMap()["mb"].toDouble() == (1000 + 15 + 500) / 1048576.0
                && d[0].toMap()["start"].toDouble() == 1700000007000.0 && d[0].toMap()["seconds"].toDouble() == 600
                && !d[0].toMap()["now"].toBool() && bytes == 8000 + 6 * 15 + 500)) {
        ok = false;
        why = "drives of a logs folder wrong";
    }
    fprintf(stderr, "log dump selftest: %s\n", why);
    return ok ? 0 : 1;
}
