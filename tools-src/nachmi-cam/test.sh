#!/bin/sh
# Self-test of nachmi-cam.c on the laptop: built for the host, preloaded into a program whose fake GL library records
# the calls. With /run/nachmi/cam (here a temp file): the camera texture goes linear after each map; without: nothing
# changes; the first map and each change of the flag are logged. Then the native size (step 2) on a fake frame sequence.
set -e
D=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
cat >"$T/fakegl.c" <<'C'
#include <stdio.h>
static int bound = 7, minf = 0x2600, magf = 0x2600;
void glTexDirectVIVMap(unsigned t, int w, int h, unsigned f, void **l, const unsigned *p) { printf("map %dx%d\n", w, h); }
void glTexParameteri(unsigned t, unsigned p, int v) { printf("param 0x%x 0x%x\n", p, v); if (p == 0x2801) minf = v; else magf = v; }
void glGetTexParameteriv(unsigned t, unsigned p, int *v) { *v = p == 0x2801 ? minf : magf; }
void glGetIntegerv(unsigned p, int *v) { *v = bound; }
C
cat >"$T/app.c" <<'C'
#include <stdlib.h>
#include <unistd.h>
void glTexDirectVIVMap(unsigned t, int w, int h, unsigned f, void **l, const unsigned *p);
int main(int argc, char **argv)
{
    void *l = 0; unsigned p = 0;
    glTexDirectVIVMap(0x0DE1, 720, 480, 0x8FC3, &l, &p);          /* flag as the caller set it up */
    if (argc > 1) { unlink(argv[1]); sleep(1); }                    /* the flag goes (restore / guard) */
    glTexDirectVIVMap(0x0DE1, 720, 480, 0x8FC3, &l, &p);
    return 0;
}
C
gcc -shared -fPIC "$T/fakegl.c" -o "$T/libfakegl.so"
gcc "$T/app.c" -o "$T/app" -L"$T" -lfakegl -Wl,-rpath,"$T"
gcc -std=gnu99 -Wall -Werror -shared -fPIC "$D/nachmi-cam.c" -o "$T/cam.so" -ldl
ok=1
# 1: flag there, then removed
touch "$T/flag"
out=$(NACHMI_CAM_FLAG="$T/flag" NACHMI_CAM_LOG="$T/log1" LD_PRELOAD="$T/cam.so" "$T/app" "$T/flag")
[ "$(echo "$out" | grep -c '^param 0x2801 0x2601')" = 1 ] && [ "$(echo "$out" | grep -c '^param 0x2800 0x2601')" = 1 ] \
    || { echo "flag on: want one linear min and mag, got:"; echo "$out"; ok=0; }
[ "$(echo "$out" | grep -c '^map')" = 2 ] || { echo "both maps must pass through"; ok=0; }
grep -q "camera texture 720x480 format 0x8fc3 id 7: filter min 0x2600 mag 0x2600 .*now linear" "$T/log1" || { echo "first map not logged"; cat "$T/log1"; ok=0; }
grep -q "cam gone: as it came" "$T/log1" || { echo "flag gone not logged"; cat "$T/log1"; ok=0; }
# 2: no flag at all: no change
out=$(NACHMI_CAM_FLAG="$T/none" NACHMI_CAM_LOG="$T/log2" LD_PRELOAD="$T/cam.so" "$T/app")
echo "$out" | grep -q '^param' && { echo "no flag: nothing may change, got:"; echo "$out"; ok=0; }
grep -q "left as it is" "$T/log2" || { echo "no flag: first map not logged"; ok=0; }
# 3: native size (step 2): a fake parkaid frame sequence; the fake GL prints what reaches it
cat >"$T/fakegl2.c" <<'C'
#include <stdio.h>
static int bound, vp[4];
void glGetIntegerv(unsigned p, int *v) { if (p == 0x0BA2) { for (int i = 0; i < 4; ++i) v[i] = vp[i]; } else *v = p == 0x8069 ? bound : 0; }
void glGetFloatv(unsigned p, float *v) { if (p == 0x0BA2) for (int i = 0; i < 4; ++i) v[i] = vp[i]; }
void glBindTexture(unsigned t, unsigned id) { bound = id; }
void glTexImage2D(unsigned t, int l, int i, int w, int h, int b, unsigned f, unsigned ty, const void *d) { printf("tex %d %dx%d\n", bound, w, h); }
void glFramebufferTexture2D(unsigned t, unsigned a, unsigned tt, unsigned id, int l) {}
void glBindFramebuffer(unsigned t, unsigned fb) {}
void glViewport(int x, int y, int w, int h) { vp[0] = x; vp[1] = y; vp[2] = w; vp[3] = h; printf("viewport %d,%d %dx%d\n", x, y, w, h); }
void glLineWidth(float w) { printf("line %.2f\n", w); }
void *wl_egl_window_create(void *s, int w, int h) { printf("window %dx%d\n", w, h); return (void *)1; }
void wl_egl_window_resize(void *win, int w, int h, int dx, int dy) { printf("resize %dx%d\n", w, h); }
void wl_egl_window_destroy(void *win) {}
unsigned eglSwapBuffers(void *d, void *s) { printf("swap\n"); return 1; }
C
cat >"$T/app2.c" <<'C'
#include <stdio.h>
#include <unistd.h>
void glBindTexture(unsigned t, unsigned id);
void glTexImage2D(unsigned t, int l, int i, int w, int h, int b, unsigned f, unsigned ty, const void *d);
void glFramebufferTexture2D(unsigned t, unsigned a, unsigned tt, unsigned id, int l);
void glBindFramebuffer(unsigned t, unsigned fb);
void glViewport(int x, int y, int w, int h);
void glLineWidth(float w);
void glGetIntegerv(unsigned p, int *v);
void *wl_egl_window_create(void *s, int w, int h);
void wl_egl_window_resize(void *win, int w, int h, int dx, int dy);
unsigned eglSwapBuffers(void *d, void *s);
static void frame(void)  /* a view drawn into a window-size texture, a table into a small one, then the window */
{
    glBindFramebuffer(0x8D40, 3); glViewport(0, 0, 1280, 720); glLineWidth(2);
    glBindFramebuffer(0x8D40, 4); glViewport(0, 0, 256, 256);
    glBindFramebuffer(0x8D40, 0); glViewport(0, 0, 1280, 720);
    { int v[4]; glGetIntegerv(0x0BA2, v); glViewport(v[0], v[1], v[2], v[3]); }  /* read back and set again, as libxsg */
    eglSwapBuffers(0, 0); fflush(stdout);
}
int main(int argc, char **argv)  /* argv[1] the flag; argv[2]: "gone" removes it after a frame, "comes" creates it */
{
    if (argc > 3) wl_egl_window_resize(wl_egl_window_create(0, 1920, 720), 1280, 720, 0, 0);  /* as parkaid on the car */
    else wl_egl_window_create(0, 1280, 720);
    glBindTexture(0x0DE1, 5); glTexImage2D(0x0DE1, 0, 0x1908, 1280, 720, 0, 0x1908, 0x1401, 0);
    glBindFramebuffer(0x8D40, 3); glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, 5, 0);
    glBindTexture(0x0DE1, 6); glTexImage2D(0x0DE1, 0, 0x1908, 256, 256, 0, 0x1908, 0x1401, 0);
    glBindFramebuffer(0x8D40, 4); glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, 6, 0);
    glBindTexture(0x0DE1, 9);
    printf("--- frame 1\n"); frame();
    if (argv[2][0] == 'g') unlink(argv[1]); else { FILE *f = fopen(argv[1], "w"); fclose(f); }
    sleep(1);
    printf("--- frame 2\n"); frame();  /* the swap of frame 2 sees the change */
    printf("--- frame 3\n"); frame();
    return 0;
}
C
gcc -shared -fPIC "$T/fakegl2.c" -o "$T/libfakegl2.so"
gcc "$T/app2.c" -o "$T/app2" -L"$T" -lfakegl2 -Wl,-rpath,"$T"
want() {  # want <name> <output file> <expected output>
    if [ "$(cat "$2")" != "$3" ]; then echo "$1: got"; cat "$2"; echo "$1: want"; echo "$3"; ok=0; fi
}
touch "$T/flag"
NACHMI_CAM_FLAG="$T/flag" NACHMI_CAM_LOG="$T/log3" LD_PRELOAD="$T/cam.so" "$T/app2" "$T/flag" gone >"$T/out3"
want "native size, flag then gone" "$T/out3" "window 1680x810
tex 5 1280x720
tex 5 1680x810
tex 6 256x256
--- frame 1
viewport 0,0 1680x810
line 2.44
viewport 0,0 256x256
viewport 0,0 1680x810
viewport 0,0 1680x810
swap
--- frame 2
viewport 0,0 1680x810
line 2.44
viewport 0,0 256x256
viewport 0,0 1680x810
viewport 0,0 1680x810
swap
resize 1280x720
tex 5 1280x720
viewport 0,0 1280x720
--- frame 3
viewport 0,0 1280x720
line 2.00
viewport 0,0 256x256
viewport 0,0 1280x720
viewport 0,0 1280x720
swap"
grep -q "window 1280x720: buffer 1680x810 (native size)" "$T/log3" && grep -q "render target 1280x720 (texture 5)" "$T/log3" \
    && grep -q "cam gone: stock size: buffer 1280x720, 1 render textures" "$T/log3" || { echo "native size log:"; cat "$T/log3"; ok=0; }
rm -f "$T/flag"
NACHMI_CAM_FLAG="$T/flag" NACHMI_CAM_LOG="$T/log4" LD_PRELOAD="$T/cam.so" "$T/app2" "$T/flag" comes >"$T/out4"
want "native size, flag comes later (the boot)" "$T/out4" "window 1280x720
tex 5 1280x720
tex 6 256x256
--- frame 1
viewport 0,0 1280x720
line 2.00
viewport 0,0 256x256
viewport 0,0 1280x720
viewport 0,0 1280x720
swap
--- frame 2
viewport 0,0 1280x720
line 2.00
viewport 0,0 256x256
viewport 0,0 1280x720
viewport 0,0 1280x720
swap
resize 1680x810
tex 5 1680x810
viewport 0,0 1680x810
--- frame 3
viewport 0,0 1680x810
line 2.44
viewport 0,0 256x256
viewport 0,0 1680x810
viewport 0,0 1680x810
swap"
# 5: created at another size, then resized to 1280x720: scaled from the resize on
touch "$T/flag"
NACHMI_CAM_FLAG="$T/flag" NACHMI_CAM_LOG="$T/log5" LD_PRELOAD="$T/cam.so" "$T/app2" "$T/flag" gone resize >"$T/out5"
want "created 1920x720, resized to 1280x720" "$(head -8 "$T/out5" >"$T/out5h"; echo "$T/out5h")" "window 1920x720
resize 1680x810
tex 5 1280x720
tex 5 1680x810
tex 6 256x256
--- frame 1
viewport 0,0 1680x810
line 2.44"
grep -q "window resized to 1280x720: buffer 1680x810" "$T/log5" || { echo "resize log:"; cat "$T/log5"; ok=0; }
[ $ok = 1 ] && echo "nachmi-cam test: OK" || { echo "nachmi-cam test: FAIL"; exit 1; }
