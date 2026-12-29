# ADR-0022: Show the phone's navigation on the instrument cluster from nachmi-aa, without the vendor navigation

- **Status:** Proposed (built 2026-12-20; in the car: map seen 2026-12-20, turns 2026-12-21)
- **Date:** 2026-12-20
- **Area:** backend
- **Related:** ADR-0003 (navigation out of scope, navapp off under our HMI), ADR-0009 / ADR-0020 (car writes),
  ADR-0011 (Android Auto driven by our HMI), ADR-0017 (boot drop-ins), `notes/cluster-display.md`,
  `notes/cluster-navexport.md`. Idea: nac_unchained feature 06 "AA Proxy Cluster Map"
  (github.com/Omelnyk55/nac_unchained, by Omelnyk55); none of its code is used (its licence is PolyForm Noncommercial).

## Context

The e-208's instrument cluster can show a navigation map (full view, a pop-up, or a window in the right dial) and the
next maneuver in its own navigation widget. With the vendor HMI both come from the vendor navigation: GenKit draws
the map on `/dev/fb2` as the vendor window manager's "NAV" client, and navapp sends the maneuver as CAN frames
through the Sensor Framework (`libAfwNavExport`). Our HMI does not run navapp (ADR-0003), and the owner does not want
it back (2026-12-20). Android Auto can give both: a phone offered a cluster display (`DISPLAY_TYPE_CLUSTER`) draws a
second, cluster-only map, and the navigation status channel carries the maneuvers as numbers.

## Decision

nachmi-aa offers the phone both, and our own code puts them on the cluster.

- **Turns:** nachmi-aa offers the navigation status channel (type ENUM) and asks for protocol 1.7, so the phone also
  sends lanes and the arrival time. It writes the guidance to `/tmp/nachmi-aa-nav`; our HMI (`ClusterNav`) reads it
  and sends the cluster widget's messages itself, as navapp's export library would: each message is a list of Sensor
  Framework signals sent with `setSignals` over our existing peer connection (the daemon packs the CAN frames).
  Which families the cluster listens to is in the car's coding, not read yet, so all are sent (0x169 InfoNav,
  0x229 Zoom and street, 0x3A1 Rosace, 0x0A9 Nav2); `conf/cluster-nav` picks. On every change, and all again once a
  second while guidance runs. Only while the car writes name 91 (in the HMI's default list, ADR-0020) or are `all`.
- **Map:** nachmi-aa offers a second video channel, a cluster display of 800x480, shown whole in the
  cluster's full view (car 2026-12-20: nac_unchained's 354 rows left a black bar), with an input source of its own (display 1, DPAD_CENTER): without that input the phone
  dropped the session right after our service list (car 2026-12-20). Its H.264 goes through a pipe to a second process (`nachmi-aa cluster`), which decodes
  it on the VPU and draws it on `/dev/fb2` as the window manager's "NAV" client, through the unit's own
  `libWindowManagerLib.so` (opened at run time). The cluster says which view it shows (signal 774); our HMI reads it
  and passes it on (`cluster-view <n>`), and the cluster process sets the window manager's graphics mode for it and
  draws the picture into that view.
- **GenKit** is skipped at our boot like the vendor HMI's units (`vendor-units.sh`): it would hold the "NAV" place.
- **Switches:** `conf/aa-cluster` (`on` default, `map` = the map only, `turns`, `off` = as before: protocol 1.6,
  nothing offered),
  `conf/aa-cluster-ui` (the layout words, `ClusterVideo.h`) and `conf/cluster-nav` (the message families), also as
  files in `nachmi/` on the stick.

## Alternatives considered

- **Load a library into navapp** (nac_unchained's way): keeps navapp, which the owner does not want; and its code is
  not ours to use.
- **The cluster map as a Wayland surface:** the compositor has one output, the centre screen; the cluster's picture
  is the fb2 plane only.
- **Draw on fb2 directly** (Vivante fbdev EGL and the mode ioctl `0xff50` ourselves): no "rendering allowed"
  arbitration with the rear camera and a returning navapp. Kept as the fallback if the window manager refuses us.
- **The cluster's picture in the main nachmi-aa process:** a second EGL platform and a vendor library beside the
  phone's main picture; a crash there would end the whole session.

## Consequences

- The phone's map and maneuvers on the cluster with Android Auto, without the vendor navigation.
- Untested in the car: whether the phone sends a cluster stream to us, whether the cluster offers its map views when
  nobody sends navapp's status frames (we send ETAT_NAV ourselves while guided), what 774 reads under our HMI, the
  views' real sizes (the defaults are nac_unchained's), which message families this car's cluster takes, and what it
  draws for the roundabout spokes (a guess from the exit angle) and the lane values (left at the vendor's start value).
- Protocol 1.7 for every session while `aa-cluster` is not `off`: the phone may behave differently in other ways.
- The VPU's contiguous memory (~34 MB) holds both only with less for the main picture (car 2026-12-20: the cluster's
  decoder found none left, "Physical memory allocation error"). Owner's choice over a software decoder: the main
  picture keeps 6 frame buffers instead of 7 (21.9 + 6.8 MB) and queues one frame less for drawing; the cluster's
  decoder is sized for 800x480 (libimxvpuapi `imx_vpu_dec_set_max_frame_size`: 1.77 MB stream buffer, 5 frame buffers,
  ~5.1 MB), decodes and draws on one thread, and opens only once the main picture has its frame buffers, so the main
  picture never goes without. Whether ~5.1 MB is left is not measured: tight.
- The cluster process runs at nice 10 (`runCluster`), behind nachmi-aa (nice -10) and the rest: car 2026-12-21, in the
  first minutes after boot (load 6.7), both pictures came at ~4 fps and the phone dropped the session ("Ping timer
  exceeded"). When behind, the cluster drops frames (`ClusterPipe::send`'s 120-frame limit), not the session.
  Untested in the car.
- CarPlay's cluster map is not part of this.

## Where to look

- `tools-src/nachmi-aa/src/NavStatus.*` (turns), `ClusterVideo.*` (the cluster display offered), `ClusterPipe.*`
  (the cluster process), `VideoDisplay.cpp` (`ClusterSurface`: the window manager client).
- `aasdk/` (fork): `NavigationStatusService` (1.7 messages), `Version.cpp` (`setProtocolMinor`), `ChannelId`.
- `newhmi/src/projection/ClusterNav.*` (reads the turns, sends), `NavExport.*` (the messages and the vendor's
  encoders), `OwnAndroidAuto` (`setClusterView`), `main.cpp`; `newhmi/test/clusternav-check.sh`.
- `bootstart/vendor-units.sh` (GenKit), `bootstart/run.sh` and `scripts/unit/nachmi.cmd` (the switches).
