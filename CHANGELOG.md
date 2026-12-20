# Changes since the last release

- Instrument cluster: with Android Auto (nachmi's own), the phone's navigation map is shown on the instrument
  cluster, in the view the cluster picks (full map, pop-up or the window in the right dial), without the vendor
  navigation. The phone draws a map of its own for it. Not tried in the car yet (ADR-0022).
- Instrument cluster: the phone's turn-by-turn guidance (arrow, distance, road, lanes, arrival time) is read for the
  cluster's own navigation widget.
- Instrument cluster: the phone draws the cluster's map larger (density 200 instead of 130), so its text is
  readable on the cluster; `density=` in `aa-cluster-ui` sets another size.
- A file `aa-cluster` in `nachmi/` on the stick (or in the installed settings) turns this off (`off`) or keeps only
  the turns (`turns`); `aa-cluster-ui` changes the map's layout.
- Idea from [nac_unchained](https://github.com/Omelnyk55/nac_unchained) by Omelnyk55 (its feature 06); no code from
  it is used.
