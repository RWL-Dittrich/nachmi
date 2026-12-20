#include "MediaStatus.h"
#include <aap_protobuf/shared/MessageStatus.pb.h>
#include <cstdio>
#include <cstdlib>

using namespace aap_protobuf::service;

MediaStatusService::MediaStatusService(boost::asio::io_service &io, aasdk::messenger::IMessenger::Pointer messenger)
    : strand_(io),
      channel_(std::make_shared<aasdk::channel::mediaplaybackstatus::MediaPlaybackStatusService>(strand_, std::move(messenger)))
{
}

std::string MediaStatusService::path()
{
    const char *p = std::getenv("NACHMI_AA_MEDIA");
    return p ? p : "/tmp/nachmi-aa-media";
}

// one line per value: a line break inside a name would start a new key
static std::string oneLine(std::string s)
{
    for (char &c : s)
        if (c == '\n' || c == '\r')
            c = ' ';
    return s;
}

std::string MediaStatusService::format(const std::string &state, const std::string &song, const std::string &artist,
                                       const std::string &album, unsigned duration, unsigned position, unsigned art)
{
    return "state=" + state + "\nsong=" + oneLine(song) + "\nartist=" + oneLine(artist) + "\nalbum=" + oneLine(album)
           + "\nduration=" + std::to_string(duration) + "\nposition=" + std::to_string(position)
           + "\nart=" + std::to_string(art) + "\n";
}

void MediaStatusService::start()
{
    strand_.dispatch([this, self = shared_from_this()]() { channel_->receive(shared_from_this()); });
}

void MediaStatusService::stop()
{
    strand_.dispatch([this, self = shared_from_this()]() {
        std::remove(path().c_str());
        std::remove((path() + "-art").c_str());
        OPENAUTO_LOG(info) << "[nachmi-aa] media status: session over, " << path() << " removed";
    });
}

void MediaStatusService::fillFeatures(control::message::ServiceDiscoveryResponse &response)
{
    auto *service = response.add_channels();
    service->set_id(static_cast<uint32_t>(channel_->getId()));
    service->mutable_media_playback_service();  // an empty message: offering the channel is all it takes
}

void MediaStatusService::onChannelOpenRequest(const control::message::ChannelOpenRequest &)
{
    OPENAUTO_LOG(info) << "[nachmi-aa] media status channel open";
    control::message::ChannelOpenResponse response;
    response.set_status(aap_protobuf::shared::MessageStatus::STATUS_SUCCESS);
    auto promise = aasdk::channel::SendPromise::defer(strand_);
    promise->then([]() {}, std::bind(&MediaStatusService::onChannelError, shared_from_this(), std::placeholders::_1));
    channel_->sendChannelOpenResponse(response, std::move(promise));
    channel_->receive(shared_from_this());
}

void MediaStatusService::onChannelError(const aasdk::error::Error &e)
{
    OPENAUTO_LOG(error) << "[nachmi-aa] media status: " << e.what();
}

void MediaStatusService::onMetadataUpdate(const mediaplayback::message::MediaPlaybackMetadata &m)
{
    if (m.song() != song_ || m.artist() != artist_)
        OPENAUTO_LOG(info) << "[nachmi-aa] now playing: " << m.artist() << " - " << m.song();
    song_ = m.song();
    artist_ = m.artist();
    album_ = m.album();
    duration_ = m.duration_seconds();
    const std::string art = path() + "-art";
    if (m.album_art().empty()) {
        art_ = 0;
        std::remove(art.c_str());
    } else if (FILE *f = std::fopen((art + ".tmp").c_str(), "wb")) {
        bool ok = std::fwrite(m.album_art().data(), 1, m.album_art().size(), f) == m.album_art().size();
        ok = std::fclose(f) == 0 && ok && std::rename((art + ".tmp").c_str(), art.c_str()) == 0;
        art_ = ok ? art_ + 1 : 0;
    }
    write();
    channel_->receive(shared_from_this());
}

void MediaStatusService::onPlaybackUpdate(const mediaplayback::message::MediaPlaybackStatus &p)
{
    using S = mediaplayback::message::MediaPlaybackStatus;
    state_ = p.state() == S::PLAYING ? "playing" : p.state() == S::PAUSED ? "paused" : "stopped";
    position_ = p.playback_seconds();
    write();
    channel_->receive(shared_from_this());
}

void MediaStatusService::write()
{
    const std::string tmp = path() + ".tmp";
    const std::string text = format(state_, song_, artist_, album_, duration_, position_, art_);
    FILE *f = std::fopen(tmp.c_str(), "w");
    bool ok = f && std::fwrite(text.data(), 1, text.size(), f) == text.size();
    ok = f && std::fclose(f) == 0 && ok && std::rename(tmp.c_str(), path().c_str()) == 0;
    if (!ok)
        OPENAUTO_LOG(error) << "[nachmi-aa] media status: cannot write " << path();
}
