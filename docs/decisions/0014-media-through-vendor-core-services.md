# ADR-0014: Media player on the car's own radio and media services, with our own clients

- **Status:** Proposed
- **Date:** 2026-10-31
- **Area:** frontend
- **Related:** ADR-0004, ADR-0007, ADR-0011, ADR-0012; `notes/radio-stack.md`, `notes/media-stack.md`, design system
  MediaScreen / MediaStations / MediaUsb

## Context

The owner wants radio (FM, DAB with station search and favourites, AM), USB and Bluetooth music, and a source switch
that includes Android Auto and CarPlay. Our HMI stops the vendor `ovip-sys-*` apps (RadioApp, MediaApp), but the
tuner, station lists and presets live in the radio core `brsCore`, and playback, indexing and Bluetooth AVRCP in the
media service `mms`. Both are core services that keep running next to our HMI (car log aatest6: DAB kept playing
after RadioApp was stopped). The vendor's QML module `RadioApi` is only a facade that RadioApp fills, so importing it
alone does nothing.

## Decision

Keep `brsCore` and `mms`; our HMI talks to them with its own small clients in `newhmi/src/media/`:

- `RadioTuner` sends brsCore's binary commands and decodes its messages (`RadioProtocol`, self-tested with bytes
  recorded on the car). Presets stay in brsCore, so the vendor HMI shows the same favourites.
- `MediaPlayer` drives mms over D-Bus and reads the stick's library read-only from mms's own SQLite database. It
  serves the audio source the vendor media app used to serve (`IAudioSource.media`, as `AapAudio` does for Android
  Auto), because the router waits for that source's ack before USB or Bluetooth is audible.
- `AudioRoute` follows and switches the main source on sink 1 (AudioManager `Connect`). The car's AudioSystemAdapter
  remembers the last source, so we store nothing.

Radio commands are not gated like car orders (ADR-0009): they go to the infotainment's own tuner, not to the CAN bus.

## Alternatives considered

- **Load the vendor `RadioApi` QML module:** a facade without a backend outside RadioApp; it would never change.
- **Keep RadioApp / MediaApp running for their logic:** their windows cover ours, as the climate app's did (ADR-0008).
- **Our own tuner or media stack:** the tuner hardware and the Cinemo player are only reachable through these
  services; re-implementing them is out of scope (ADR-0007).

## Consequences

- Little business logic of our own: lists, presets, indexing and playback stay in the car's services.
- Several values are decoded from vendor code, not yet from recordings (marked `shortcut:` in the code); the
  recording run 2026-10-31 (`notes/radio-recording.md`) confirms or corrects them.
- What the vendor apps did besides the UI that we now do: the steering-wheel keys (we read `/dev/vuc_key`, which the
  stopped HMI master read), pause through the router (system property 12), the audio source for USB/Bluetooth.
- Not done: AM power-supply noise control, traffic announcements, the station name on the instrument cluster.
- Bluetooth pairing stays with the vendor app (not running while ours runs).

## Where to look

`newhmi/src/media/`, `newhmi/qml/modules/Media.qml`, `newhmi/test/media-check.sh`,
`tools-src/car-emulator/media.py`.
