# Changes since the last release

- Rear camera: a smoother picture. Our own small library in the vendor's camera program (parkaid) draws the camera
  image smoothed instead of blocky, only while nachmi runs; if parkaid ever restarts, it switches itself off until
  the next install, and a `cam-off` file in `nachmi/` on the stick turns it off (ADR-0021). Idea from
  [nac_unchained](https://github.com/Omelnyk55/nac_unchained) by Omelnyk55 (its feature 08); no code from it is used.
- Rear camera: the ground built up while reversing (the area round the car on the top views) is much sharper: kept at
  full size, and turns no longer blur it more with every step.
- Rear camera: the car and the built-up ground show again on the left view when it switches to the view from above
  (it only worked on the right since the boot start).
- Rear camera: the vendor's camera program draws its final picture at the size it is shown at (1680x810 instead of
  1280x720 stretched), for crisper lines and edges. Same switch and safety as above.
- Rear camera: the view choice (Auto, Rear, 180°, Zoom) stays after picking a view other than Auto.
