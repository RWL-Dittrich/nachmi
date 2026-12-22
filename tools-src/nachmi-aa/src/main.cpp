// nachmi-aa: our own Android Auto head unit for the unit (notes/openauto.md), on aasdk with openauto's session code
// (../openauto): the whole protocol over USB (accessory switch, TLS, service discovery, channels); the video is
// shown on the screen (VideoDisplay, stage 3), audio goes to ALSA (AlsaAudioOutput).
// Runs instead of the vendor daemon (conn_AndroidAutoProjection.out must be stopped: both would claim the device).
//
// Environment: NACHMI_AA_VIDEO  file to save the H.264 stream to, for tests (at most 20 MB; default: not saved)
//              NACHMI_AA_DEBUG  "1" = aasdk and openauto log at debug (USB, messages, about 300 KB/s); else info
//              NACHMI_AA_TEST   an H.264 file: show it (30 fps) instead of waiting for a phone, then exit
//              NACHMI_AA_KEYS   FIFO our HMI writes steering-wheel keys to, one word per line (default
//                               /tmp/nachmi-aa-keys; created here): next, previous, playpause, call, voice (assistant), hide, show,
//                               quit (car off: end the session, then idle), resume (car on: wait for a phone again),
//                               size <width> (1632, 1344 or 1920: the picture's width from the next session; ends a
//                               running session with another width), cluster-view <n> (the cluster's view, signal 774:
//                               0 none, 1 full map, 2 pop-up, 3 window; ClusterPipe.h), cluster-picture <n> (what goes on
//                               the cluster: 0 the phone's map, 1 a test pattern, 2 nothing; our HMI's Cluster diagnostics)
//              NACHMI_AA_MEDIA  file for what the phone plays, read by our HMI (default /tmp/nachmi-aa-media; MediaStatus.h)
//              NACHMI_AA_BTADDR the car's Bluetooth address sent to the phone (default: /sys/class/net/conti_pan/address)
//              NACHMI_AA_CLUSTER what the instrument cluster gets from the phone: "on" (default) = the turns (NavStatus.h)
//                               and the map picture (ClusterVideo.h), "map" = the map only, "turns" = the turns
//                               only, "off" = nothing (the phone is told of neither, protocol 1.6 as before)
//              NACHMI_AA_MINOR  the protocol minor version asked for (default 7 with the cluster, else 6; 1.7 makes
//                               the phone send lanes and arrival)
//              NACHMI_AA_CLUSTER_UI the layout the phone draws the cluster's map for, and the cluster's views (ClusterVideo.h)
//              NACHMI_AA_WMLIB  the vendor window manager's client library (default /usr/lib/libWindowManagerLib.so)
//              NACHMI_AA_NAV    file for the phone's turns, read by our HMI (default /tmp/nachmi-aa-nav; NavStatus.h)
#include <iostream>
#include <aasdk/USB/AOAPDevice.hpp>
#include <aasdk/USB/AccessoryModeQueryChainFactory.hpp>
#include <aasdk/USB/AccessoryModeQueryFactory.hpp>
#include <aasdk/USB/USBWrapper.hpp>
#include <aasdk/Transport/SSLWrapper.hpp>
#include <aasdk/Transport/USBTransport.hpp>
#include <aasdk/Messenger/Cryptor.hpp>
#include <aasdk/Messenger/MessageInStream.hpp>
#include <aasdk/Messenger/MessageOutStream.hpp>
#include <aasdk/Messenger/Messenger.hpp>
#include <boost/log/core.hpp>
#include <boost/log/expressions.hpp>
#include <aasdk/Common/ModernLogger.hpp>
#include <f1x/openauto/Common/Log.hpp>
#include <f1x/openauto/autoapp/Service/AndroidAutoEntity.hpp>
#include <f1x/openauto/autoapp/Service/Pinger.hpp>
#include <f1x/openauto/autoapp/Service/MediaSink/VideoService.hpp>
#include <f1x/openauto/autoapp/Service/MediaSink/MediaAudioService.hpp>
#include <f1x/openauto/autoapp/Service/MediaSink/GuidanceAudioService.hpp>
#include <f1x/openauto/autoapp/Service/MediaSource/MicrophoneMediaSourceService.hpp>
#include "VideoDisplay.h"
#include <f1x/openauto/autoapp/Service/MediaSink/SystemAudioService.hpp>
#include <f1x/openauto/autoapp/Service/Sensor/SensorService.hpp>
#include <f1x/openauto/autoapp/Service/InputSource/InputSourceService.hpp>
#include <f1x/openauto/autoapp/Service/Bluetooth/BluetoothService.hpp>
#include "MediaStatus.h"
#include "NavStatus.h"
#include "ClusterVideo.h"
#include "ClusterPipe.h"
#include <csignal>
#include <aasdk/Version.hpp>
#include "UsbHub.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <mutex>
#include <thread>
#include <cctype>
#include <chrono>
#include <string>
#include <deque>
#include <fstream>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <iterator>
#include <vector>

namespace oa = f1x::openauto::autoapp;

static std::string qgetenvDefault(const char *name) { const char *v = std::getenv(name); return v ? v : ""; }
// NACHMI_AA_CLUSTER: on, map, turns or off (anything else is on)
static std::string cluster()
{
    const std::string c = qgetenvDefault("NACHMI_AA_CLUSTER");
    return c == "map" || c == "turns" || c == "off" ? c : "on";
}
namespace sink = aap_protobuf::service::media::sink::message;

// The car's Bluetooth for the AA Bluetooth channel: with its address the phone links HFP (calls) to the car, as under
// the vendor daemon. conti_pan's MAC is the car's BT address (2026-10-29); BluetoothService logs it and the phone's.
class CarBluetoothDevice : public oa::projection::IBluetoothDevice {
public:
    CarBluetoothDevice() : address_(qgetenvDefault("NACHMI_AA_BTADDR"))
    {
        if (address_.empty())
            std::getline(std::ifstream("/sys/class/net/conti_pan/address"), address_);
        for (auto &c : address_)
            c = std::toupper(static_cast<unsigned char>(c));  // the "AA:BB:..." form openauto sends
    }

    void stop() override {}
    // shortcut: assumes the phone is already paired with the car; new phones pair in System settings > Bluetooth.
    // Ask btsvc's GetDeviceList if unpaired phones should pair through AA.
    bool isPaired(const std::string &) const override { return true; }
    std::string getAdapterAddress() const override { return address_; }
    bool isAvailable() const override { return !address_.empty(); }

private:
    std::string address_;
};

// When the phone's last video packet came (ms on the steady clock), for the late-packet line of the music
static std::atomic<long long> lastVideoMs{ 0 };
static long long steadyMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// The H.264 stream also goes to a file with NACHMI_AA_VIDEO, for tests (VideoDisplay shows it; its video setup is what the phone gets).
class FileVideoOutput : public oa::projection::IVideoOutput {
public:
    explicit FileVideoOutput(const char *path) : path_(path) {}

    bool open() override { return true; }

    bool init() override
    {
        if (!file_ && !path_.empty()) {
            file_ = std::fopen(path_.c_str(), "wb");
            OPENAUTO_LOG(info) << "[nachmi-aa] video init, writing " << path_ << (file_ ? "" : " FAILED");
        }
        return true;
    }

    void write(aasdk::messenger::Timestamp::ValueType, const aasdk::common::DataConstBuffer &buffer) override
    {
        lastVideoMs = steadyMs();
        if (frames_ % 300 == 0)
            OPENAUTO_LOG(info) << "[nachmi-aa] video frame " << frames_ << ", " << bytes_ << " bytes so far";
        frames_++;
        bytes_ += buffer.size;
        if (file_ && bytes_ <= kMaxBytes)
            std::fwrite(buffer.cdata, 1, buffer.size, file_);
        if (file_ && bytes_ > kMaxBytes) {
            std::fclose(file_);
            file_ = nullptr;
            OPENAUTO_LOG(info) << "[nachmi-aa] video file full";
        }
    }

    void stop() override
    {
        OPENAUTO_LOG(info) << "[nachmi-aa] video stop after " << frames_ << " frames, " << bytes_ << " bytes";
        if (file_)
            std::fflush(file_);
    }

    // unused: VideoDisplay answers these
    sink::VideoFrameRateType getVideoFPS() const override { return sink::VIDEO_FPS_30; }
    sink::VideoCodecResolutionType getVideoResolution() const override { return sink::VIDEO_1920x1080; }
    size_t getScreenDPI() const override { return 240; }
    QRect getVideoMargins() const override { return QRect(); }

private:
    static const size_t kMaxBytes = 20 * 1024 * 1024;  // in /tmp (RAM) on the unit
    std::string path_;
    std::FILE *file_ = nullptr;
    size_t frames_ = 0, bytes_ = 0;
};

// alsa-lib's PCM calls, declared here: the host's headers are newer than the unit's libasound (only these are used)
extern "C" {
struct _snd_pcm;
int snd_pcm_open(_snd_pcm **pcm, const char *name, int stream, int mode);
int snd_pcm_set_params(_snd_pcm *pcm, int format, int access, unsigned int channels, unsigned int rate,
                       int soft_resample, unsigned int latency);
long snd_pcm_writei(_snd_pcm *pcm, const void *buffer, unsigned long frames);
long snd_pcm_readi(_snd_pcm *pcm, void *buffer, unsigned long frames);
int snd_pcm_recover(_snd_pcm *pcm, int err, int silent);
int snd_pcm_drop(_snd_pcm *pcm);
int snd_pcm_wait(_snd_pcm *pcm, int timeout);
int snd_pcm_start(_snd_pcm *pcm);
int snd_pcm_delay(_snd_pcm *pcm, long *delay);  // snd_pcm_sframes_t is long on ARM
int snd_pcm_close(_snd_pcm *pcm);
const char *snd_strerror(int errnum);
}

// One AudioManager command through dbus-send (blocking, ~30 ms); returns the connection id of a Connect, else 0.
static int audioManager(const std::string &call)
{
    std::string cmd = "dbus-send --system --print-reply --dest=com.contiautomotive.Multimedia.AudioManager "
                      "/com/contiautomotive/Multimedia/AudioManager org.genivi.audiomanager.CommandInterface." + call + " 2>&1";
    std::string out;
    if (std::FILE *f = popen(cmd.c_str(), "r")) {
        char line[256];
        while (std::fgets(line, sizeof line, f))
            out += line;
        pclose(f);
    }
    int result = -1, id = 0;  // reply: int16 result, uint16 connection id
    std::sscanf(out.c_str(), "%*[^\n]\n int16 %d\n uint16 %d", &result, &id);
    OPENAUTO_LOG(info) << "[nachmi-aa] AudioManager " << call << ": result " << result << (id ? ", connection " + std::to_string(id) : "");
    return result == 0 ? id : 0;
}

// Android Auto's audio to the car's speakers: PCM straight to the ALSA device the vendor daemon used for that stream
// (notes/projection.md: media hw:imxesai,1 48 kHz, system hw:imxspdif,0 16 kHz); our HMI routes Android Auto's
// source to the speakers in the AudioManager (OwnAndroidAuto). The device is open while the phone plays.
// Environment: NACHMI_AA_PCM_<NAME> another ALSA device, e.g. NACHMI_AA_PCM_MEDIA=plughw:imxesai,1
// Live catch-up for the phone's music (owner, 2026-11-08: "catch up like live radio"). The phone sends the next audio
// packet only once we ack the last (max_unacked 1), and we ack once it is in ALSA: so after the radio link stalls the
// phone holds a backlog and we stay that far behind for the rest of the stream (car, 2026-11-07 run-114: 22 s short in
// the first 136 s). Each packet's delay = our clock - the phone's timestamp; the stream's smallest is the baseline. Over
// kStart ms above it we skip packets (acked at once, so the backlog comes in faster) until within kStop ms. A real
// backlog drains fast; if 1 s of skipping did not bring the delay down by 100 ms (or 10 s of it did not get there:
// the phone itself slower than real time, or its clock), catch-up is off for the rest of the stream and we play on.
// Timestamp unit (us, ns, ms) from the first two packets and the first one's length; none: no catch-up.
// Under kStart nothing is skipped: from kCreep ms behind the music plays kCreepRate faster (0.5 %, 9 cents: not
// heard) until it is back under it, also after catch-up went off (owner, 2026-11-23: "speed up ever so slightly, so
// it slowly creeps back"; car 2026-11-20: 220 ms behind for 7 minutes, 2026-11-22: 371 ms for 31). 200 ms take 40 s.
// The delay counts what ALSA holds, so with a phone that has no backlog the faster play only uses up buffer, down to
// kCreep, and stops. stretch() does the faster play: linear between neighbouring frames, the position carried over
// packets.
class LiveCatchUp {
public:
    static constexpr double kStart = 250, kStop = 50, kGiveUp = 10000, kProgress = 1000, kCreep = 120, kCreepRate = 0.005;
    double speed() const { return lag_ > kCreep ? 1 + kCreepRate : 1; }
    // `frames` of `in` (`ch` channels) into `out`, one frame every `step` input frames; pos (0 at the start) and
    // prev (the last input frame) carry over to the next packet. Returns the frames in `out`.
    static size_t stretch(const int16_t *in, size_t frames, unsigned ch, double step, double &pos, std::vector<int16_t> &prev,
                          std::vector<int16_t> &out);
    // play a packet of `ms` stamped `ts` (the phone's clock) that came at `nowMs` (ours)? `event`: a line to log, or ""
    bool play(uint64_t ts, double nowMs, double ms);
    double lag() const { return lag_; }
    double skipped() const { return skipped_; }
    int catchUps() const { return catchUps_; }
    std::string event;
    static bool selfCheck();

private:
    double secPerTick = 0, lastMs = 0, base = 1e300, lag_ = 0, skipped_ = 0, skippedNow = 0, lagAtStart = 0;
    uint64_t lastTs = 0;
    bool catching = false, off = false;
    int catchUps_ = 0;
};

bool LiveCatchUp::play(uint64_t ts, double nowMs, double ms)
{
    event.clear();
    if (ts == 0)
        return true;
    if (secPerTick == 0) {
        if (lastTs && ts > lastTs) {
            const double s = lastMs / 1000 / double(ts - lastTs);  // seconds per tick
            for (double unit : { 1e-6, 1e-9, 1e-3 })
                if (s > unit / 2 && s < unit * 2) {
                    secPerTick = unit;
                    break;
                }
            event = secPerTick == 1e-6 ? "timestamps in us: catch-up on" : secPerTick == 1e-9 ? "timestamps in ns: catch-up on"
                    : secPerTick == 1e-3 ? "timestamps in ms: catch-up on" : "timestamps unusable: no catch-up";
        }
        lastTs = ts;
        lastMs = ms;
        if (secPerTick == 0)
            return true;
    }
    const double late = nowMs - double(ts) * secPerTick * 1000;
    base = std::min(base, late);
    lag_ = late - base;
    if (off)
        return true;  // no more skipping in this stream; the delay is still followed, for speed()
    if (!catching && lag_ > kStart) {
        catching = true;
        skippedNow = 0;
        lagAtStart = lag_;
        ++catchUps_;
        event = "behind by " + std::to_string(int(lag_)) + " ms: catching up";
    }
    if (!catching)
        return true;
    const bool stuck = skippedNow >= kGiveUp || (skippedNow >= kProgress && lag_ > lagAtStart - 100);
    if (lag_ > kStop && !stuck) {
        skipped_ += ms;
        skippedNow += ms;
        return false;
    }
    catching = false;
    if (lag_ > kStop) {
        off = true;
        event = "could not catch up (" + std::to_string(int(skippedNow)) + " ms skipped, still " + std::to_string(int(lag_))
                + " ms behind): catch-up off for this stream";
    } else {
        event = "caught up, " + std::to_string(int(skippedNow)) + " ms skipped";
    }
    return true;
}

size_t LiveCatchUp::stretch(const int16_t *in, size_t frames, unsigned ch, double step, double &pos, std::vector<int16_t> &prev,
                            std::vector<int16_t> &out)
{
    out.clear();
    prev.resize(ch);
    for (; frames > 0 && pos < double(frames - 1); pos += step) {
        const long i = long(std::floor(pos));  // -1: the last frame of the packet before
        const double f = pos - double(i);
        for (unsigned c = 0; c < ch; ++c) {
            const double a = i < 0 ? prev[c] : in[size_t(i) * ch + c], b = in[size_t(i + 1) * ch + c];
            out.push_back(int16_t(std::lround(a + (b - a) * f)));
        }
    }
    if (frames > 0) {
        pos -= double(frames);
        std::copy(in + (frames - 1) * ch, in + frames * ch, prev.begin());
    }
    return out.size() / ch;
}

// 10 ms packets in us: a steady stream with 20 ms of arrival jitter never skips; a 2 s stall followed by the backlog
// coming in fast skips once, about the stall; a phone slower than real time gives up after 1 s and plays on
bool LiveCatchUp::selfCheck()
{
    LiveCatchUp a;
    bool ok = true;
    uint64_t ts = 5000000;
    double now = 0;
    for (int i = 0; i < 500; ++i, ts += 10000, now += 10)
        ok = ok && a.play(ts, now + (i * 37) % 20, 10);
    now += 2000;  // the stall
    for (int i = 0; i < 400; ++i, ts += 10000, now += 1)
        a.play(ts, now, 10);
    for (int i = 0; i < 100; ++i, ts += 10000, now += 10)
        ok = ok && a.play(ts, now, 10);
    ok = ok && a.catchUps() == 1 && a.skipped() > 1500 && a.skipped() < 2200;
    LiveCatchUp b;
    ts = 5000000, now = 0;
    bool playsAgain = false;
    for (int i = 0; i < 3000; ++i, ts += 10000, now += 12)
        playsAgain = b.play(ts, now, 10);
    ok = ok && playsAgain && b.catchUps() == 1 && b.skipped() >= kProgress && b.skipped() < kProgress + 50;
    // catch-up is off for b and it is still behind: faster; a (caught up): normal speed
    ok = ok && b.speed() > 1 && a.speed() == 1;
    // a ramp in 10 packets of 480 stereo frames, 0.5 % faster: 0.5 % fewer frames, still a ramp, both channels alike
    std::vector<int16_t> in(960), prev, out;
    double pos = 0;
    size_t total = 0;
    int last = -1;
    for (int p = 0; p < 10; ++p) {
        for (int i = 0; i < 480; ++i)
            in[size_t(i) * 2] = in[size_t(i) * 2 + 1] = int16_t(p * 480 + i);
        size_t n = stretch(in.data(), 480, 2, 1 + kCreepRate, pos, prev, out);
        for (size_t i = 0; i < n; ++i) {
            ok = ok && out[i * 2] >= last && out[i * 2] <= last + 2 && out[i * 2] == out[i * 2 + 1];
            last = out[i * 2];
        }
        total += n;
    }
    return ok && total >= 4774 && total <= 4777;  // 4800 / 1.005 = 4776.1
}

class AlsaAudioOutput : public oa::projection::IAudioOutput {
public:
    // route: an AudioManager connection held only while this stream plays (guidance: 40 -> 12; held for the whole
    // session it made the volume knob change the navigation volume, car 2026-11-01)
    AlsaAudioOutput(const char *name, const char *device, uint32_t channels, uint32_t rate, const char *route = nullptr)
        : name_(name), device_(device), channels_(channels), rate_(rate), route_(route ? route : "")
    {
        std::string env = "NACHMI_AA_PCM_" + name_;
        for (char &c : env)
            c = std::toupper(c);
        if (std::getenv(env.c_str()))
            device_ = std::getenv(env.c_str());
    }
    ~AlsaAudioOutput() override { close(); }

    bool open() override { return true; }
    void start() override
    {
        if (pcm_)
            return;
        if (!route_.empty() && !connection_)
            connection_ = audioManager("Connect " + route_);
        int r = snd_pcm_open(&pcm_, device_.c_str(), 0 /* playback */, 0);
        // S16_LE (2), interleaved (3), resampled if the device wants another rate; 100 ms of buffer, music 300 ms
        // (owner, 2026-11-08: it stuttered when the radio link stalled for more than 100 ms; ~200 ms later now)
        if (r == 0)
            r = snd_pcm_set_params(pcm_, 2, 3, channels_, rate_, 1, name_ == "media" ? 300000 : 100000);
        OPENAUTO_LOG(info) << "[nachmi-aa] audio " << name_ << " start on " << device_ << ": "
                           << (r == 0 ? "ok" : snd_strerror(r));
        if (r != 0)
            close();
        started_ = std::chrono::steady_clock::now();
        heard_ = 0;
        live_ = LiveCatchUp();
        stretchPos_ = 0;
        madeUp_ = 0;
        lastStart_ = 0;
        late_ = 0;
        underruns_ = 0;
        windowMs_ = 0;
        windowBytes_ = 0;
    }
    void write(aasdk::messenger::Timestamp::ValueType timestamp, const aasdk::common::DataConstBuffer &buffer) override
    {
        bytes_ += buffer.size;
        if (!pcm_)
            return;
        unsigned long frames = buffer.size / (channels_ * 2);
        const double ms = frames * 1000.0 / rate_;
        // A late packet (car 2026-11-22: the music's packets stop for about 0.45 s mid-drive, then come in a burst;
        // who stalls was not in the log). The phone sends the next once we acked the last, and we ack when write()
        // returns: "idle" about the gap = we were waiting, the phone or USB (or our own threads before this call)
        // was late; "our write took" about the gap = ALSA held us. Video quiet as long = the whole link.
        const long long t0 = steadyMs();
        if (lastStart_ && t0 - lastStart_ - ms > 200 && (++late_ <= 20 || late_ % 50 == 0)) {
            char load[64] = "?";
            if (FILE *f = std::fopen("/proc/loadavg", "r")) {
                if (std::fgets(load, sizeof load, f))
                    load[std::strcspn(load, "\n")] = 0;
                std::fclose(f);
            }
            OPENAUTO_LOG(info) << "[nachmi-aa] audio " << name_ << ": packet " << t0 - lastStart_ << " ms after the last: idle "
                               << t0 - lastEnd_ << " ms, our write took " << lastEnd_ - lastStart_ << " ms, last video packet "
                               << t0 - lastVideoMs << " ms ago, load " << load;
        }
        lastStart_ = t0;
        struct Done {
            long long &end;
            ~Done() { end = steadyMs(); }
        } done{ lastEnd_ };
        const double nowMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started_).count();
        windowBytes_ += buffer.size;
        if (nowMs - windowMs_ >= 30000) {  // how the stream keeps up, every 30 s
            OPENAUTO_LOG(info) << "[nachmi-aa] audio " << name_ << ": in " << int((nowMs - windowMs_) / 1000) << " s got "
                               << double(windowBytes_) / (channels_ * 2) / rate_ << " s of audio, " << int(live_.lag())
                               << " ms behind, " << underruns_ << " underruns"
                               << (name_ == "media" && live_.speed() > 1 ? ", playing 0.5 % faster" : "");
            windowMs_ = nowMs;
            windowBytes_ = 0;
        }
        // start-up timing (owner, 2026-11-06: media heard ~3 s after play): the first packet, and the first one with
        // sound, after start(), with what ALSA still holds. Late sound = the phone/adapter; early = after ALSA.
        if (heard_ < 2) {
            const int16_t *x = reinterpret_cast<const int16_t *>(buffer.cdata);
            int peak = 0;
            for (size_t i = 0; i < buffer.size / 2; ++i)
                peak = std::max(peak, std::abs(int(x[i])));
            if (heard_ == 0 || peak > 100) {
                long queued = -1;
                snd_pcm_delay(pcm_, &queued);
                OPENAUTO_LOG(info) << "[nachmi-aa] audio " << name_ << (heard_ == 0 ? " first packet" : " first sound")
                                   << " after " << std::chrono::duration_cast<std::chrono::milliseconds>(
                                          std::chrono::steady_clock::now() - started_).count()
                                   << " ms, peak " << peak << ", ALSA holds " << queued * 1000 / long(rate_) << " ms";
                heard_ = peak > 100 ? 2 : 1;
            }
        }
        if (name_ == "media") {  // music only: catch up like live radio (LiveCatchUp)
            // when this packet will be heard (now + what ALSA still holds), so a full 300 ms buffer is no delay to it
            long queued = 0;
            if (snd_pcm_delay(pcm_, &queued) != 0 || queued < 0)
                queued = 0;
            const bool play = live_.play(timestamp, nowMs + queued * 1000.0 / rate_, ms);
            if (!live_.event.empty())
                OPENAUTO_LOG(info) << "[nachmi-aa] audio " << name_ << ": " << live_.event;
            if (!play)
                return;  // acked at once: the backlog comes in faster
        }
        const void *data = buffer.cdata;
        if (name_ == "media" && live_.speed() > 1) {  // a little behind: a little faster (LiveCatchUp)
            const unsigned long all = frames;
            frames = LiveCatchUp::stretch(reinterpret_cast<const int16_t *>(buffer.cdata), all, channels_, live_.speed(),
                                          stretchPos_, stretchPrev_, stretched_);
            data = stretched_.data();
            madeUp_ += double(all - frames) * 1000.0 / rate_;
        } else {
            stretchPos_ = 0;
        }
        long n = snd_pcm_writei(pcm_, data, frames);
        if (n < 0 && snd_pcm_recover(pcm_, int(n), 1) == 0) {  // underrun: the phone sent late; play on
            if (++underruns_ <= 5 || underruns_ % 50 == 0)
                OPENAUTO_LOG(info) << "[nachmi-aa] audio " << name_ << ": underrun " << underruns_ << " at "
                                   << int(nowMs / 1000) << " s";
            n = snd_pcm_writei(pcm_, data, frames);
        }
        if (n < 0 && errors_++ < 5)
            OPENAUTO_LOG(error) << "[nachmi-aa] audio " << name_ << ": " << snd_strerror(int(n));
    }
    void stop() override
    {
        OPENAUTO_LOG(info) << "[nachmi-aa] audio " << name_ << " stop, " << bytes_ << " bytes, " << underruns_
                           << " underruns, " << live_.catchUps() << " catch-ups, " << int(live_.skipped()) << " ms skipped, "
                           << int(madeUp_) << " ms made up by playing faster";
        close();
    }
    void suspend() override { stop(); }
    uint32_t getSampleSize() const override { return 16; }
    uint32_t getChannelCount() const override { return channels_; }
    uint32_t getSampleRate() const override { return rate_; }

private:
    void close()
    {
        if (pcm_) {
            snd_pcm_drop(pcm_);
            snd_pcm_close(pcm_);
            pcm_ = nullptr;
        }
        if (connection_) {
            audioManager("Disconnect uint16:" + std::to_string(connection_));
            connection_ = 0;
        }
    }

    std::string name_, device_;
    uint32_t channels_, rate_;
    std::string route_;
    int connection_ = 0;
    _snd_pcm *pcm_ = nullptr;
    size_t bytes_ = 0, errors_ = 0;
    std::chrono::steady_clock::time_point started_;
    int heard_ = 2;  // 0 after start(), 1 after the first packet, 2 once sound came
    LiveCatchUp live_;
    size_t underruns_ = 0, windowBytes_ = 0;
    double windowMs_ = 0;  // since start(): the 30 s log
    double stretchPos_ = 0, madeUp_ = 0;  // LiveCatchUp::stretch's position; ms gained by the faster play, this stream
    std::vector<int16_t> stretchPrev_, stretched_;
    long long lastStart_ = 0, lastEnd_ = 0;  // steadyMs() when the last write() began and returned; 0: none yet
    size_t late_ = 0;                        // late packets logged in this stream
};

// The car's microphone for the phone (Assistant): ALSA "voice" (asound.conf: plug on hw:soundsoundgener,1, mic 1 of
// the stereo port, meant for 16 kHz), captured while the phone has the microphone open and handed over in ~64 ms
// chunks. Opening it also asks the AudioManager for Android Auto's voice-recognition microphone route,
// SRC_AAP_VR_MIC (44) -> SINK_AAP (45), as the vendor app would; our HMI serves that sink (AapAudio).
// Environment: NACHMI_AA_PCM_MIC another ALSA device; NACHMI_AA_MIC_ROUTE=0 no AudioManager route
// shortcut: route ids from the AudioManager's lists (aarecon), never seen in use: the vendor session had no Assistant.
class AlsaAudioInput : public oa::projection::IAudioInput {
public:
    AlsaAudioInput()
    {
        if (std::getenv("NACHMI_AA_PCM_MIC"))
            device_ = std::getenv("NACHMI_AA_PCM_MIC");
    }
    ~AlsaAudioInput() override { stop(); }

    bool open() override { return true; }
    bool isActive() const override { return active_; }
    void read(ReadPromise::Pointer promise) override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!chunks_.empty()) {
            promise->resolve(std::move(chunks_.front()));
            chunks_.pop_front();
        } else {
            pending_ = std::move(promise);
        }
    }
    void start(StartPromise::Pointer promise) override
    {
        if (!active_) {
            const char *route = std::getenv("NACHMI_AA_MIC_ROUTE");
            if (!route || std::strcmp(route, "0") != 0)
                connection_ = audioManager("Connect uint16:44 uint16:45");
            int r = snd_pcm_open(&pcm_, device_.c_str(), 1 /* capture */, 0);
            if (r == 0)
                r = snd_pcm_set_params(pcm_, 2, 3, 1, 16000, 1, 100000);  // S16_LE, interleaved, mono, 16 kHz
            if (r == 0)
                snd_pcm_start(pcm_);  // a capture waits for a read to start it; we poll first
            OPENAUTO_LOG(info) << "[nachmi-aa] microphone start on " << device_ << ": " << (r == 0 ? "ok" : snd_strerror(r))
                               << ", route " << connection_;
            if (r != 0 && pcm_) {
                snd_pcm_close(pcm_);
                pcm_ = nullptr;
            }
            active_ = true;  // without a device the phone just hears nothing
            if (pcm_)
                thread_ = std::thread(&AlsaAudioInput::capture, this);
        }
        promise->resolve();
    }
    void stop() override
    {
        if (!active_)
            return;
        active_ = false;
        if (thread_.joinable())
            thread_.join();
        if (pcm_) {
            snd_pcm_drop(pcm_);
            snd_pcm_close(pcm_);
            pcm_ = nullptr;
        }
        if (connection_ > 0)
            audioManager("Disconnect uint16:" + std::to_string(connection_));
        OPENAUTO_LOG(info) << "[nachmi-aa] microphone stop, " << bytes_ << " bytes";
        connection_ = 0;
        std::lock_guard<std::mutex> lock(mutex_);
        chunks_.clear();
        if (pending_)
            pending_->reject();
        pending_.reset();
    }
    uint32_t getSampleSize() const override { return 16; }
    uint32_t getChannelCount() const override { return 1; }
    uint32_t getSampleRate() const override { return 16000; }

private:
    void capture()
    {
        int idle = 0;
        while (active_) {
            // wait at most 100 ms: a port that delivers nothing (car 2026-11-01) must not hang stop()'s join, which
            // runs on an io thread; four such hangs froze touch and everything else sent to the phone
            int w = snd_pcm_wait(pcm_, 100);
            if (w == 0) {
                // opened before the router had switched the microphone path (it acks our HMI's sink a moment after
                // Connect): that stream never delivers (car 2026-11-01). Reopen once a second, up to 5 times.
                if (++idle % 10 == 0 && idle <= 50) {
                    snd_pcm_close(pcm_);
                    pcm_ = nullptr;
                    int r = snd_pcm_open(&pcm_, device_.c_str(), 1, 0);
                    if (r == 0)
                        r = snd_pcm_set_params(pcm_, 2, 3, 1, 16000, 1, 100000);
                    if (r == 0)
                        snd_pcm_start(pcm_);
                    OPENAUTO_LOG(info) << "[nachmi-aa] microphone: no sound, reopened " << device_ << ": "
                                       << (r == 0 ? "ok" : snd_strerror(r));
                    if (r != 0) {
                        if (pcm_)
                            snd_pcm_close(pcm_);
                        pcm_ = nullptr;
                        break;
                    }
                }
                continue;
            }
            idle = 0;
            aasdk::common::Data chunk(2048);
            long n = snd_pcm_readi(pcm_, chunk.data(), chunk.size() / 2);
            if (n < 0) {
                if (snd_pcm_recover(pcm_, int(n), 1) < 0)
                    break;
                continue;
            }
            chunk.resize(size_t(n) * 2);
            bytes_ += chunk.size();
            std::lock_guard<std::mutex> lock(mutex_);
            if (pending_) {
                pending_->resolve(std::move(chunk));
                pending_.reset();
            } else if (chunks_.size() < 16) {  // ~1 s; older sound is no use to the Assistant
                chunks_.push_back(std::move(chunk));
            }
        }
    }

    // One AudioManager call through dbus-send (nachmi-aa has no D-Bus library); for Connect, the connection id.

    std::string device_ = "voice";
    std::atomic<bool> active_{false};
    _snd_pcm *pcm_ = nullptr;
    std::thread thread_;
    std::mutex mutex_;
    std::deque<aasdk::common::Data> chunks_;
    ReadPromise::Pointer pending_;
    int connection_ = 0;
    std::atomic<size_t> bytes_{0};
};

// The touchscreen (VideoDisplay::touchscreen; VideoDisplay hands it the touches on its surface, from its own thread)
// and the steering-wheel keys our HMI passes on (readKeys). One for all sessions; each session starts and stops it.
class CarInput : public oa::projection::IInputDevice {
public:
    void start(oa::projection::IInputDeviceEventHandler &handler) override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        handler_ = &handler;
    }
    void stop() override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        handler_ = nullptr;
    }
    void send(const oa::projection::TouchEvent &event)
    {
        if (event.type == aap_protobuf::service::inputsource::message::ACTION_DOWN)  // one line per tap, to check the mapping
            OPENAUTO_LOG(info) << "[nachmi-aa] touch down at " << event.pointers[0].x << "," << event.pointers[0].y;
        std::lock_guard<std::mutex> lock(mutex_);
        if (handler_)
            handler_->onTouchEvent(event);  // InputSourceService queues it on its strand
    }
    // a key press and its release, as the phone expects
    void key(sink::KeyCode code)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        OPENAUTO_LOG(info) << "[nachmi-aa] key " << code << (handler_ ? "" : " (no session)");
        if (!handler_)
            return;
        handler_->onButtonEvent({oa::projection::ButtonEventType::PRESS, oa::projection::WheelDirection::NONE, code});
        handler_->onButtonEvent({oa::projection::ButtonEventType::RELEASE, oa::projection::WheelDirection::NONE, code});
    }
    ButtonCodes getSupportedButtonCodes() const override
    {
        return {sink::KEYCODE_MEDIA_NEXT, sink::KEYCODE_MEDIA_PREVIOUS, sink::KEYCODE_MEDIA_PLAY_PAUSE, sink::KEYCODE_CALL,
                sink::KEYCODE_SEARCH};
    }
    // our HMI hides/shows Android Auto: the phone stops/starts drawing (video focus native/projected)
    void projected(bool on)
    {
        auto v = video.lock();
        OPENAUTO_LOG(info) << "[nachmi-aa] video " << (on ? "shown" : "hidden") << (v ? "" : " (no session)");
        if (v)
            v->setProjected(on);
    }
    std::weak_ptr<oa::service::mediasink::VideoMediaSinkService> video;
    bool hasTouchscreen() const override { return true; }
    QRect getTouchscreenGeometry() const override { return VideoDisplay::touchscreen(); }

private:
    std::mutex mutex_;
    oa::projection::IInputDeviceEventHandler *handler_ = nullptr;
};

// One phone at a time: wait for an Android device (the USB hub switches it to accessory mode), run the session,
// wait again when it ends. As openauto's App, without its TCP (wireless) side.
class App : public oa::service::IAndroidAutoEntityEventHandler, public std::enable_shared_from_this<App> {
public:
    App(boost::asio::io_service &io, aasdk::usb::USBWrapper &usb, aasdk::usb::IUSBHub::Pointer hub,
        const char *videoPath)
        : io_(io), usb_(usb), strand_(io), hub_(std::move(hub)), videoPath_(videoPath) {}

    void waitForDevice()
    {
        strand_.dispatch([this, self = shared_from_this()]() {
            if (idle_)
                return;
            OPENAUTO_LOG(info) << "[nachmi-aa] waiting for a phone";
            auto promise = aasdk::usb::IUSBHub::Promise::defer(strand_);
            promise->then([this, self](aasdk::usb::DeviceHandle handle) { onDevice(std::move(handle)); },
                          [this, self](const aasdk::error::Error &e) {
                              if (e == aasdk::error::ErrorCode::OPERATION_ABORTED)  // quit, or a new wait
                                  OPENAUTO_LOG(info) << "[nachmi-aa] USB hub: stopped waiting";
                              else
                                  OPENAUTO_LOG(error) << "[nachmi-aa] USB hub: " << e.what();
                          });
            hub_->start(std::move(promise));
            // a phone already plugged in comes as an arrival too (the hub's ENUMERATE); aasdk's ConnectedAccessoriesEnumerator
            // is gone: it asked the same device at the same time (two switches at once, car 2026-11-09)
        });
    }

    void onAndroidAutoQuit() override
    {
        strand_.dispatch([this, self = shared_from_this()]() {
            OPENAUTO_LOG(info) << "[nachmi-aa] session ended";
            if (entity_) {
                entity_->stop();
                entity_.reset();
            }
            if (pendingWidth_) {  // between sessions now (setWidth)
                if (!VideoDisplay::setWidth(pendingWidth_))
                    OPENAUTO_LOG(info) << "[nachmi-aa] size " << pendingWidth_ << ": not a size we serve";
                pendingWidth_ = 0;
            }
            waitForDevice();
        });
    }

    // Car off (our HMI's "quit"): end the session the Android Auto way, the head unit says ByeBye (USER_SELECTION);
    // the phone answers, drops back to its own UI and onAndroidAutoQuit stops the entity. Then idle: a phone still
    // plugged in must not reconnect while the car is off, so no waiting for one until "resume" (car on).
    void quit()
    {
        strand_.dispatch([this, self = shared_from_this()]() {
            OPENAUTO_LOG(info) << "[nachmi-aa] quit: " << (entity_ ? "ending the session" : "no session") << ", idle";
            idle_ = true;
            hub_->cancel();
            if (!entity_)
                return;
            entity_->sendByeBye();
            // a phone that no longer answers (unplugged, USB already down): stop the session ourselves
            bye_.expires_from_now(boost::posix_time::seconds(2));
            bye_.async_wait(strand_.wrap([this, self, entity = entity_](const boost::system::error_code &ec) {
                if (!ec && entity_ == entity) {
                    OPENAUTO_LOG(info) << "[nachmi-aa] quit: no ByeBye answer, stopping";
                    onAndroidAutoQuit();
                }
            }));
        });
    }

    // Our HMI's "size <width>" (design SettingsDisplay): the phone takes the picture size only at a session's start, so
    // a running session with another size is ended (as a restart of nachmi-aa, after which the phone came back by
    // itself within 10 s on the car, notes/openauto.md ownaa2) and the next one gets the new size.
    void setWidth(int w)
    {
        strand_.dispatch([this, self = shared_from_this(), w]() {
            if (w == VideoDisplay::width() && pendingWidth_ == 0)
                return;
            if (!entity_) {
                if (VideoDisplay::setWidth(w))
                    OPENAUTO_LOG(info) << "[nachmi-aa] size " << w;
                else
                    OPENAUTO_LOG(info) << "[nachmi-aa] size " << w << ": not a size we serve";
                return;
            }
            OPENAUTO_LOG(info) << "[nachmi-aa] size " << w << ": ending the session, the phone reconnects at it";
            pendingWidth_ = w;
            onAndroidAutoQuit();
        });
    }

    void resume()
    {
        strand_.dispatch([this, self = shared_from_this()]() {
            if (!idle_)
                return;
            OPENAUTO_LOG(info) << "[nachmi-aa] resume";
            idle_ = false;
            if (!entity_)  // else onAndroidAutoQuit waits for a phone once the old session has ended
                waitForDevice();
        });
    }

private:
    void onDevice(aasdk::usb::DeviceHandle handle)
    {
        if (entity_ || idle_)
            return;
        OPENAUTO_LOG(info) << "[nachmi-aa] phone in accessory mode, starting the session";
        auto again = handle;  // kept for a retry: the adapter can still be settling (LIBUSB_ERROR_NOT_FOUND, 2026-11-01)
        try {
            auto transport = std::make_shared<aasdk::transport::USBTransport>(
                io_, aasdk::usb::AOAPDevice::create(usb_, io_, std::move(handle)));
            auto cryptor = std::make_shared<aasdk::messenger::Cryptor>(std::make_shared<aasdk::transport::SSLWrapper>());
            cryptor->init();
            auto messenger = std::make_shared<aasdk::messenger::Messenger>(
                io_, std::make_shared<aasdk::messenger::MessageInStream>(io_, transport, cryptor),
                std::make_shared<aasdk::messenger::MessageOutStream>(io_, transport, cryptor));
            oa::service::ServiceList services;
            services.emplace_back(std::make_shared<oa::service::mediasink::MediaAudioService>(
                io_, messenger, std::make_shared<AlsaAudioOutput>("media", "plughw:imxesai,1", 2, 48000)));
            // Guidance (navigation voice): without this channel the phone sends no prompts at all (car 2026-11-01). The
            // earlier setup failure blamed on it was the missing microphone (notes/openauto.md, ownaa2). The vendor
            // played it on the 16 kHz S/PDIF port; our HMI routes SRC_AAP_GUIDANCE (40) to SINK_ALT_MIX (12).
            // shortcut: guidance and system sounds share hw:imxspdif,0; the second to start while the other plays
            // fails to open (logged). Mix them here if system sounds turn out to matter.
            services.emplace_back(std::make_shared<oa::service::mediasink::GuidanceAudioService>(
                io_, messenger, std::make_shared<AlsaAudioOutput>("guidance", "plughw:imxspdif,0", 1, 16000,
                                                                     "uint16:40 uint16:12")));
            services.emplace_back(std::make_shared<oa::service::mediasink::SystemAudioService>(
                io_, messenger, std::make_shared<AlsaAudioOutput>("system", "plughw:imxspdif,0", 1, 16000)));
            services.emplace_back(std::make_shared<oa::service::mediasource::MicrophoneMediaSourceService>(
                io_, messenger, std::make_shared<AlsaAudioInput>()));
            auto touch = input_;
            auto video = std::make_shared<oa::service::mediasink::VideoService>(
                io_, messenger, std::make_shared<VideoDisplay>(std::make_shared<FileVideoOutput>(videoPath_),
                                                               [touch](const oa::projection::TouchEvent &e) { touch->send(e); }));
            input_->video = video;
            services.emplace_back(video);
            services.emplace_back(std::make_shared<oa::service::sensor::SensorService>(io_, messenger));
            services.emplace_back(std::make_shared<oa::service::inputsource::InputSourceService>(io_, messenger, touch));
            services.emplace_back(std::make_shared<oa::service::bluetooth::BluetoothService>(
                io_, messenger, std::make_shared<CarBluetoothDevice>()));
            services.emplace_back(std::make_shared<MediaStatusService>(io_, messenger));  // now playing for our HMI
            if (cluster() == "on" || cluster() == "turns")
                services.emplace_back(std::make_shared<NavStatusService>(io_, messenger));  // turns for the cluster
            if (cluster() == "on" || cluster() == "map") {  // the phone's map for the cluster, in the part of the frame the cluster shows
                const ClusterLayout layout = ClusterLayout::fromEnvironment();
                services.emplace_back(std::make_shared<ClusterVideoService>(
                    io_, messenger, std::make_shared<ClusterPipe>(layout), layout));
                services.emplace_back(std::make_shared<ClusterInputService>(io_, messenger));
            }
            entity_ = std::make_shared<oa::service::AndroidAutoEntity>(
                io_, cryptor, transport, messenger, nullptr, std::move(services),
                std::make_shared<oa::service::Pinger>(io_, 5000));
            entity_->start(*this);
            retries_ = 0;
        } catch (const aasdk::error::Error &e) {
            OPENAUTO_LOG(error) << "[nachmi-aa] session start: " << e.what();
            entity_.reset();
            if (retries_++ < 3) {
                retry_.expires_from_now(boost::posix_time::seconds(1));
                retry_.async_wait(strand_.wrap([this, self = shared_from_this(), again](const boost::system::error_code &ec) {
                    if (!ec)
                        onDevice(again);
                }));
                return;
            }
            retries_ = 0;
            waitForDevice();
        }
    }

    boost::asio::io_service &io_;
    aasdk::usb::USBWrapper &usb_;
    boost::asio::io_service::strand strand_;
    aasdk::usb::IUSBHub::Pointer hub_;
    const char *videoPath_;
    std::shared_ptr<oa::service::AndroidAutoEntity> entity_;
    boost::asio::deadline_timer retry_{io_};
    boost::asio::deadline_timer bye_{io_};
    bool idle_ = false;  // after quit, until resume (strand_ only)
    int pendingWidth_ = 0;  // a size asked for during a session, set once it has ended (strand_ only)
    int retries_ = 0;
public:
    const std::shared_ptr<CarInput> input_ = std::make_shared<CarInput>();
};

// Steering-wheel keys from our HMI (WheelKeys -> OwnAndroidAuto::sendKey): one word per line on a FIFO. Opened
// read-write so it never reaches end-of-file when the HMI closes it.
static void readKeys(std::string path, std::shared_ptr<App> app)
{
    auto input = app->input_;
    if (mkfifo(path.c_str(), 0600) != 0 && errno != EEXIST) {
        OPENAUTO_LOG(error) << "[nachmi-aa] keys: cannot create " << path;
        return;
    }
    int fd = open(path.c_str(), O_RDWR);
    if (fd < 0) {
        OPENAUTO_LOG(error) << "[nachmi-aa] keys: cannot open " << path;
        return;
    }
    OPENAUTO_LOG(info) << "[nachmi-aa] keys: reading " << path;
    std::string line;
    char c;
    while (read(fd, &c, 1) == 1) {
        if (c != '\n') {
            if (line.size() < 32)
                line += c;
            continue;
        }
        if (line == "next") input->key(sink::KEYCODE_MEDIA_NEXT);
        else if (line == "previous") input->key(sink::KEYCODE_MEDIA_PREVIOUS);
        else if (line == "playpause") input->key(sink::KEYCODE_MEDIA_PLAY_PAUSE);
        else if (line == "call") input->key(sink::KEYCODE_CALL);
        else if (line == "voice") input->key(sink::KEYCODE_SEARCH);  // the steering wheel's assistant key: Google Assistant
        else if (line == "hide") input->projected(false);
        else if (line == "show") input->projected(true);
        else if (line == "quit") app->quit();
        else if (line == "resume") app->resume();
        else if (line.compare(0, 5, "size ") == 0) app->setWidth(std::atoi(line.c_str() + 5));
        else if (line.compare(0, 13, "cluster-view ") == 0) ClusterPipe::setView(std::atoi(line.c_str() + 13));
        else if (line.compare(0, 16, "cluster-picture ") == 0) ClusterPipe::setPicture(std::atoi(line.c_str() + 16));
        else OPENAUTO_LOG(info) << "[nachmi-aa] keys: unknown '" << line << "'";
        line.clear();
    }
    close(fd);
}

// NACHMI_AA_TEST=file.h264: plays the file through VideoDisplay at 30 fps, without a phone (tests on the car).
// A frame is everything up to and including a slice NAL (one slice per frame, as the phone and x264 send).
static int playTestFile(const char *path)
{
    std::ifstream in(path, std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    OPENAUTO_LOG(info) << "[nachmi-aa] test: " << path << ", " << d.size() << " bytes";
    VideoDisplay display(nullptr, [](const oa::projection::TouchEvent &e) {  // touch the screen to test it
        OPENAUTO_LOG(info) << "[nachmi-aa] test: touch action " << e.type << " index " << e.actionIndex << " at "
                           << e.pointers[e.actionIndex].x << "," << e.pointers[e.actionIndex].y;
    });
    display.init();
    size_t start = 0, frames = 0;
    for (size_t i = 0; i + 4 < d.size(); i++) {
        if (!(d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1))
            continue;
        int type = d[i + 3] & 0x1f;
        if (type != 1 && type != 5)
            continue;
        size_t end = i + 3;  // this slice runs to the next start code (or the end of the file)
        while (end + 3 < d.size() && !(d[end] == 0 && d[end + 1] == 0 && (d[end + 2] == 1 || (d[end + 2] == 0 && d[end + 3] == 1))))
            end++;
        if (end + 3 >= d.size())
            end = d.size();
        display.write(0, aasdk::common::DataConstBuffer(&d[start], end - start));
        frames++;
        start = end;
        i = end - 1;  // the loop steps onto the next start code
        std::this_thread::sleep_for(std::chrono::milliseconds(33));
    }
    OPENAUTO_LOG(info) << "[nachmi-aa] test: " << frames << " frames sent";
    std::this_thread::sleep_for(std::chrono::seconds(2));
    display.stop();
    return 0;
}

int main(int argc, char **argv)
{
    // the log is a file on the unit: flush every line so a session can be followed live over SSH
    setvbuf(stdout, nullptr, _IOLBF, 0);
    std::cout << std::unitbuf;
    // info by default: a running session logs about 300 KB/s at debug, the unit's /tmp (400 MB, RAM) fills in minutes
    bool debug = qgetenvDefault("NACHMI_AA_DEBUG") == "1";
    boost::log::core::get()->set_filter(boost::log::trivial::severity >= (debug ? boost::log::trivial::debug : boost::log::trivial::info));
    aasdk::common::ModernLogger::getInstance().setLevel(debug ? aasdk::common::LogLevel::DEBUG : aasdk::common::LogLevel::INFO);
    // the cluster's picture, started by ClusterPipe (before the files below: those are the session's)
    if (argc > 1 && std::strcmp(argv[1], "cluster") == 0)
        return runCluster();
    // a session that died with us left its song behind
    std::remove(MediaStatusService::path().c_str());
    std::remove((MediaStatusService::path() + "-art").c_str());
    bool mediaOk = MediaStatusService::format("playing", "a\nb", "c", "", 200, 3, 1)
                   == "state=playing\nsong=a b\nartist=c\nalbum=\nduration=200\nposition=3\nart=1\n";
    OPENAUTO_LOG(info) << "[nachmi-aa] media self-check " << (mediaOk ? "ok" : "FAILED");
    std::remove(NavStatusService::path().c_str());
    OPENAUTO_LOG(info) << "[nachmi-aa] navigation self-check " << (NavStatusService::selfCheck() ? "ok" : "FAILED");
    OPENAUTO_LOG(info) << "[nachmi-aa] cluster layout self-check " << (ClusterLayout::selfCheck() ? "ok" : "FAILED");
    OPENAUTO_LOG(info) << "[nachmi-aa] cluster pipe self-check " << (ClusterPipe::selfCheck() ? "ok" : "FAILED");
    const std::string minor = qgetenvDefault("NACHMI_AA_MINOR");
    aasdk::setProtocolMinor(minor == "6" || minor == "7" ? std::stoi(minor) : cluster() == "off" ? 6 : 7);
    OPENAUTO_LOG(info) << "[nachmi-aa] cluster: " << cluster() << ", protocol 1." << aasdk::protocolMinor();
    OPENAUTO_LOG(info) << "[nachmi-aa] audio catch-up self-check " << (LiveCatchUp::selfCheck() ? "ok" : "FAILED");
    OPENAUTO_LOG(info) << "[nachmi-aa] USB port rebind self-check " << (UsbHub::selfCheck() ? "ok" : "FAILED");
    OPENAUTO_LOG(info) << "[nachmi-aa] USB sysfs list self-check " << (UsbHub::sysfsSelfCheck() ? "ok" : "FAILED");
    bool sendOk = false;  // a message after the session's end is refused, not a segfault (car 2026-11-10; aasdk Cryptor)
    try {
        aasdk::messenger::Cryptor ended(std::make_shared<aasdk::transport::SSLWrapper>());
        aasdk::common::Data out;
        const aasdk::common::Data in(4);
        ended.encrypt(out, aasdk::common::DataConstBuffer(in));
    } catch (const aasdk::error::Error &) {
        sendOk = true;
    }
    OPENAUTO_LOG(info) << "[nachmi-aa] send-after-end self-check " << (sendOk ? "ok" : "FAILED");
    if (std::getenv("NACHMI_AA_TEST"))
        return playTestFile(std::getenv("NACHMI_AA_TEST"));
    std::signal(SIGPIPE, SIG_IGN);  // the cluster process gone: its pipe's write fails instead of killing us
    const char *video = std::getenv("NACHMI_AA_VIDEO") ? std::getenv("NACHMI_AA_VIDEO") : "";

    libusb_context *usbContext = nullptr;
    if (libusb_init(&usbContext) != 0) {
        OPENAUTO_LOG(error) << "[nachmi-aa] libusb_init failed";
        return 1;
    }
    boost::asio::io_service io;
    boost::asio::io_service::work work(io);
    std::vector<std::thread> threads;
    for (int i = 0; i < 2; i++)  // libusb events (the unit has 2 cores)
        threads.emplace_back([usbContext]() {
            for (;;) {
                timeval timeout{180, 0};
                libusb_handle_events_timeout_completed(usbContext, &timeout, nullptr);
            }
        });
    for (int i = 0; i < 4; i++)
        threads.emplace_back([&io]() { io.run(); });

    aasdk::usb::USBWrapper usb(usbContext);
    aasdk::usb::AccessoryModeQueryFactory queryFactory(usb, io);
    aasdk::usb::AccessoryModeQueryChainFactory chainFactory(usb, io, queryFactory);
    auto app = std::make_shared<App>(io, usb, std::make_shared<UsbHub>(usbContext, usb, io, chainFactory), video);
    app->waitForDevice();
    threads.emplace_back(readKeys, std::getenv("NACHMI_AA_KEYS") ? std::getenv("NACHMI_AA_KEYS") : "/tmp/nachmi-aa-keys", app);
    OPENAUTO_LOG(info) << "[nachmi-aa] started";
    for (auto &t : threads)
        t.join();
}
