// The phone's map for the instrument cluster: a second video channel the head unit offers as a cluster display
// (MediaSinkService display_type CLUSTER, display_id 1, 800x480 H.264). Google Maps then draws a map of its own for
// it, without its touch controls. The idea of offering the phone a cluster display on this unit, and the cluster
// facts (an 800x480 frame, the cluster's views): nac_unchained feature 06
// (github.com/Omelnyk55/nac_unchained, author Omelnyk55). This code is our own.
//
// The layout the phone is told (ClusterLayout, NACHMI_AA_CLUSTER_UI, words "name=number"):
//   height_margin  rows of the 480 the phone leaves empty, half above and half below its picture (default 0: the
//                  whole 800x480; the cluster's full view shows all of it, car 2026-12-20: with the upper 354 rows only
//                  a black bar showed under the map; the head unit's coding default for that view is 800x480 too)
//   inset_top, inset_bottom, inset_left, inset_right
//                  where the app keeps its cards and car marker out of, inside the picture (default 20, 40, 240,
//                  240, from car photos 2026-12-21: at 0, 0, 162, 162 the turn card's right end ran into the
//                  cluster's cruise control, the top vignette dimmed the card and the bottom one cut off the car; at
//                  bottom 100 the car and the "Google Maps" logo under it sat near the middle, with map to spare
//                  below; the same left and right keeps the car marker centred)
//   density        the size the app draws at (default 180; the apps lay out by width * 160 / density dp, so about
//                  710 dp across the 800; at 130, about 985 dp, the map's text was too small on the cluster, car
//                  2026-12-20; 200 a bit too big, car 2026-12-21)
//   theme          0 as the phone decides, 1 light, 2 dark (default 2)
//   full_width, full_height, popup_width, popup_height, window_width, window_height
//                  the part of the cluster's 800x480 frame (from the top left) each of the cluster's views shows: full
//                  map 800x480, pop-up 432x354, window in the right dial 366x260 (pop-up and window from
//                  nac_unchained's bases; the real ones are in the car's coding, not read yet). The picture is cut to the view's
//                  shape (the middle, all of its height) and scaled into it.
// A word we do not know or a number out of range: the whole line is refused (logged) and the defaults hold.
#pragma once
#include <aasdk/Channel/InputSource/InputSourceService.hpp>
#include <f1x/openauto/autoapp/Service/IService.hpp>
#include <f1x/openauto/autoapp/Service/MediaSink/VideoMediaSinkService.hpp>
#include <string>

struct ClusterLayout {
    int heightMargin = 0, insetTop = 20, insetBottom = 40, insetLeft = 240, insetRight = 240, density = 180, theme = 2;
    // by the cluster's view (signal 774: 1 full map, 2 pop-up, 3 window); [0] = no picture
    int areaWidth[4] = { 0, 800, 432, 366 }, areaHeight[4] = { 0, 480, 354, 260 };
    struct Rect {
        int x, y, w, h;
        bool operator==(const Rect &o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
    };
    // For a view 1..3: src = the part of the decoded 800x480 frame shown, dst = where on the cluster's frame (GL
    // coordinates: y from the bottom); false for any other view
    bool area(int view, Rect *src, Rect *dst) const;
    // the window manager's graphics mode for a view: 0 idle, 2 full screen, 4 pop-up, 3 window
    static int graphicsMode(int view) { return view == 1 ? 2 : view == 2 ? 4 : view == 3 ? 3 : 0; }
    static const int kWidth = 800, kHeight = 480;
    static const char kSurfaceName[];  // our surface with the cluster's picture: "NACHMI_AA_CLUSTER"
    int pictureHeight() const { return kHeight - heightMargin; }
    int pictureTop() const { return heightMargin / 2; }
    // false (and *error) when a word is unknown or a number out of range; *this is then unchanged
    bool parse(const std::string &line, std::string *error);
    std::string text() const;
    static ClusterLayout fromEnvironment();  // NACHMI_AA_CLUSTER_UI, logged
    static bool selfCheck();
};

class ClusterVideoService : public f1x::openauto::autoapp::service::mediasink::VideoMediaSinkService {
public:
    ClusterVideoService(boost::asio::io_service &io, aasdk::messenger::IMessenger::Pointer messenger,
                        f1x::openauto::autoapp::projection::IVideoOutput::Pointer output, const ClusterLayout &layout);
    void fillFeatures(aap_protobuf::service::control::message::ServiceDiscoveryResponse &response) override;

private:
    ClusterLayout layout_;
};

// The cluster display's own input source (display 1, one key: DPAD_CENTER), offered with its video: the phone drops
// a session whose cluster display has none (car 2026-12-20: USB gone 0.9 s after our service list, twice; nac_unchained
// offers its cluster display with such an input, by its log texts). Nothing is ever sent on it: the car's keys go to
// the main display.
class ClusterInputService : public aasdk::channel::inputsource::IInputSourceServiceEventHandler,
                            public f1x::openauto::autoapp::service::IService,
                            public std::enable_shared_from_this<ClusterInputService> {
public:
    ClusterInputService(boost::asio::io_service &io, aasdk::messenger::IMessenger::Pointer messenger);
    void start() override;
    void stop() override {}
    void pause() override {}
    void resume() override {}
    void fillFeatures(aap_protobuf::service::control::message::ServiceDiscoveryResponse &response) override;
    void onChannelOpenRequest(const aap_protobuf::service::control::message::ChannelOpenRequest &request) override;
    void onKeyBindingRequest(const aap_protobuf::service::media::sink::message::KeyBindingRequest &request) override;
    void onChannelError(const aasdk::error::Error &e) override;

private:
    boost::asio::io_service::strand strand_;
    std::shared_ptr<aasdk::channel::inputsource::InputSourceService> channel_;
};
