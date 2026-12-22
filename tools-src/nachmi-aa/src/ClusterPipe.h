// The cluster's picture in a process of its own: `nachmi-aa cluster` (runCluster) decodes and draws it on the
// instrument cluster (VideoDisplay with the vendor window manager, notes/cluster-display.md), and ClusterPipe, the
// cluster channel's video output in the session, hands it the phone's H.264 through a pipe. So the vendor window
// manager library and a second EGL platform (fbdev beside our Wayland) never come into the main process, and a crash
// there leaves the phone's main picture and sound alone.
// The child starts with the cluster channel's video (init) and ends when the pipe closes (stop, or our end).
// Messages on the pipe: a type byte, then 4 bytes little-endian: 'F' + length + the frame's bytes, 'V' + the view
// (signal 774 as our HMI reads it: 0 none, 1 full map, 2 pop-up, 3 window; key "cluster-view <n>"), 'G' + 0: the main
// picture's decoder has its frame buffers, the cluster's may open (the VPU's contiguous memory holds both only so);
// 'P' + the picture (Cluster diagnostics in our HMI, key "cluster-picture <n>": 0 the phone's map, 1 a test pattern,
// 2 nothing).
#pragma once
#include "ClusterVideo.h"
#include <f1x/openauto/autoapp/Projection/IVideoOutput.hpp>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class ClusterPipe : public f1x::openauto::autoapp::projection::IVideoOutput {
public:
    explicit ClusterPipe(const ClusterLayout &layout) : layout_(layout) {}
    ~ClusterPipe() override;

    bool open() override { return true; }
    bool init() override;  // starts the child (once per session)
    void write(aasdk::messenger::Timestamp::ValueType timestamp, const aasdk::common::DataConstBuffer &buffer) override;
    void stop() override;  // closes the pipe: the child leaves the cluster and ends

    aap_protobuf::service::media::sink::message::VideoFrameRateType getVideoFPS() const override;
    aap_protobuf::service::media::sink::message::VideoCodecResolutionType getVideoResolution() const override;
    size_t getScreenDPI() const override { return size_t(layout_.density); }
    QRect getVideoMargins() const override { return QRect(0, 0, 0, layout_.heightMargin); }

    // The cluster's view, from our HMI; kept for the next child and sent to the running one
    static void setView(int view);
    // What the cluster shows (0 map, 1 test pattern, 2 nothing), from our HMI; kept for the next child, sent to the
    // running one. Every nachmi-aa start is 0.
    static void setPicture(int picture);
    // The main picture's decoder has (true) or gave back (false) its frame buffers
    static void mainReady(bool ready);

    // One message's bytes (pure; for the self-check)
    static std::vector<uint8_t> message(char type, const uint8_t *data, uint32_t size);
    static bool selfCheck();

private:
    bool startChild();  // false: already running, or it could not start
    void send(std::vector<uint8_t> message);
    void writer(int fd);

    ClusterLayout layout_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::vector<uint8_t>> queue_;
    bool stopping_ = false;
    std::thread thread_;
    int pid_ = -1;
};

// `nachmi-aa cluster`: reads the pipe on stdin until it closes. Exit code 0, or 1 when the cluster could not be had.
int runCluster();
