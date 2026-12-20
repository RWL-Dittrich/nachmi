// The vendor compositor's IVI protocols (wl_ivi, wl_ivi_shell, wl_ivi_animation_group), defined here as
// wayland-scanner would, so no binary links the vendor's libwayland-ivi-client.so.0 / libwayland-ivi-shell-client.so.1.
// Names, versions and message signatures as those libraries define them (all version 1); the compositor sees only
// the wire messages, which these describe. Include in ONE file per binary, after its own `struct wl_interface`
// (libwayland-client 1.x layout) inside extern "C". The requests nobody sends here (snapshots, observe) keep their
// signatures but carry no object types: sending one needs its interface added first.
#pragma once

extern "C" {
struct wl_message {
    const char *name;
    const char *signature;
    const struct wl_interface **types;
};
extern const struct wl_interface wl_surface_interface;
extern const struct wl_interface wl_seat_interface;
extern const struct wl_interface wl_output_interface;
extern const struct wl_interface wl_ivi_interface;
extern const struct wl_interface wl_ivi_shell_interface;
extern const struct wl_interface wl_ivi_animation_group_interface;
}

static const struct wl_interface *wl_ivi_types[] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,           // 0: plain arguments (up to 12)
    &wl_surface_interface, 0,                     // 12: register_surface
    &wl_ivi_animation_group_interface,            // 14: create_animation_group
    &wl_seat_interface, 0,                        // 15: set_keyboard_focus
    &wl_output_interface,                         // 17: output_snapshot (new_id type not given, see above)
};

static const struct wl_message wl_ivi_requests[] = {
    {"register_surface", "os", wl_ivi_types + 12},
};
static const struct wl_message wl_ivi_shell_requests[] = {
    {"create_animation_group", "n", wl_ivi_types + 14},
    {"set_keyboard_focus", "o?s", wl_ivi_types + 15},
    {"surface_snapshot", "ns", wl_ivi_types + 0},
    {"observe", "nsu", wl_ivi_types + 0},
    {"output_snapshot", "no", wl_ivi_types + 16},
};
static const struct wl_message wl_ivi_shell_events[] = {
    {"surface_registered", "s", wl_ivi_types + 0},
    {"surface_deregistered", "s", wl_ivi_types + 0},
};
static const struct wl_message wl_ivi_animation_group_requests[] = {
    {"start", "", wl_ivi_types + 0},
    {"stop", "", wl_ivi_types + 0},
    {"finish", "", wl_ivi_types + 0},
    {"destroy", "", wl_ivi_types + 0},
    {"add_trigger", "u", wl_ivi_types + 0},
    {"animate_scalar", "suuufuu", wl_ivi_types + 0},
    {"animate_cubicbezier2d", "suuuffffffuu", wl_ivi_types + 0},
};
static const struct wl_message wl_ivi_animation_group_events[] = {
    {"trigger", "uu", wl_ivi_types + 0},
    {"error", "usus", wl_ivi_types + 0},
};

extern "C" {
const struct wl_interface wl_ivi_interface = {"wl_ivi", 1, 1, wl_ivi_requests, 0, 0};
const struct wl_interface wl_ivi_shell_interface = {"wl_ivi_shell", 1, 5, wl_ivi_shell_requests, 2, wl_ivi_shell_events};
const struct wl_interface wl_ivi_animation_group_interface = {"wl_ivi_animation_group", 1, 7,
                                                              wl_ivi_animation_group_requests, 2,
                                                              wl_ivi_animation_group_events};
}
