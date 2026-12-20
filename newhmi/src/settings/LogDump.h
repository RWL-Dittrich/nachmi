// Drive logs in System settings (About, Drive logs; design: SettingsLogs): the drive logs the unit holds, and
// "Save to USB": runs savelogs.sh (bootstart/nachmi-logs.cmd, copied next to the HMI
// by build.sh) on the first FAT stick in /proc/mounts, without blinking the screen. It writes NACHMI-BOOT/ there: the
// state of the early start, this boot's HMI output and run log, the kept runs, the journal and dmesg. The stick script
// and this button save the same thing, and both then clear the kept runs from the unit; scripts/stick-collect.sh
// archives it.
// QML (`logDump`): busy, progress (0..1, from the script's "step n/7" lines); save(). The result comes as done(text)
// for a notification. drives: the newest 20 run folders with a "drive" file (bootstart/run.sh writes "<start> <length>"
// in it), newest first, each {run, start (ms since 1970), seconds, mb, now (still written)}; usedMb: every run
// folder together. sweep: that drive's folder also holds a sweep.log (it counts in the drive's mb).
// The signal sweep (owner, 2026-11-16; tools-src/sigsweep, shipped next to the HMI by build.sh): sweepOn / setSweepOn
// is the page's switch. On = this drive and the next ones are swept, kSweepDrives (5) in all, then it is off again;
// sweepLeft is how many drives are still to come (kept by main.cpp in SystemStore "sweepDrives"). A drive is a boot
// with the car on: the sweep starts at car on (setCarOn), once per boot, and writes sweep.log next to the HMI's
// outputs, where bootstart/run.sh saves it into the boot's run folder; it ends with the unit, after 3 h or 20 MB.
// refresh() reads them again (the page asks when shown and every 30 s). The folder: NACHMI_LOGS,
// else the eMMC's /mnt/mmc_ovip_rw/nachmi/logs, else /Data/mnt-wt/nachmi/logs.
#pragma once
#include <QtCore/qobject.h>
#include <QtCore/qvariant.h>

class QProcess;

class LogDump : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QVariantList drives READ drives NOTIFY drivesChanged)
    Q_PROPERTY(double usedMb READ usedMb NOTIFY drivesChanged)
    Q_PROPERTY(bool sweepOn READ sweepOn NOTIFY sweepChanged)
    Q_PROPERTY(bool sweeping READ sweeping NOTIFY sweepChanged)
    Q_PROPERTY(int sweepLeft READ sweepLeft NOTIFY sweepChanged)
public:
    bool busy() const { return proc != nullptr; }
    double progress() const { return progress_; }
    QVariantList drives() const { return drives_; }
    double usedMb() const { return usedMb_; }
    static const int kSweepDrives = 5;
    bool sweepOn() const { return left_ > 0 || sweep != nullptr; }
    bool sweeping() const { return sweep != nullptr; }
    int sweepLeft() const { return left_; }
    Q_INVOKABLE void setSweepOn(bool on);
    void setSweepLeft(int drives);  // at start, from the store
    void setCarOn(bool on);
    // a drive taken from the count when its sweep starts, once per boot; false: none left, no sweep
    static bool takeDrive(int &left, bool &counted);
    Q_INVOKABLE void save();
    Q_INVOKABLE void refresh();
    // the drives in a logs folder as `drives` gives them; *bytes: the size of every run folder in it together
    static QVariantList drivesIn(const QString &dir, qint64 *bytes);
    // the mount point of the first FAT (USB) stick in a /proc/mounts text, "" when there is none
    static QString stickIn(const QString &mounts);
    static int selfTest();  // NACHMI_SELFTEST: stickIn on the car's /proc/mounts lines, drivesIn on a made folder; 0 if ok

signals:
    void busyChanged();
    void progressChanged();
    void drivesChanged();
    void sweepChanged();
    void done(const QString &text);

private:
    QProcess *proc = nullptr;
    QProcess *sweep = nullptr;
    int left_ = 0;
    bool counted_ = false, carOn_ = false;
    void startSweep(bool asked);
    void endSweep();
    double progress_ = 0;
    QVariantList drives_;
    double usedMb_ = 0;
    void setProgress(double p);
};
