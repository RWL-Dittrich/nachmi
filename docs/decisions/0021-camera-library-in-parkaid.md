# ADR-0021: Improve the rear camera picture with our own library preloaded into parkaid, only while our HMI runs

- **Status:** Accepted (car runs 2380 step 1, 2392 step 2, 2026-12-20)
- **Date:** 2026-12-20
- **Area:** infra
- **Related:** ADR-0007 (the rear camera must keep working whatever our HMI does), ADR-0017 (gate, drop-ins),
  `notes/reverse-camera.md` §8. Idea: nac_unchained feature 08 "Rear Camera Tweaks"
  (github.com/Omelnyk55/nac_unchained, by Omelnyk55); none of its code is used (its licence is PolyForm Noncommercial).

## Context

The rear camera picture under our HMI is soft and blocky (owner, 2026-12-20: "way higher quality"). The vendor's
`parkaid` draws it: the NTSC frame is mapped as a UYVY texture (`glTexDirectVIVMap`), its graphics library `libxsg.so`
defaults textures to GL_NEAREST, the views are drawn into a 1344x648 window, and our HMI enlarges that window 1.25x in
the compositor. `parkaid` starts at ~3.4 s of the boot, before `/Data/mnt-wt` (~3.5 s), and its GL calls go through
normal dynamic imports, so a library in its `LD_PRELOAD` can change them. `parkaid` is a safety function: the vendor
restarts it on failure, 3 times, and then restarts the whole unit (`OnFailure=recovery@%p:6`).

## Decision

Our own library `nachmi-cam.so` (`tools-src/nachmi-cam/`) is preloaded into `parkaid` by a drop-in on
`ovip-parking-aid.service` (`Environment=LD_PRELOAD=...`). The library sits next to that drop-in on the rootfs (the
only place there at 3.4 s). It changes nothing unless `/run/nachmi/cam` exists; it checks that at most once a second.

- **The flag:** `gate.sh` creates `/run/nachmi/cam` only when our HMI takes over and neither `conf/cam-off` (a
  settings file, `cam-off` on the stick) nor `boot/cam-off-auto` exists. `run.sh` removes it when it restores the
  vendor HMI.
- **The guard:** every 10 s `run.sh` counts `parkaid`'s starts in this boot's journal. More than one: it removes the
  flag at once (the library passes everything through from then on), writes `boot/cam-off-auto` and logs it. The
  library then stays off in every boot until the next install clears that file.
- **Step 1 (this ADR):** after `glTexDirectVIVMap` the camera texture is set to GL_LINEAR (smooth instead of
  blocky). The library logs once what filter the texture had, to `/tmp/nachmi-cam.log` (saved with the run logs).
- **Step 2 (2026-12-20, owner: "do 3b too"):** native size. Our HMI shows parkaid's 1344x648 window at 1680x810, so
  the compositor enlarged a finished picture. With the flag, the library gives the window a 1680x810 buffer
  (`wl_egl_window_create/resize`) and scales by 5/4 every viewport into the window or into a render texture of the
  window's size (libVP1's view targets are, `CRenderBase::computeTextureOutputSize`), those textures and the line
  width. parkaid's own layout stays in its 1344x648 units, so only the number of pixels grows; the compositor then
  shows the buffer 1:1. Other render targets (its tables) keep their sizes. The flag is looked at after each frame
  (`eglSwapBuffers`); when it comes or goes the window and the textures change size before the next frame, so the
  vendor HMI always gets the stock buffer (at most one frame at the wrong size). A window of any other size is left
  alone. `cam-off` turns off both steps.
  **Car 2026-12-20 (run 2382): no effect.** parkaid's window is 1280x720, so nothing is scaled; its views are drawn
  into render textures of fixed sizes (904x904 the top views, 704x576 and 512x576 the camera, 208x390, 176x144, ...),
  not of the window's size. Owner chose option 1 (2026-12-20): parkaid creates the window at 1280x720 and most
  likely resizes it to 1344x648 later (checkForResize; earlier screen dumps show a 1344x648 picture), so the library
  now takes the window over at that resize too and logs every resize. The fixed-size view textures stay as they are.
  **Car run 2384: never resized.** The window stays 1280x720 and our HMI stretches it to 1680x810 (x1.3125 wide,
  x1.125 high; the vendor stretches it into 1344x648 the same way). So the library now takes the 1280x720 window and
  scales by those two factors (viewports, window-size textures; line width by their mean): parkaid draws at 1680x810.
  **Car run 2386: picture zoomed in, side view cut off.** Run 2390 (diagnosis) showed why: the buffer was right
  (EGL 1680x810), but parkaid reads its viewport back (glGetIntegerv/glGetFloatv GL_VIEWPORT, libxsg and libvpcore)
  and sets it again, so each round scaled it once more (1280 -> 1680 -> 2205 -> 2894 -> 3798). The library now
  answers those reads, and eglQuerySurface's width and height, with parkaid's own numbers.

## Alternatives considered

- Leave the picture as it is: the owner wants it much sharper.
- Start `parkaid` after the gate, so the library can live on `/Data`: delays the camera at boot.
- Draw the camera ourselves (V4L2 capture in our HMI): the vendor's views, overlays and the boot-time camera would
  all have to be rebuilt; far more work and risk.
- Use nac_unchained's library: not allowed by its licence for this GPL project, and not ours to fix.

## Consequences

- Sharper picture with our HMI; with the vendor HMI (fallback, nachmi-off) `parkaid` runs as stock.
- A fault in the library can crash `parkaid`; the guard limits that to one restart per install. Not covered: a crash
  in the library before the gate's flag exists (it does nothing then).
- Install and uninstall write one more drop-in and one file on the rootfs; `nachmi-uninstall.cmd` removes both.
- Not scaled: `glReadPixels` (libxsg, libvpcore; they would read the logical area of a scaled target) and
  `glScissor` (not imported by parkaid's libraries). The log lists the render targets parkaid makes.
- Accept after one car run with the camera on and the log showing the change.

## Where to look

`tools-src/nachmi-cam/nachmi-cam.c`, `bootstart/unit/dropin-parkaid.conf`, `bootstart/gate.sh` (flag),
`bootstart/run.sh` (guard, restore), `bootstart/nachmi-install.cmd`, `bootstart/nachmi-uninstall.cmd`.
