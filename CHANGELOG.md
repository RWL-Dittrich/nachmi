# Changes since the last release

- New name: MIA (Modern Interface for Automotive), with a logo. The files, commands and install paths keep the name nachmi.
- Car settings: changing one setting no longer resets the others (lights, mirrors, collision alert, emergency braking
  and more could go off after the first change since a start). Check your Car settings once after this update.
- System settings, Privacy: choose what the car shares (data and location, data only, nothing). With "Nothing" the car
  refuses remote commands from the phone; the reset above could switch it to that.
- Instrument cluster: with Android Auto (nachmi's own, `extras/aa`), the phone's navigation map is shown on the
  instrument cluster, in the view the cluster picks (full map, pop-up or the window in the right dial), without the
  vendor navigation. The phone draws a separate map for it. Known: the cluster draws its own white car arrow over the map.
- Instrument cluster: the phone's turns also go to the cluster's own navigation display (arrow, distance, road, lanes,
  arrival time, roundabouts with their exit). Arrow and distance show from 2 km before the turn.
- When the unit is busy (the first minutes after start), the cluster's map gives way to the main Android Auto picture,
  sound and connection.
- Developer settings: Cluster diagnostics, to find out where that white arrow comes from: the map, a grey test grid or
  nothing on the cluster, with the turns sent or held. Only in P; back to Normal when the car leaves P and at every start.
- A file `aa-cluster` in `nachmi/` on the stick (or in the installed settings) turns the cluster map and turns off
  (`off`) or keeps only the map (`map`) or the turns (`turns`); `aa-cluster-ui` changes the map's layout and text size.
- Idea from [nac_unchained](https://github.com/Omelnyk55/nac_unchained) by Omelnyk55 (its feature 06); no code from
  it is used.
