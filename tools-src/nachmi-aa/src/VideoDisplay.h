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
#pragma once
#include <f1x/openauto/autoapp/Projection/IVideoOutput.hpp>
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

    // capture: also gets every call (the H.264 file for tests), may be null; touch: gets the touches, from our thread
    VideoDisplay(Pointer capture, TouchSink touch);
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

    Pointer capture_;
    TouchSink touch_;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::vector<uint8_t>> queue_;
    bool stopping_ = false;
};
