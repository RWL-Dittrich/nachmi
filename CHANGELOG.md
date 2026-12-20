# Changes since the last release

- Sends to the car (climate buttons, car settings) are now on by default: the 52 order ids of the developer's 2020
  e-208, plus the automatic high beam (120). A `writes` file with `none` in `nachmi/` on the stick turns them all
  off; with ids, only those.
- Car settings › Lighting: an Automatic high beam switch (the vendor's high beam key, id 120; its state from id 626).
- Android Auto asks the phone for 60 frames per second (was 30); smoothest with the experimental 60 Hz panel setting
  on. Decoding and drawing now run side by side, the phone may send 4 frames before it waits for our receipt (was 1),
  and frames that arrive together are shown one after the other: slow map pans over a wireless dongle no longer stall.
- Android Auto no longer stays away for a whole drive when the USB library stops reporting new devices: nachmi-aa
  notices it within about 6 s and restarts itself.
