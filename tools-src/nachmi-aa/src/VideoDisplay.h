// Android Auto's picture on the car's screen (notes/openauto.md, stage 3). The phone draws 1920x1080 with margins
// so that its picture is exactly the area our HMI gives it, 1:1: width() x 720, 1632 right of our left column (the
// default), 1344 between both columns or 1920 full screen (design SettingsDisplay; our HMI's "size" key). The phone
// takes the size when a session starts; App changes it only between sessions. The H.264 is decoded by the i.MX6 VPU
// (libimxvpuapi) and the decoded frame is drawn in place as a texture (Vivante glTexDirectVIVMap, no copy) into
// our own Wayland surface "NACHMI_AA" (EGL/GLES2), which exists while a session runs; our HMI places it
// (ProjectionScreen). Decoding and drawing run on a thread of their own: write() only queues the encoded frames.
// When frames queue up (the screen is slower than the phone), all are decoded but only the newest is drawn.
// Touch: wl_touch on our surface from the compositor's Handwriting seat (WL_SEAT_FILTER=2, the undelayed device, as
// the vendor daemon; notes/touch-latency.md), handed on as Android pointer events (down / pointer down / moved /
// pointer up / up). The phone's touchscreen is the visible picture, width() x 720: surface coordinates go as they are
// (ownaa4: in 1920x1080 video coordinates shifted by the margins, taps landed up to ~110 px off).
//
// Environment: NACHMI_AA_DPI    the DPI the phone lays out for (default 240: the size of the 720p picture at DPI
//                                188 scaled to 1632 wide, which the owner approved)
//              NACHMI_AA_TOUCH  "video" = touchscreen 1920x1080, touches shifted by the margins (the old mapping)
//              NACHMI_AA_WIDTH  the picture's width at start (1632, 1344 or 1920; default 1632)
//              NACHMI_AA_PLACE  "1" = place the surface ourselves (beside the column, on top), for tests with an
//                               HMI that does not know NACHMI_AA yet
//
// The cluster's picture (ClusterVideo.h) is the same decoding, drawn on the instrument cluster instead: the vendor
// window manager's "NAV" client (libWindowManagerLib.so, as the vendor GenKit) gets an EGL surface on /dev/fb2 and
// says which of the cluster's views shows a map (notes/cluster-display.md). It runs in a process of its own
// (`nachmi-aa cluster`, ClusterPipe.h).
#pragma once
#include "ClusterVideo.h"
#include <f1x/openauto/autoapp/Projection/IVideoOutput.hpp>
#include <atomic>
#include <f1x/openauto/autoapp/Projection/InputEvent.hpp>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

class VideoDisplay : public f1x::openauto::autoapp::projection::IVideoOutput {
public:
    static const int kVideoWidth = 1920, kVideoHeight = 1080;
    static const int kHeight = 720;
    static int width();  // the picture's width: 1632 (beside our 288 px left column), 1344 or 1920; NACHMI_AA_WIDTH at start
    static bool setWidth(int w);  // only between sessions (App); false for any other width
    static const char kSurfaceName[];

    using TouchSink = std::function<void(const f1x::openauto::autoapp::projection::TouchEvent &)>;

    // What is shown: the surface (its name, size) and where in the decoded frame its top left lies (1:1)
    struct View {
        const char *surface = nullptr;
        int width = 0, height = 0, x = 0, y = 0;
    };

    // The main picture. capture: also gets every call (the H.264 file for tests), may be null; touch: gets the
    // touches, from our thread
    VideoDisplay(Pointer capture, TouchSink touch);
    // The cluster's picture: an 800x480 stream at fps (30 or 60), in the window manager's surface on /dev/fb2, laid
    // out by `layout`'s views; no touch
    VideoDisplay(const ClusterLayout &layout, int fps);
    // The cluster's view (signal 774: 0 none, 1 full map, 2 pop-up, 3 window); taken on the drawing thread
    void setClusterView(int view) { clusterView_ = view; }
    // What goes on the cluster (Cluster diagnostics in our HMI, ClusterPipe's 'P'): 0 the phone's map, 1 a test
    // pattern (grey, a grid) in its place, 2 nothing (the surface hidden as for view 0); taken on the drawing thread
    void setClusterPicture(int picture) { clusterPicture_ = picture; }
    // The cluster's decoder may open: the main picture has its frame buffers (ClusterPipe's 'G')
    void go()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            go_ = true;
        }
        wake_.notify_all();
    }
    ~VideoDisplay() override;

    bool open() override { return true; }
    bool init() override;  // the session's video starts: surface and decoder come up on our thread
    void write(aasdk::messenger::Timestamp::ValueType timestamp, const aasdk::common::DataConstBuffer &buffer) override;
    void stop() override;  // the session ends: surface and decoder go

    aap_protobuf::service::media::sink::message::VideoFrameRateType getVideoFPS() const override;
    aap_protobuf::service::media::sink::message::VideoCodecResolutionType getVideoResolution() const override;
    size_t getScreenDPI() const override;
    QRect getVideoMargins() const override { return QRect(0, 0, kVideoWidth - width(), kVideoHeight - kHeight); }
    // the touchscreen the phone is told about, and where a surface point lands on it
    static bool touchInVideo();
    static QRect touchscreen();

private:
    void run();
    View view() const;  // the fixed one, or the main picture's at its current width

    View fixed_;
    int fps_ = 60;
    bool cluster_ = false;
    ClusterLayout layout_;
    std::atomic<int> clusterView_{ 1 };  // full map until the cluster says otherwise
    std::atomic<int> clusterPicture_{ 0 };  // the phone's map until our HMI says otherwise
    Pointer capture_;
    TouchSink touch_;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::vector<uint8_t>> queue_;
    bool stopping_ = false;
    bool go_ = false;  // the cluster's: see go()
};
