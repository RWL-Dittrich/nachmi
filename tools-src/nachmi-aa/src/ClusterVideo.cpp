#include "ClusterVideo.h"
#include <aasdk/Channel/MediaSink/Video/VideoMediaSinkService.hpp>
#include <f1x/openauto/Common/Log.hpp>
#include <aap_protobuf/shared/MessageStatus.pb.h>
#include <cstdlib>
#include <sstream>

namespace sink = aap_protobuf::service::media::sink;

const char ClusterLayout::kSurfaceName[] = "NACHMI_AA_CLUSTER";

bool ClusterLayout::parse(const std::string &line, std::string *error)
{
    ClusterLayout l = *this;
    std::istringstream in(line);
    std::string word;
    while (in >> word) {
        const size_t eq = word.find('=');
        const std::string name = word.substr(0, eq), value = eq == std::string::npos ? "" : word.substr(eq + 1);
        char *end = nullptr;
        const long v = std::strtol(value.c_str(), &end, 10);
        if (value.empty() || *end) {
            *error = "not a number: " + word;
            return false;
        }
        struct { const char *name; int *field; long lo, hi; } fields[] = {
            { "height_margin", &l.heightMargin, 0, kHeight - 16 }, { "inset_top", &l.insetTop, 0, kHeight },
            { "inset_bottom", &l.insetBottom, 0, kHeight }, { "inset_left", &l.insetLeft, 0, kWidth / 2 },
            { "inset_right", &l.insetRight, 0, kWidth / 2 }, { "density", &l.density, 80, 400 }, { "theme", &l.theme, 0, 2 },
            { "full_width", &l.areaWidth[1], 16, kWidth }, { "full_height", &l.areaHeight[1], 16, kHeight },
            { "popup_width", &l.areaWidth[2], 16, kWidth }, { "popup_height", &l.areaHeight[2], 16, kHeight },
            { "window_width", &l.areaWidth[3], 16, kWidth }, { "window_height", &l.areaHeight[3], 16, kHeight },
        };
        bool known = false;
        for (auto &f : fields)
            if (name == f.name) {
                if (v < f.lo || v > f.hi) {
                    *error = word + " out of " + std::to_string(f.lo) + ".." + std::to_string(f.hi);
                    return false;
                }
                *f.field = int(v);
                known = true;
            }
        if (!known) {
            *error = "unknown word: " + word;
            return false;
        }
    }
    if (l.heightMargin % 2) {
        *error = "height_margin must be even";
        return false;
    }
    *this = l;
    return true;
}

std::string ClusterLayout::text() const
{
    return "height_margin=" + std::to_string(heightMargin) + " inset_top=" + std::to_string(insetTop)
           + " inset_bottom=" + std::to_string(insetBottom) + " inset_left=" + std::to_string(insetLeft)
           + " inset_right=" + std::to_string(insetRight) + " density=" + std::to_string(density)
           + " theme=" + std::to_string(theme) + " full_width=" + std::to_string(areaWidth[1])
           + " full_height=" + std::to_string(areaHeight[1]) + " popup_width=" + std::to_string(areaWidth[2])
           + " popup_height=" + std::to_string(areaHeight[2]) + " window_width=" + std::to_string(areaWidth[3])
           + " window_height=" + std::to_string(areaHeight[3]);
}

bool ClusterLayout::area(int view, Rect *src, Rect *dst) const
{
    if (view < 1 || view > 3)
        return false;
    const int w = areaWidth[view], h = areaHeight[view];
    *dst = Rect{ 0, kHeight - h, w, h };
    // the picture's middle in the view's shape: all of its height, or all of its width when the view is wider
    const int pw = kWidth, ph = pictureHeight();
    if (long(pw) * h > long(ph) * w) {
        const int cw = int(long(ph) * w / h) & ~1;
        *src = Rect{ (pw - cw) / 2, pictureTop(), cw, ph };
    } else {
        const int ch = int(long(pw) * h / w) & ~1;
        *src = Rect{ 0, pictureTop() + (ph - ch) / 2, pw, ch };
    }
    return true;
}

ClusterLayout ClusterLayout::fromEnvironment()
{
    ClusterLayout l;
    const char *e = std::getenv("NACHMI_AA_CLUSTER_UI");
    std::string error;
    if (e && !l.parse(e, &error))
        OPENAUTO_LOG(error) << "[nachmi-aa] cluster layout \"" << e << "\" refused (" << error << "), defaults kept";
    OPENAUTO_LOG(info) << "[nachmi-aa] cluster layout: " << l.text();
    return l;
}

bool ClusterLayout::selfCheck()
{
    ClusterLayout l;
    std::string error;
    bool ok = l.parse("density=150 theme=1", &error) && l.density == 150 && l.theme == 1 && l.insetLeft == 240;
    ok = ok && !l.parse("density=150 bogus=1", &error) && l.density == 150;  // refused whole
    ok = ok && !l.parse("theme=3", &error) && !l.parse("height_margin=5", &error) && !l.parse("density=", &error);
    ok = ok && ClusterLayout().pictureHeight() == 480 && ClusterLayout().pictureTop() == 0 && ClusterLayout().density == 180;
    ClusterLayout back;
    ok = ok && back.parse(l.text(), &error) && back.text() == l.text();
    // the full view is the picture 1:1; the window and the pop-up its middle in their shape, scaled
    ClusterLayout d;
    Rect src{}, dst{};
    ok = ok && d.area(1, &src, &dst) && src == Rect{ 0, 0, 800, 480 } && dst == Rect{ 0, 0, 800, 480 };
    ok = ok && d.area(3, &src, &dst) && src == Rect{ 63, 0, 674, 480 } && dst == Rect{ 0, 220, 366, 260 };
    ok = ok && d.area(2, &src, &dst) && src == Rect{ 108, 0, 584, 480 } && !d.area(0, &src, &dst);
    ok = ok && d.parse("window_width=800 window_height=200", &error) && d.area(3, &src, &dst)
         && src == Rect{ 0, 140, 800, 200 };
    ok = ok && graphicsMode(1) == 2 && graphicsMode(2) == 4 && graphicsMode(3) == 3 && graphicsMode(0) == 0;
    return ok;
}

// The base's VideoService trick: the channel gets a reference to strand_, which the base constructs right after.
ClusterVideoService::ClusterVideoService(boost::asio::io_service &io, aasdk::messenger::IMessenger::Pointer messenger,
                                         f1x::openauto::autoapp::projection::IVideoOutput::Pointer output,
                                         const ClusterLayout &layout)
    : VideoMediaSinkService(io,
                            std::make_shared<aasdk::channel::mediasink::video::VideoMediaSinkService>(
                                strand_, std::move(messenger), aasdk::messenger::ChannelId::MEDIA_SINK_VIDEO_CLUSTER),
                            std::move(output)),
      layout_(layout)
{
}

void ClusterVideoService::fillFeatures(aap_protobuf::service::control::message::ServiceDiscoveryResponse &response)
{
    VideoMediaSinkService::fillFeatures(response);
    auto *media = response.mutable_channels(response.channels_size() - 1)->mutable_media_sink_service();
    media->set_display_type(sink::message::DISPLAY_TYPE_CLUSTER);
    media->set_display_id(1);
    auto *config = media->mutable_video_configs(0);
    config->set_codec_resolution(sink::message::VIDEO_800x480);
    config->set_width_margin(0);
    config->set_height_margin(layout_.heightMargin);
    config->set_density(layout_.density);
    auto *ui = config->mutable_ui_config();
    // content and stable content insets alike: with the content insets alone Google Maps put its maneuver card at the
    // picture's left edge, under the cluster's own range gauge (car 2026-12-20)
    for (auto *insets : { ui->mutable_content_insets(), ui->mutable_stable_content_insets() }) {
        insets->set_top(layout_.insetTop);
        insets->set_bottom(layout_.insetBottom);
        insets->set_left(layout_.insetLeft);
        insets->set_right(layout_.insetRight);
    }
    ui->set_ui_theme(static_cast<aap_protobuf::service::media::shared::message::UiTheme>(layout_.theme));
    OPENAUTO_LOG(info) << "[nachmi-aa] cluster display offered: 800x480, " << layout_.text();
}

ClusterInputService::ClusterInputService(boost::asio::io_service &io, aasdk::messenger::IMessenger::Pointer messenger)
    : strand_(io),
      channel_(std::make_shared<aasdk::channel::inputsource::InputSourceService>(
          strand_, std::move(messenger), aasdk::messenger::ChannelId::INPUT_SOURCE_CLUSTER))
{
}

void ClusterInputService::start()
{
    strand_.dispatch([this, self = shared_from_this()]() { channel_->receive(shared_from_this()); });
}

void ClusterInputService::fillFeatures(aap_protobuf::service::control::message::ServiceDiscoveryResponse &response)
{
    auto *service = response.add_channels();
    service->set_id(static_cast<uint32_t>(channel_->getId()));
    auto *input = service->mutable_input_source_service();
    input->add_keycodes_supported(sink::message::KEYCODE_DPAD_CENTER);
    input->set_display_id(1);
}

void ClusterInputService::onChannelOpenRequest(const aap_protobuf::service::control::message::ChannelOpenRequest &)
{
    OPENAUTO_LOG(info) << "[nachmi-aa] cluster input channel open";
    aap_protobuf::service::control::message::ChannelOpenResponse response;
    response.set_status(aap_protobuf::shared::MessageStatus::STATUS_SUCCESS);
    auto promise = aasdk::channel::SendPromise::defer(strand_);
    promise->then([]() {}, std::bind(&ClusterInputService::onChannelError, shared_from_this(), std::placeholders::_1));
    channel_->sendChannelOpenResponse(response, std::move(promise));
    channel_->receive(shared_from_this());
}

void ClusterInputService::onKeyBindingRequest(const aap_protobuf::service::media::sink::message::KeyBindingRequest &request)
{
    OPENAUTO_LOG(info) << "[nachmi-aa] cluster input: key binding for " << request.keycodes_size() << " keys";
    aap_protobuf::service::media::sink::message::KeyBindingResponse response;
    response.set_status(aap_protobuf::shared::MessageStatus::STATUS_SUCCESS);
    auto promise = aasdk::channel::SendPromise::defer(strand_);
    promise->then([]() {}, std::bind(&ClusterInputService::onChannelError, shared_from_this(), std::placeholders::_1));
    channel_->sendKeyBindingResponse(response, std::move(promise));
    channel_->receive(shared_from_this());
}

void ClusterInputService::onChannelError(const aasdk::error::Error &e)
{
    if (e.getCode() != aasdk::error::ErrorCode::OPERATION_ABORTED)
        OPENAUTO_LOG(error) << "[nachmi-aa] cluster input: " << e.what();
}
