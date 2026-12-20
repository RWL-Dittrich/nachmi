#include "ProjectionScreen.h"
#include "../common/Log.h"
#include "../shell/IviShell.h"
#include <string.h>

const char ProjectionScreen::kAaSurface[] = "LMM_PLAT_ID_ANDROIDAUTO";
const char ProjectionScreen::kCpSurface[] = "CARPLAY_MAIN_ZONE";
const char ProjectionScreen::kOwnAaSurface[] = "NACHMI_AA";

ProjectionScreen::ProjectionScreen(IviShell &shell) : shell(shell)
{
    // The daemons create their surface when the video starts, maybe after we placed it: place it again then.
    connect(&shell, &IviShell::surfaceRegistered, [this](const QString &name) {
        if (shownSurface_ && name == shownSurface_)
            place(shownSurface_, true);
        else if (waiting_ && name == waiting_)
            this->shell.place(waiting_, 0, 0, 0, 0, 0, false);  // not over the camera
    });
}

void ProjectionScreen::startSources()
{
    started = true;
    for (ProjectionSource *s : sources) {
        s->start();
        s->setWidth(width());
    }
}

void ProjectionScreen::setSize(const QString &s)
{
    if (s == size_ || (s != "left" && s != "both" && s != "full"))
        return;
    size_ = s;
    logLine("projection", QString("size %1 (%2x720)").arg(s).arg(width()));
    if (started)
        for (ProjectionSource *src : sources)
            src->setWidth(width());
    if (shownSurface_)
        place(shownSurface_, true);
    emit sizeChanged();
    emit changed();
}

bool ProjectionScreen::vendorAa() const
{
    return shownSurface_ && strcmp(shownSurface_, kAaSurface) == 0;
}

void ProjectionScreen::setCarOn(bool on)
{
    for (ProjectionSource *s : sources)
        s->setCarOn(on);
}

void ProjectionScreen::show()
{
    for (ProjectionSource *s : sources)
        if (s->connected()) {
            s->show();
            return;
        }
}

void ProjectionScreen::hide()
{
    for (ProjectionSource *s : sources)
        s->hide();
}

// Android Auto (VendorAndroidAuto::activate): a stream with a height margin, scaled to 1632x918 and moved up by the
// scaled top margin (99), so the picture fills the 1632x720 right of the column and the empty margins lie off the
// screen: a 1280x564 picture scaled by 1.275.
// nachmi-aa: its surface is exactly the area of the chosen size (the phone draws 1080p with margins), 1:1.
// CarPlay: unscaled, centred in the area: the whole area once VendorCarPlay set that size, else the vendor's size,
// assumed 1280x720 (black bands of 176 px). On the laptop QML shows a placeholder in that area.
// shortcut: the vendor's CarPlay size was never seen; 1280x720 is assumed (VendorCarPlay logs the real one).
// shortcut: z 100 assumes a higher z-order is drawn on top; check on the car
// z 5 (behind): under our window (z 10, ReverseCamera.cpp), over the camera's (1).
void ProjectionScreen::place(const char *surface, bool shown)
{
    if (shown && camera_) {  // every source shows through here
        if (waiting_ != surface)
            logLine("projection", "not shown over the reverse camera: waits for it to end");
        waiting_ = surface;
        // Its video may run already (CarPlay's is approved whatever our window does): kept invisible, also a
        // surface that was never placed and still has the compositor's own placement.
        shell.place(surface, 0, 0, 0, 0, 0, false);
        return;
    }
    if (!shown && waiting_ && strcmp(waiting_, surface) == 0)
        waiting_ = 0;
    shownSurface_ = shown ? surface : 0;
    const int z = behind_ ? 5 : 100;
    if (strcmp(surface, kAaSurface) == 0)
        shell.place(surface, kColumnWidth, -99, 1632, 918, z, shown);
    else if (strcmp(surface, kOwnAaSurface) == 0)
        shell.place(surface, areaX(), 0, areaWidth(), 720, z, shown);
    else
        shell.place(surface, areaX() + (areaWidth() - cpWidth) / 2, 0, cpWidth, 720, z, shown);
    emit changed();
}

void ProjectionScreen::setCameraShown(bool on)
{
    camera_ = on;
    if (!on && waiting_) {
        const char *surface = waiting_;
        waiting_ = 0;
        logLine("projection", "shown after the reverse camera");
        place(surface, true);
    }
}

void ProjectionScreen::setBehind(bool on)
{
    if (on == behind_)
        return;
    behind_ = on;
    if (shownSurface_)
        place(shownSurface_, true);
}

void ProjectionScreen::setAndroidAuto(const QString &state)
{
    androidAuto_ = state;
    emit changed();
}

void ProjectionScreen::setCarPlay(bool connected)
{
    carPlay_ = connected;
    emit changed();
}

void ProjectionScreen::setNowPlaying(const NowPlaying &n)
{
    if (n == np)
        return;
    if (n.title != np.title || n.artist != np.artist)
        logLine("projection", n.title.isEmpty() ? QString("now playing: nothing")
                                                : QString("now playing: %1 - %2").arg(n.artist).arg(n.title));
    np = n;
    emit nowPlayingChanged();
}
