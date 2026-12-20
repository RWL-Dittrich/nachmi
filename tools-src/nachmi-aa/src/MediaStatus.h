// What the phone plays, for our HMI's now playing (newhmi/src/projection/OwnAndroidAuto). The phone sends it on the
// media playback status channel once the head unit offers that channel: the song (title, artist, album, cover,
// duration) when it changes, the state and position about once a second.
// Written to NACHMI_AA_MEDIA (default /tmp/nachmi-aa-media), replaced whole by a rename so the HMI never reads half a
// file:
//   state=playing|paused|stopped  song=  artist=  album=  duration= (s)  position= (s)  art= (counter, 0 = no cover)
// one per line; the cover's bytes (as the phone sends them, PNG or JPEG) go to <file>-art. Both are removed when the
// session ends.
#pragma once
#include <aasdk/Channel/MediaPlaybackStatus/MediaPlaybackStatusService.hpp>
#include <f1x/openauto/autoapp/Service/IService.hpp>
#include <string>

class MediaStatusService : public aasdk::channel::mediaplaybackstatus::IMediaPlaybackStatusServiceEventHandler,
                           public f1x::openauto::autoapp::service::IService,
                           public std::enable_shared_from_this<MediaStatusService> {
public:
    MediaStatusService(boost::asio::io_service &io, aasdk::messenger::IMessenger::Pointer messenger);
    void start() override;
    void stop() override;
    void pause() override {}
    void resume() override {}
    void fillFeatures(aap_protobuf::service::control::message::ServiceDiscoveryResponse &response) override;
    void onChannelOpenRequest(const aap_protobuf::service::control::message::ChannelOpenRequest &request) override;
    void onChannelError(const aasdk::error::Error &e) override;
    void onMetadataUpdate(const aap_protobuf::service::mediaplayback::message::MediaPlaybackMetadata &metadata) override;
    void onPlaybackUpdate(const aap_protobuf::service::mediaplayback::message::MediaPlaybackStatus &playback) override;

    // The file's text (pure; for the self-check in main.cpp)
    static std::string format(const std::string &state, const std::string &song, const std::string &artist,
                              const std::string &album, unsigned duration, unsigned position, unsigned art);
    static std::string path();

private:
    void write();
    boost::asio::io_service::strand strand_;
    std::shared_ptr<aasdk::channel::mediaplaybackstatus::MediaPlaybackStatusService> channel_;
    std::string state_ = "stopped", song_, artist_, album_;
    unsigned duration_ = 0, position_ = 0, art_ = 0;
};
