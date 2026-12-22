# Changes since the last release

- Car settings: changing one setting no longer resets the others (lights, mirrors, collision alert, emergency braking
  and more could go off after the first change since a start). Check your Car settings once after this update.
- System settings, Privacy: choose what the car shares (data and location, data only, nothing). With "Nothing" the car
  refuses remote commands from the phone; the reset above could switch it to that.
- Instrument cluster: with Android Auto (nachmi's own), the phone's navigation map is shown on the instrument
  cluster, in the view the cluster picks (full map, pop-up or the window in the right dial), without the vendor
  navigation. The phone draws a map of its own for it. Not tried in the car yet (ADR-0022).
- Instrument cluster: the phone's turn-by-turn guidance (arrow, distance, road, lanes, arrival time) is read for the
  cluster's own navigation widget.
- Instrument cluster: the phone draws the cluster's map larger (density 180 instead of 130), so its text is
  readable on the cluster; `density=` in `aa-cluster-ui` sets another size.
- Instrument cluster: roundabouts are sent as the vendor navigation sends them (ring and exit), and the cluster's
  own turn display shows the arrow and distance only from 2 km before the turn (further away it showed a wrong
  distance).
- Instrument cluster: the map's turn card no longer runs into the cruise control, and the car marker and the
  "Google Maps" logo under it sit low on the map without reaching the dark bottom edge (margins left/right 240, top
  20, bottom 40).
- Developer settings: Cluster diagnostics, a temporary mode for the instrument cluster's Android Auto map: the map, a
  grey test grid or nothing on the cluster, with the turns sent or held (Normal, Map only, Test pattern, Grid with
  turns, No picture), to find where the cluster's own white car arrow comes from. Only in P; back to Normal when the car leaves P and at every start.
- Instrument cluster: the cluster's map now runs at a lower priority than the main Android Auto picture, sound and
  connection, so when the unit is busy (the first minutes after start) the cluster's map stutters instead of the main
  screen, and Android Auto should no longer drop and reconnect then.
- A file `aa-cluster` in `nachmi/` on the stick (or in the installed settings) turns this off (`off`) or keeps only
  the turns (`turns`); `aa-cluster-ui` changes the map's layout.
- Idea from [nac_unchained](https://github.com/Omelnyk55/nac_unchained) by Omelnyk55 (its feature 06); no code from
  it is used.
