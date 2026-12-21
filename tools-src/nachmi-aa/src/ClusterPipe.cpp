#include "ClusterPipe.h"
#include "VideoDisplay.h"
#include <f1x/openauto/Common/Log.hpp>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;
namespace sink = aap_protobuf::service::media::sink::message;

static std::mutex gCurrentMutex;
static ClusterPipe *gCurrent = nullptr;  // the session's, while its child runs
static std::atomic<int> gView{ 1 };      // full map until our HMI says otherwise
static std::atomic<bool> gMainReady{ false };
static std::atomic<int> gPicture{ 0 };   // the phone's map until our HMI says otherwise

sink::VideoFrameRateType ClusterPipe::getVideoFPS() const { return sink::VIDEO_FPS_30; }
sink::VideoCodecResolutionType ClusterPipe::getVideoResolution() const { return sink::VIDEO_800x480; }

std::vector<uint8_t> ClusterPipe::message(char type, const uint8_t *data, uint32_t size)
{
    std::vector<uint8_t> m{ uint8_t(type), uint8_t(size), uint8_t(size >> 8), uint8_t(size >> 16), uint8_t(size >> 24) };
    if (data)
        m.insert(m.end(), data, data + size);
    return m;
}

void ClusterPipe::setView(int view)
{
    gView = view;
    std::lock_guard<std::mutex> lock(gCurrentMutex);
    OPENAUTO_LOG(info) << "[nachmi-aa] cluster view " << view << (gCurrent ? "" : " (kept for the next session)");
    if (gCurrent)
        gCurrent->send(message('V', nullptr, uint32_t(view)));
}

void ClusterPipe::setPicture(int picture)
{
    if (picture < 0 || picture > 2)
        return;
    gPicture = picture;
    std::lock_guard<std::mutex> lock(gCurrentMutex);
    OPENAUTO_LOG(info) << "[nachmi-aa] cluster picture " << picture << (gCurrent ? "" : " (kept for the next session)");
    if (gCurrent)
        gCurrent->send(message('P', nullptr, uint32_t(picture)));
}

void ClusterPipe::mainReady(bool ready)
{
    gMainReady = ready;
    std::lock_guard<std::mutex> lock(gCurrentMutex);
    if (ready && gCurrent)
        gCurrent->send(message('G', nullptr, 0));
}

bool ClusterPipe::init()
{
    if (!startChild())
        return true;  // the phone's session goes on; the cluster stays dark
    // after mutex_ is let go: setView and mainReady take gCurrentMutex first, then mutex_ (in send)
    std::lock_guard<std::mutex> current(gCurrentMutex);
    gCurrent = this;
    if (gMainReady)  // checked under gCurrentMutex: a mainReady(true) now cannot fall between check and gCurrent
        send(message('G', nullptr, 0));
    return true;
}

bool ClusterPipe::startChild()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (thread_.joinable())
        return false;
    int fds[2];
    if (pipe(fds) != 0) {
        OPENAUTO_LOG(error) << "[nachmi-aa] cluster: no pipe: " << std::strerror(errno);
        return false;
    }
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, fds[0], 0);
    posix_spawn_file_actions_addclose(&actions, fds[1]);
    char self[] = "/proc/self/exe", arg0[] = "nachmi-aa", arg1[] = "cluster";
    char *argv[] = { arg0, arg1, nullptr };
    int r = posix_spawn(&pid_, self, &actions, nullptr, argv, environ);
    posix_spawn_file_actions_destroy(&actions);
    ::close(fds[0]);
    if (r != 0) {
        OPENAUTO_LOG(error) << "[nachmi-aa] cluster: the cluster process did not start: " << std::strerror(r);
        ::close(fds[1]);
        pid_ = -1;
        return false;
    }
    OPENAUTO_LOG(info) << "[nachmi-aa] cluster process " << pid_ << " started";
    stopping_ = false;
    queue_.clear();
    queue_.push_back(message('V', nullptr, uint32_t(gView.load())));
    queue_.push_back(message('P', nullptr, uint32_t(gPicture.load())));
    thread_ = std::thread(&ClusterPipe::writer, this, fds[1]);
    return true;
}

void ClusterPipe::write(aasdk::messenger::Timestamp::ValueType, const aasdk::common::DataConstBuffer &buffer)
{
    send(message('F', buffer.cdata, uint32_t(buffer.size)));
}

void ClusterPipe::send(std::vector<uint8_t> m)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!thread_.joinable() || stopping_)
            return;
        // the child does not keep up (or hangs): frames are dropped, not piled up in our RAM. shortcut: the picture is
        // then broken until the phone's next key frame; look into it if this line shows
        if (queue_.size() >= 120) {
            OPENAUTO_LOG(error) << "[nachmi-aa] cluster process behind: " << queue_.size() << " frames dropped";
            queue_.clear();
        }
        queue_.push_back(std::move(m));
    }
    wake_.notify_one();
}

void ClusterPipe::writer(int fd)
{
    bool broken = false;
    for (;;) {
        std::vector<uint8_t> m;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (stopping_)
                break;
            m = std::move(queue_.front());
            queue_.pop_front();
        }
        size_t done = 0;
        while (!broken && done < m.size()) {
            ssize_t n = ::write(fd, m.data() + done, m.size() - done);
            if (n > 0)
                done += size_t(n);
            else if (errno != EINTR) {
                OPENAUTO_LOG(error) << "[nachmi-aa] cluster process gone: " << std::strerror(errno);
                broken = true;  // the rest of the session: nothing more for the cluster
            }
        }
    }
    ::close(fd);  // the child sees the end and leaves the cluster
}

void ClusterPipe::stop()
{
    {
        std::lock_guard<std::mutex> current(gCurrentMutex);
        if (gCurrent == this)
            gCurrent = nullptr;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_one();
    if (thread_.joinable())
        thread_.join();
    if (pid_ > 0) {
        // the child hides its picture and ends within a moment; one that hangs is killed after 3 s (not waited for here)
        int pid = pid_;
        std::thread([pid]() {
            for (int i = 0; i < 30; i++) {
                if (waitpid(pid, nullptr, WNOHANG) == pid) {
                    OPENAUTO_LOG(info) << "[nachmi-aa] cluster process " << pid << " ended";
                    return;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            OPENAUTO_LOG(error) << "[nachmi-aa] cluster process " << pid << " still running after 3 s: killed";
            kill(pid, SIGKILL);
            waitpid(pid, nullptr, 0);
        }).detach();
        pid_ = -1;
    }
}

ClusterPipe::~ClusterPipe()
{
    stop();
}

bool ClusterPipe::selfCheck()
{
    const uint8_t frame[] = { 0, 0, 0, 1, 0x65 };
    std::vector<uint8_t> f = message('F', frame, 5), v = message('V', nullptr, 3);
    return f.size() == 10 && f[0] == 'F' && f[1] == 5 && f[2] == 0 && f[5] == 0 && f[9] == 0x65
           && v == std::vector<uint8_t>{ 'V', 3, 0, 0, 0 } && message('F', nullptr, 0x01020304)[4] == 1;
}

static bool readAll(int fd, uint8_t *p, size_t n)
{
    while (n > 0) {
        ssize_t r = ::read(fd, p, n);
        if (r > 0) {
            p += r;
            n -= size_t(r);
        } else if (r == 0 || errno != EINTR) {
            return false;
        }
    }
    return true;
}

int runCluster()
{
    // Behind the rest (nice 10, set before any thread so all inherit it): the main picture, audio and the phone's
    // pings first. car 2026-12-21: load 6.7 in the first minutes after boot, both pictures at ~4 fps, session lost on
    // "Ping timer exceeded". Behind, the cluster drops frames (send's queue limit) instead of slowing the session.
    if (setpriority(PRIO_PROCESS, 0, 10) != 0)
        OPENAUTO_LOG(info) << "[cluster] nice 10 not set: " << std::strerror(errno);
    OPENAUTO_LOG(info) << "[cluster] started, nice " << getpriority(PRIO_PROCESS, 0);
    VideoDisplay display(ClusterLayout::fromEnvironment(), 30);
    display.init();
    std::vector<uint8_t> data;
    uint8_t head[5];
    size_t frames = 0;
    while (readAll(0, head, 5)) {
        const uint32_t n = uint32_t(head[1]) | uint32_t(head[2]) << 8 | uint32_t(head[3]) << 16 | uint32_t(head[4]) << 24;
        if (head[0] == 'G') {
            OPENAUTO_LOG(info) << "[cluster] the main picture's decoder is up: ours may open";
            display.go();
            continue;
        }
        if (head[0] == 'P') {
            display.setClusterPicture(int(n));
            continue;
        }
        if (head[0] == 'V') {
            display.setClusterView(int(n));
            OPENAUTO_LOG(info) << "[cluster] view " << n;
            continue;
        }
        if (head[0] != 'F' || n > 8 * 1024 * 1024) {
            OPENAUTO_LOG(error) << "[cluster] bad message '" << char(head[0]) << "' " << n << ": stopping";
            break;
        }
        data.resize(n);
        if (!readAll(0, data.data(), n))
            break;
        display.write(0, aasdk::common::DataConstBuffer(data));
        frames++;
    }
    OPENAUTO_LOG(info) << "[cluster] pipe closed after " << frames << " frames";
    display.stop();
    return 0;
}
