#include "NavStatus.h"
#include <aap_protobuf/shared/MessageStatus.pb.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace aap_protobuf::service;
namespace nav = aap_protobuf::service::navigationstatus::message;

NavStatusService::NavStatusService(boost::asio::io_service &io, aasdk::messenger::IMessenger::Pointer messenger)
    : strand_(io),
      channel_(std::make_shared<aasdk::channel::navigationstatus::NavigationStatusService>(strand_, std::move(messenger)))
{
}

std::string NavStatusService::path()
{
    const char *p = std::getenv("NACHMI_AA_NAV");
    return p ? p : "/tmp/nachmi-aa-nav";
}

// one line per value: a line break inside a name would start a new key
static std::string oneLine(std::string s)
{
    for (char &c : s)
        if (c == '\n' || c == '\r')
            c = ' ';
    return s;
}

std::string NavFields::format(unsigned seq) const
{
    return "status=" + status + "\nmaneuver=" + std::to_string(maneuver) + "\nexit=" + std::to_string(exit)
           + "\nangle=" + std::to_string(angle) + "\nroad=" + oneLine(road) + "\ncue=" + oneLine(cue)
           + "\ndistance=" + std::to_string(distance) + "\ndistance_text=" + oneLine(distanceText)
           + "\nunit=" + std::to_string(unit) + "\nstep_s=" + std::to_string(stepSeconds) + "\nlanes=" + lanes
           + "\ndest_m=" + std::to_string(destMeters) + "\neta=" + oneLine(eta)
           + "\neta_s=" + std::to_string(etaSeconds) + "\nseq=" + std::to_string(seq) + "\n";
}

std::string NavFields::summary() const
{
    std::string s = status;
    if (status != "active")
        return s;
    const auto *type = nav::NavigationManeuver::NavigationType_descriptor()->FindValueByNumber(maneuver);
    s += " " + (type ? type->name() : std::to_string(maneuver));
    if (exit)
        s += " exit " + std::to_string(exit);
    if (angle)
        s += " angle " + std::to_string(angle);
    s += " in " + std::to_string(distance) + " m (" + distanceText + " unit " + std::to_string(unit) + ", "
         + std::to_string(stepSeconds) + " s)";
    if (!road.empty())
        s += " onto \"" + road + "\"";
    if (!cue.empty())
        s += " cue \"" + cue + "\"";
    if (!lanes.empty())
        s += " lanes " + lanes;
    if (destMeters >= 0 || !eta.empty())
        s += ", destination " + std::to_string(destMeters) + " m, arrival " + eta + " (" + std::to_string(etaSeconds) + " s)";
    return s;
}

void NavStatusService::start()
{
    strand_.dispatch([this, self = shared_from_this()]() { channel_->receive(shared_from_this()); });
}

void NavStatusService::stop()
{
    strand_.dispatch([this, self = shared_from_this()]() {
        std::remove(path().c_str());
        OPENAUTO_LOG(info) << "[nachmi-aa] navigation: session over, " << path() << " removed";
    });
}

// Type ENUM: the maneuvers as numbers (the cluster draws its own arrows); IMAGE would be the phone's PNG arrows.
void NavStatusService::fillFeatures(control::message::ServiceDiscoveryResponse &response)
{
    auto *service = response.add_channels();
    service->set_id(static_cast<uint32_t>(channel_->getId()));
    auto *n = service->mutable_navigation_status_service();
    n->set_minimum_interval_ms(500);  // shortcut: a guess (the vendor daemon's value is in its config, not read)
    n->set_type(navigationstatus::NavigationStatusService::ENUM);
}

void NavStatusService::onChannelOpenRequest(const control::message::ChannelOpenRequest &)
{
    OPENAUTO_LOG(info) << "[nachmi-aa] navigation status channel open";
    control::message::ChannelOpenResponse response;
    response.set_status(aap_protobuf::shared::MessageStatus::STATUS_SUCCESS);
    auto promise = aasdk::channel::SendPromise::defer(strand_);
    promise->then([]() {}, std::bind(&NavStatusService::onChannelError, shared_from_this(), std::placeholders::_1));
    channel_->sendChannelOpenResponse(response, std::move(promise));
    changed();  // status=none: the HMI knows the channel is there
    channel_->receive(shared_from_this());
}

void NavStatusService::onChannelError(const aasdk::error::Error &e)
{
    OPENAUTO_LOG(error) << "[nachmi-aa] navigation status: " << e.what();
}

void NavStatusService::onStatusUpdate(const nav::NavigationStatus &s)
{
    using S = nav::NavigationStatus;
    now_.status = s.status() == S::ACTIVE ? "active" : s.status() == S::INACTIVE ? "inactive"
                  : s.status() == S::REROUTING ? "rerouting" : "unavailable";
    if (s.status() == S::INACTIVE || s.status() == S::UNAVAILABLE)
        now_ = NavFields{ now_.status };  // guidance over: no old arrow left behind
    changed();
    channel_->receive(shared_from_this());
}

// The old event's kind and side onto the 1.7 maneuver numbers. Roundabouts: the side is taken as the way round,
// LEFT = clockwise (driving on the left). shortcut: a guess from the names, not seen from a phone yet.
int NavStatusService::maneuverOf(const nav::NavigationNextTurnEvent &t)
{
    using E = nav::NavigationNextTurnEvent;
    using M = nav::NavigationManeuver;
    const bool left = t.has_turn_side() && t.turn_side() == E::LEFT;
    const bool right = t.has_turn_side() && t.turn_side() == E::RIGHT;
    auto side = [&](int l, int r, int none) { return left ? l : right ? r : none; };
    switch (t.event()) {
    case E::DEPART: return M::DEPART;
    case E::NAME_CHANGE: return M::NAME_CHANGE;
    case E::SLIGHT_TURN: return side(M::TURN_SLIGHT_LEFT, M::TURN_SLIGHT_RIGHT, M::STRAIGHT);
    case E::TURN: return side(M::TURN_NORMAL_LEFT, M::TURN_NORMAL_RIGHT, M::UNKNOWN);
    case E::SHARP_TURN: return side(M::TURN_SHARP_LEFT, M::TURN_SHARP_RIGHT, M::UNKNOWN);
    case E::U_TURN: return side(M::U_TURN_LEFT, M::U_TURN_RIGHT, M::U_TURN_LEFT);
    case E::ON_RAMP: return side(M::ON_RAMP_NORMAL_LEFT, M::ON_RAMP_NORMAL_RIGHT, M::UNKNOWN);
    case E::OFF_RAMP: return side(M::OFF_RAMP_NORMAL_LEFT, M::OFF_RAMP_NORMAL_RIGHT, M::UNKNOWN);
    case E::FORK: return side(M::FORK_LEFT, M::FORK_RIGHT, M::UNKNOWN);
    case E::MERGE: return side(M::MERGE_LEFT, M::MERGE_RIGHT, M::MERGE_SIDE_UNSPECIFIED);
    case E::ROUNDABOUT_ENTER: return M::ROUNDABOUT_ENTER;
    case E::ROUNDABOUT_EXIT: return M::ROUNDABOUT_EXIT;
    case E::ROUNDABOUT_ENTER_AND_EXIT:
        if (left)
            return t.has_turn_angle() ? M::ROUNDABOUT_ENTER_AND_EXIT_CW_WITH_ANGLE : M::ROUNDABOUT_ENTER_AND_EXIT_CW;
        return t.has_turn_angle() ? M::ROUNDABOUT_ENTER_AND_EXIT_CCW_WITH_ANGLE : M::ROUNDABOUT_ENTER_AND_EXIT_CCW;
    case E::STRAIGHT: return M::STRAIGHT;
    case E::FERRY_BOAT: return M::FERRY_BOAT;
    case E::FERRY_TRAIN: return M::FERRY_TRAIN;
    case E::DESTINATION: return side(M::DESTINATION_LEFT, M::DESTINATION_RIGHT, M::DESTINATION);
    default: return M::UNKNOWN;
    }
}

void NavStatusService::onTurnEvent(const nav::NavigationNextTurnEvent &t)
{
    now_.maneuver = maneuverOf(t);
    now_.road = t.road();
    now_.exit = t.has_turn_number() ? t.turn_number() : 0;
    now_.angle = t.has_turn_angle() ? t.turn_angle() : 0;
    if (now_.status == "none")
        now_.status = "active";  // a phone that sends turns without a status first
    changed();
    channel_->receive(shared_from_this());
}

// "1500" e3 -> "1.5", "200000" -> "200"
static std::string fromE3(int e3)
{
    char buf[24];
    if (e3 % 1000 == 0)
        std::snprintf(buf, sizeof buf, "%d", e3 / 1000);
    else
        std::snprintf(buf, sizeof buf, "%.1f", e3 / 1000.0);
    return buf;
}

void NavStatusService::onDistanceEvent(const nav::NavigationNextTurnDistanceEvent &d)
{
    now_.distance = d.distance_meters();
    now_.stepSeconds = d.time_to_turn_seconds();
    now_.distanceText = d.has_display_distance_e3() ? fromE3(d.display_distance_e3()) : "";
    now_.unit = d.has_display_distance_unit() ? d.display_distance_unit() : 0;
    changed();
    channel_->receive(shared_from_this());
}

std::string NavStatusService::lanesOf(const nav::NavigationStep &step)
{
    std::string out;
    for (const auto &lane : step.lanes()) {
        if (!out.empty())
            out += "|";
        bool first = true;
        for (const auto &d : lane.lane_directions()) {
            out += (first ? "" : "+") + std::to_string(d.shape()) + (d.is_highlighted() ? "*" : "");
            first = false;
        }
    }
    return out;
}

// The first step is the next maneuver.
void NavStatusService::onNavigationState(const nav::NavigationState &s)
{
    if (s.steps_size() > 0) {
        const auto &step = s.steps(0);
        now_.maneuver = step.maneuver().type();
        now_.exit = step.maneuver().roundabout_exit_number();
        now_.angle = step.maneuver().roundabout_exit_angle();
        now_.road = step.road().name();
        now_.cue = step.cue().alternate_text_size() ? step.cue().alternate_text(0) : "";
        now_.lanes = lanesOf(step);
    }
    if (now_.status == "none")
        now_.status = "active";
    changed();
    channel_->receive(shared_from_this());
}

// Metres from the distance as the phone shows it, when it sends no metres (car 2026-12-20, a depart step: "0", unit
// METERS, no metres); -1 when that is not a number either
int NavStatusService::metresOf(const nav::NavigationDistance &d)
{
    if (d.has_meters())
        return d.meters();
    char *end = nullptr;
    const double v = std::strtod(d.display_value().c_str(), &end);
    if (d.display_value().empty() || *end)
        return -1;
    using D = nav::NavigationDistance;
    switch (d.display_units()) {
    case D::METERS: return int(v + 0.5);
    case D::KILOMETERS: case D::KILOMETERS_P1: return int(v * 1000 + 0.5);
    case D::MILES: case D::MILES_P1: return int(v * 1609.344 + 0.5);
    case D::FEET: return int(v * 0.3048 + 0.5);
    case D::YARDS: return int(v * 0.9144 + 0.5);
    default: return -1;
    }
}

void NavStatusService::onCurrentPosition(const nav::NavigationCurrentPosition &p)
{
    if (p.has_step_distance()) {
        const auto &d = p.step_distance();
        now_.distance = metresOf(d.distance());
        now_.distanceText = d.distance().display_value();
        now_.unit = d.distance().display_units();
        now_.stepSeconds = d.has_time_to_step_seconds() ? d.time_to_step_seconds() : -1;
    }
    if (p.destination_distances_size() > 0) {
        const auto &d = p.destination_distances(0);
        now_.destMeters = metresOf(d.distance());
        now_.eta = d.estimated_time_at_arrival();
        now_.etaSeconds = d.has_time_to_arrival_seconds() ? d.time_to_arrival_seconds() : -1;
    }
    changed();
    channel_->receive(shared_from_this());
}

// Writes the file on every change; logs a change of anything but the counting distances at once, those at most
// every 10 s (the phone sends them about once a second).
void NavStatusService::changed()
{
    if (seq_ > 0 && now_ == written_)
        return;
    NavFields still = now_, before = written_;
    for (NavFields *f : { &still, &before }) {
        f->distance = f->destMeters = -1;
        f->stepSeconds = f->etaSeconds = -1;
        f->distanceText = f->eta = "";
    }
    static auto lastLog = std::chrono::steady_clock::time_point();
    const auto t = std::chrono::steady_clock::now();
    if (!(still == before) || t - lastLog > std::chrono::seconds(10)) {
        OPENAUTO_LOG(info) << "[nachmi-aa] navigation: " << now_.summary();
        lastLog = t;
    }
    written_ = now_;
    const std::string tmp = path() + ".tmp", text = now_.format(++seq_);
    FILE *f = std::fopen(tmp.c_str(), "w");
    bool ok = f && std::fwrite(text.data(), 1, text.size(), f) == text.size();
    ok = f && std::fclose(f) == 0 && ok && std::rename(tmp.c_str(), path().c_str()) == 0;
    if (!ok)
        OPENAUTO_LOG(error) << "[nachmi-aa] navigation: cannot write " << path();
}

bool NavStatusService::selfCheck()
{
    using E = nav::NavigationNextTurnEvent;
    using M = nav::NavigationManeuver;
    E t;
    t.set_road("A");
    t.set_event(E::TURN);
    t.set_turn_side(E::LEFT);
    bool ok = maneuverOf(t) == M::TURN_NORMAL_LEFT;
    t.set_event(E::ROUNDABOUT_ENTER_AND_EXIT);
    t.set_turn_side(E::RIGHT);
    t.set_turn_angle(90);
    ok = ok && maneuverOf(t) == M::ROUNDABOUT_ENTER_AND_EXIT_CCW_WITH_ANGLE;
    nav::NavigationStep step;
    auto *lane = step.add_lanes();
    lane->add_lane_directions()->set_shape(nav::NavigationLane::LaneDirection::STRAIGHT);
    lane = step.add_lanes();
    auto *d = lane->add_lane_directions();
    d->set_shape(nav::NavigationLane::LaneDirection::STRAIGHT);
    d->set_is_highlighted(true);
    lane->add_lane_directions()->set_shape(nav::NavigationLane::LaneDirection::NORMAL_RIGHT);
    ok = ok && lanesOf(step) == "1|1*+5";
    ok = ok && fromE3(1500) == "1.5" && fromE3(200000) == "200";
    nav::NavigationDistance dist;
    dist.set_display_value("0");
    dist.set_display_units(nav::NavigationDistance::METERS);
    ok = ok && metresOf(dist) == 0;
    dist.set_display_value("1.2");
    dist.set_display_units(nav::NavigationDistance::KILOMETERS_P1);
    ok = ok && metresOf(dist) == 1200;
    dist.set_display_value("");
    ok = ok && metresOf(dist) == -1;
    dist.set_meters(450);
    ok = ok && metresOf(dist) == 450;
    NavFields f;
    f.status = "active";
    f.road = "x\ny";
    ok = ok && f.format(3).find("road=x y\n") != std::string::npos && f.format(3).find("seq=3\n") != std::string::npos;
    return ok;
}
