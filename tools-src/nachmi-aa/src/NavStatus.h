// The phone's turn-by-turn guidance, for our HMI (newhmi/src/projection/ClusterNav), which passes it on to the
// instrument cluster's own navigation widget. The phone sends it on the navigation status channel once the head unit
// offers that channel (type ENUM: maneuvers as numbers, no pictures). With protocol 1.6 the phone sends the old turn
// and distance events (the arrow, the road, the distance); with 1.7 (aasdk::setProtocolMinor) the navigation state
// (steps with lanes and cue) and the current position (distance to the step, distance and arrival time to the
// destination). Both end up in the same fields. Idea of 1.7 for lanes and arrival: nac_unchained feature 06
// (github.com/Omelnyk55/nac_unchained, author Omelnyk55); this code is our own.
// Written to NACHMI_AA_NAV (default /tmp/nachmi-aa-nav) on every change, replaced whole by a rename:
//   status=   none (no message yet) | active | inactive | rerouting | unavailable
//   maneuver= NavigationManeuver.NavigationType number (0 unknown, 7 turn left, 8 turn right, 30-35 roundabout, 39
//             destination...; the old events are mapped onto it)
//   exit=     roundabout exit number (0 = none)   angle= roundabout exit angle in degrees (0 = none)
//   road=     the road of the step   cue= the phone's instruction text (1.7)
//   distance= metres to the step (-1 = not known)   distance_text= as the phone shows it ("1.2")   unit= DistanceUnits
//   step_s=   seconds to the step (-1)
//   lanes=    lanes left to right, "|" between lanes; in a lane its shapes (NavigationLane Shape numbers) joined by
//             "+", a "*" after the shape to drive: "1|1*|1*+5" (empty: none)
//   dest_m=   metres to the destination (-1)   eta= arrival time as the phone words it   eta_s= seconds to arrival (-1)
//   seq=      counter of changes
// The file is removed when the session ends.
#pragma once
#include <aasdk/Channel/NavigationStatus/NavigationStatusService.hpp>
#include <f1x/openauto/autoapp/Service/IService.hpp>
#include <string>

struct NavFields {
    std::string status = "none";
    int maneuver = 0, exit = 0, angle = 0;
    std::string road, cue;
    int distance = -1;
    std::string distanceText;
    int unit = 0;
    long long stepSeconds = -1;
    std::string lanes;
    int destMeters = -1;
    std::string eta;
    long long etaSeconds = -1;

    std::string format(unsigned seq) const;  // the file's text
    std::string summary() const;             // one log line
    bool operator==(const NavFields &o) const { return format(0) == o.format(0); }
};

class NavStatusService : public aasdk::channel::navigationstatus::INavigationStatusServiceEventHandler,
                         public f1x::openauto::autoapp::service::IService,
                         public std::enable_shared_from_this<NavStatusService> {
public:
    NavStatusService(boost::asio::io_service &io, aasdk::messenger::IMessenger::Pointer messenger);
    void start() override;
    void stop() override;
    void pause() override {}
    void resume() override {}
    void fillFeatures(aap_protobuf::service::control::message::ServiceDiscoveryResponse &response) override;
    void onChannelOpenRequest(const aap_protobuf::service::control::message::ChannelOpenRequest &request) override;
    void onChannelError(const aasdk::error::Error &e) override;
    void onStatusUpdate(const aap_protobuf::service::navigationstatus::message::NavigationStatus &status) override;
    void onTurnEvent(const aap_protobuf::service::navigationstatus::message::NavigationNextTurnEvent &turn) override;
    void onDistanceEvent(const aap_protobuf::service::navigationstatus::message::NavigationNextTurnDistanceEvent &d) override;
    void onNavigationState(const aap_protobuf::service::navigationstatus::message::NavigationState &state) override;
    void onCurrentPosition(const aap_protobuf::service::navigationstatus::message::NavigationCurrentPosition &p) override;

    static std::string path();
    // The pure parts, for the self-check in main.cpp: an old turn event's maneuver, a 1.7 step's lanes
    static int maneuverOf(const aap_protobuf::service::navigationstatus::message::NavigationNextTurnEvent &turn);
    static std::string lanesOf(const aap_protobuf::service::navigationstatus::message::NavigationStep &step);
    static int metresOf(const aap_protobuf::service::navigationstatus::message::NavigationDistance &d);
    static bool selfCheck();

private:
    void changed();
    boost::asio::io_service::strand strand_;
    std::shared_ptr<aasdk::channel::navigationstatus::NavigationStatusService> channel_;
    NavFields now_, written_;
    unsigned seq_ = 0;
};
