// nachmi-cam: preloaded into the vendor's parkaid (rear camera) to improve its picture while our HMI runs (ADR-0021).
// Idea from nac_unchained feature 08 "Rear Camera Tweaks" (github.com/Omelnyk55/nac_unchained, by Omelnyk55); this is
// our own code, from our own reading of the firmware (notes/reverse-camera.md section 8).
//
// Step 1: the camera frame is a UYVY texture mapped with glTexDirectVIVMap (libVP1 CCaptureVFLTextureVivante::
// processImage); libxsg's textures default to GL_NEAREST, so the enlarged picture looks blocky. After each map the
// texture bound then (the camera's) gets GL_LINEAR. Only while /run/nachmi/cam exists (gate.sh sets it when our HMI
// takes over; run.sh removes it on restore and when parkaid restarted): otherwise every call passes through as it came.
// The first map is logged once to /tmp/nachmi-cam.log (size, format, the filter it had), saved with our run logs.
//
// Step 2, native size: our HMI shows parkaid's 1280x720 window at 1680x810 (ReverseCamera::placement; x1.3125 wide,
// x1.125 high: car 2026-12-20, "window 1280x720"), so the compositor enlarged a finished picture. While the flag is there, parkaid draws at 1680x810 itself: its window buffer
// (wl_egl_window_create/resize, from libxsg), every viewport into that window or into a render texture of the window's
// size (libVP1 CRenderBase: its targets are the window's size, computeTextureOutputSize), and those textures, are x1.25.
// Its own layout stays in its 1280x720 units (ortho, positions), so only the pixel count grows. Other targets (its
// lookup tables in libvpcore) keep their sizes. The flag is looked at after each frame (eglSwapBuffers): when it comes
// or goes, the window and the textures change size before the next frame, so the vendor HMI always gets the stock
// buffer. Any other window size: nothing scaled.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef void GLvoid;

typedef float GLfloat;
typedef unsigned int EGLBoolean;
typedef void *EGLDisplay;
typedef void *EGLSurface;
struct wl_egl_window;
struct wl_surface;

enum { kTexture2D = 0x0DE1, kMinFilter = 0x2801, kMagFilter = 0x2800, kLinear = 0x2601, kBinding2D = 0x8069,
       kFramebuffer = 0x8D40 };
enum { kWinW = 1280, kWinH = 720, kShowW = 1680, kShowH = 810 };  // parkaid's window, and as our HMI shows it

static const char *flagPath(void)
{
    const char *p = getenv("NACHMI_CAM_FLAG");  // tests only
    return p ? p : "/run/nachmi/cam";
}

static const char *logPath(void)
{
    const char *p = getenv("NACHMI_CAM_LOG");  // tests only
    return p ? p : "/tmp/nachmi-cam.log";
}

// the flag, looked at no more than once a second (the map comes 30 times a second)
static int active(void)
{
    static time_t checked = -1;
    static int on;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    if (t.tv_sec != checked) {
        checked = t.tv_sec;
        on = access(flagPath(), F_OK) == 0;
    }
    return on;
}

static void logFirstMap(GLsizei w, GLsizei h, GLenum format, GLint tex, GLint min, GLint mag, int on)
{
    FILE *f = fopen(logPath(), "a");
    if (!f)
        return;
    fprintf(f, "camera texture %dx%d format 0x%x id %d: filter min 0x%x mag 0x%x (0x2600 nearest, 0x2601 linear); %s\n",
            w, h, format, tex, min, mag, on ? "now linear" : "left as it is (no /run/nachmi/cam)");
    fclose(f);
}

static void logChange(int on)
{
    FILE *f = fopen(logPath(), "a");
    if (!f)
        return;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    fprintf(f, "%ld s: %s\n", (long)t.tv_sec, on ? "/run/nachmi/cam came: camera texture linear" : "/run/nachmi/cam gone: as it came");
    fclose(f);
}

void glTexDirectVIVMap(GLenum target, GLsizei w, GLsizei h, GLenum format, GLvoid **logical, const GLuint *physical)
{
    static void (*map)(GLenum, GLsizei, GLsizei, GLenum, GLvoid **, const GLuint *);
    static void (*param)(GLenum, GLenum, GLint);
    static void (*getParam)(GLenum, GLenum, GLint *);
    static void (*getInt)(GLenum, GLint *);
    static int logged, lastOn;
    if (!map) {
        map = (void (*)(GLenum, GLsizei, GLsizei, GLenum, GLvoid **, const GLuint *))dlsym(RTLD_NEXT, "glTexDirectVIVMap");
        param = (void (*)(GLenum, GLenum, GLint))dlsym(RTLD_NEXT, "glTexParameteri");
        getParam = (void (*)(GLenum, GLenum, GLint *))dlsym(RTLD_NEXT, "glGetTexParameteriv");
        getInt = (void (*)(GLenum, GLint *))dlsym(RTLD_NEXT, "glGetIntegerv");
        if (!map)
            return;  // cannot happen in parkaid (libVP1 imports it); nothing to pass the call to
    }
    map(target, w, h, format, logical, physical);
    if (target != kTexture2D || !param)
        return;
    const int on = active();
    if (!logged && getParam && getInt) {
        GLint tex = -1, min = -1, mag = -1;
        getInt(kBinding2D, &tex);
        getParam(kTexture2D, kMinFilter, &min);
        getParam(kTexture2D, kMagFilter, &mag);
        logFirstMap(w, h, format, tex, min, mag, on);
        logged = 1;
        lastOn = on;
    } else if (on != lastOn) {
        logChange(on);
        lastOn = on;
    }
    if (on) {
        param(kTexture2D, kMinFilter, kLinear);
        param(kTexture2D, kMagFilter, kLinear);
    }
}

// ---- step 2: native size

// the next library's function of the same name, with our own declaration's type
#define REAL(name) static __typeof__(name) *real_##name; if (!real_##name) real_##name = (__typeof__(name) *)dlsym(RTLD_NEXT, #name)

static int scaled;                   // 1: drawing at the shown size now
static struct wl_egl_window *win;    // parkaid's window (1280x720 logical), 0 if none of that size
static int vx, vy, vw, vh, haveViewport;  // the last viewport parkaid asked for, in its units
static int vpScaled;                 // 1: the viewport in force is the scaled one
static GLuint boundFb;               // the framebuffer bound now (0 = the window)
struct Tex { GLuint id; GLsizei w, h; GLint ifmt; GLenum fmt, type; int target; };
static struct Tex texs[64];          // textures parkaid defined, and whether it draws into them
struct Fb { GLuint fb, tex; };
static struct Fb fbs[64];            // framebuffer -> its colour texture

static int scale(int v, int to, int from) { return (v * to + (v >= 0 ? from / 2 : -from / 2)) / from; }
static int upX(int v) { return scaled ? scale(v, kShowW, kWinW) : v; }  // widths and x
static int upY(int v) { return scaled ? scale(v, kShowH, kWinH) : v; }  // heights and y

static void note(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void note(const char *fmt, ...)
{
    FILE *f = fopen(logPath(), "a");
    if (!f)
        return;
    va_list a;
    va_start(a, fmt);
    vfprintf(f, fmt, a);
    va_end(a);
    fputc('\n', f);
    fclose(f);
}

static struct Tex *tex(GLuint id, int add)
{
    struct Tex *free = 0;
    for (int i = 0; i < 64; ++i) {
        if (texs[i].id == id)
            return &texs[i];
        if (!texs[i].id && !free)
            free = &texs[i];
    }
    if (add && free && id) {
        free->id = id;
        return free;
    }
    return 0;
}

// a render texture of the window's size: it follows the scale
static int follows(const struct Tex *t) { return t && t->target && t->w == kWinW && t->h == kWinH; }

static int boundScaled(void)  // the bound target is drawn at the shown size
{
    if (!scaled)
        return 0;
    if (!boundFb)
        return win != 0;
    for (int i = 0; i < 64; ++i)
        if (fbs[i].fb == boundFb)
            return follows(tex(fbs[i].tex, 0));
    return 0;
}

void glGetIntegerv(GLenum p, GLint *v);
void glGetFloatv(GLenum p, GLfloat *v);
void glBindTexture(GLenum target, GLuint id);
void glTexImage2D(GLenum target, GLint level, GLint ifmt, GLsizei w, GLsizei h, GLint border, GLenum fmt, GLenum type,
                  const GLvoid *data);
void glViewport(GLint x, GLint y, GLsizei w, GLsizei h);
void wl_egl_window_resize(struct wl_egl_window *w, int width, int height, int dx, int dy);
EGLBoolean eglQuerySurface(EGLDisplay d, EGLSurface s, GLint attribute, GLint *value);
void wl_egl_window_get_attached_size(struct wl_egl_window *w, int *width, int *height);

static GLuint bound2D(void)
{
    REAL(glGetIntegerv);
    GLint b = 0;
    if (real_glGetIntegerv)
        real_glGetIntegerv(kBinding2D, &b);
    return (GLuint)b;
}

void glTexImage2D(GLenum target, GLint level, GLint ifmt, GLsizei w, GLsizei h, GLint border, GLenum fmt, GLenum type,
                  const GLvoid *data)
{
    REAL(glTexImage2D);
    if (target == kTexture2D && level == 0) {
        struct Tex *t = tex(bound2D(), 1);
        if (t) {
            t->w = w; t->h = h; t->ifmt = ifmt; t->fmt = fmt; t->type = type;
            if (scaled && follows(t) && !data) {
                real_glTexImage2D(target, level, ifmt, upX(w), upY(h), border, fmt, type, 0);
                return;
            }
        }
    }
    real_glTexImage2D(target, level, ifmt, w, h, border, fmt, type, data);
}

// (re)defines a render texture at the size the scale wants now; its content is drawn again every frame
static void resize(struct Tex *t)
{
    REAL(glTexImage2D);
    REAL(glBindTexture);
    if (!real_glBindTexture)
        return;
    GLuint was = bound2D();
    real_glBindTexture(kTexture2D, t->id);
    real_glTexImage2D(kTexture2D, 0, t->ifmt, upX(t->w), upY(t->h), 0, t->fmt, t->type, 0);
    real_glBindTexture(kTexture2D, was);
}

static void attach(GLuint texture)
{
    static int seen;
    struct Tex *t = tex(texture, 0);
    if (!t)
        return;
    struct Fb *e = 0;
    for (int i = 0; i < 64 && !e; ++i)
        if (fbs[i].fb == boundFb)
            e = &fbs[i];
    for (int i = 0; i < 64 && !e; ++i)
        if (!fbs[i].fb)
            e = &fbs[i];
    if (e && boundFb) {
        e->fb = boundFb;
        e->tex = texture;
    }
    if (!t->target) {
        t->target = 1;
        if (seen++ < 12)
            note("render target %dx%d (texture %d)", t->w, t->h, (int)texture);
        if (scaled && follows(t))
            resize(t);
    }
}

void glFramebufferTexture2D(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level)
{
    REAL(glFramebufferTexture2D);
    if (attachment == 0x8CE0 && texture)  // GL_COLOR_ATTACHMENT0
        attach(texture);
    real_glFramebufferTexture2D(target, attachment, textarget, texture, level);
}

void glFramebufferTexture2DMultisampleEXT(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level,
                                          GLsizei samples)
{
    REAL(glFramebufferTexture2DMultisampleEXT);
    if (attachment == 0x8CE0 && texture)
        attach(texture);
    real_glFramebufferTexture2DMultisampleEXT(target, attachment, textarget, texture, level, samples);
}

void glBindFramebuffer(GLenum target, GLuint fb)
{
    REAL(glBindFramebuffer);
    if (target == kFramebuffer)
        boundFb = fb;
    real_glBindFramebuffer(target, fb);
}

void glViewport(GLint x, GLint y, GLsizei w, GLsizei h)
{
    REAL(glViewport);
    static int logged;
    vx = x; vy = y; vw = w; vh = h; haveViewport = 1;
    if (!boundFb && logged < 6 && ++logged)  // what parkaid asks for the window, and what it gets (car diagnosis)
        note("window viewport %d,%d %dx%d -> %d,%d %dx%d", x, y, w, h, boundScaled() ? upX(x) : x, boundScaled() ? upY(y) : y,
             boundScaled() ? upX(w) : w, boundScaled() ? upY(h) : h);
    vpScaled = boundScaled();
    if (vpScaled)
        real_glViewport(upX(x), upY(y), upX(w), upY(h));
    else
        real_glViewport(x, y, w, h);
}

// parkaid reads the viewport back and sets it again (libxsg, libvpcore): it must get its own numbers, or each round
// scales it once more (car run 2390: 1280 -> 1680 -> 2205 -> 2894 -> 3798 wide, the picture zoomed in)
enum { kViewport = 0x0BA2 };
void glGetIntegerv(GLenum p, GLint *v)
{
    REAL(glGetIntegerv);
    real_glGetIntegerv(p, v);
    if (p == kViewport && v && vpScaled && haveViewport) {
        v[0] = vx; v[1] = vy; v[2] = vw; v[3] = vh;
    }
}

void glGetFloatv(GLenum p, GLfloat *v)
{
    REAL(glGetFloatv);
    real_glGetFloatv(p, v);
    if (p == kViewport && v && vpScaled && haveViewport) {
        v[0] = (GLfloat)vx; v[1] = (GLfloat)vy; v[2] = (GLfloat)vw; v[3] = (GLfloat)vh;
    }
}

// the window surface's size as parkaid made it (1280x720), not the buffer's
EGLBoolean eglQuerySurface(EGLDisplay d, EGLSurface s, GLint attribute, GLint *value)
{
    REAL(eglQuerySurface);
    EGLBoolean r = real_eglQuerySurface(d, s, attribute, value);
    if (r && value && win && scaled) {
        if (attribute == 0x3057 && *value == upX(kWinW))  // EGL_WIDTH
            *value = kWinW;
        else if (attribute == 0x3056 && *value == upY(kWinH))  // EGL_HEIGHT
            *value = kWinH;
    }
    return r;
}

void glLineWidth(GLfloat w)
{
    REAL(glLineWidth);
    // lines run every way: the mean of the two scales
    real_glLineWidth(boundScaled() ? w * (kShowW / (float)kWinW + kShowH / (float)kWinH) / 2 : w);
}

// parkaid's window: created at 1280x720 (car 2026-12-20); one created at another size becomes ours if it is resized to
// 1280x720 (CWindowWayland::checkForResize). On the car it was never resized.
static struct wl_egl_window *made;  // the last window parkaid created

struct wl_egl_window *wl_egl_window_create(struct wl_surface *surface, int w, int h)
{
    REAL(wl_egl_window_create);
    made = 0;
    if (w != kWinW || h != kWinH) {
        made = real_wl_egl_window_create(surface, w, h);
        note("window %dx%d: drawn as it is until it is 1280x720", w, h);
        return made;
    }
    scaled = active();
    made = win = real_wl_egl_window_create(surface, upX(w), upY(h));
    note("window %dx%d: buffer %dx%d%s", w, h, upX(w), upY(h), scaled ? " (native size)" : "");
    return win;
}

void wl_egl_window_resize(struct wl_egl_window *w, int width, int height, int dx, int dy)
{
    REAL(wl_egl_window_resize);
    static int resizes;
    const int ours = width == kWinW && height == kWinH;
    if (w == made && !win && ours) {  // now parkaid's window size: from here on scaled with the flag
        win = w;
        scaled = active();
    } else if (w == win && !ours) {
        win = 0;
        scaled = 0;
    }
    if (resizes++ < 10)
        note("window resized to %dx%d: buffer %dx%d", width, height, w == win ? upX(width) : width,
             w == win ? upY(height) : height);
    if (w == win)
        real_wl_egl_window_resize(w, upX(width), upY(height), dx, dy);
    else
        real_wl_egl_window_resize(w, width, height, dx, dy);
}

void wl_egl_window_destroy(struct wl_egl_window *w)
{
    REAL(wl_egl_window_destroy);
    if (w == win) {
        win = 0;
        scaled = 0;
    }
    if (w == made)
        made = 0;
    real_wl_egl_window_destroy(w);
}

// between two frames: when the flag came or went, the window and the render textures change size
EGLBoolean eglSwapBuffers(EGLDisplay d, EGLSurface s)
{
    REAL(eglSwapBuffers);
    REAL(wl_egl_window_resize);
    REAL(glViewport);
    EGLBoolean r = real_eglSwapBuffers(d, s);
    static int checked;
    if (win && checked < 3 && ++checked) {  // the buffer as EGL and the window see it (car diagnosis, 2026-12-20)
        REAL(eglQuerySurface);  // the real one: what the buffer is
        REAL(wl_egl_window_get_attached_size);
        int ew = -1, eh = -1, aw = -1, ah = -1;
        if (real_eglQuerySurface) {
            real_eglQuerySurface(d, s, 0x3057, &ew);  // EGL_WIDTH
            real_eglQuerySurface(d, s, 0x3056, &eh);  // EGL_HEIGHT
        }
        if (real_wl_egl_window_get_attached_size)
            real_wl_egl_window_get_attached_size(win, &aw, &ah);
        note("frame %d: EGL surface %dx%d, window attached %dx%d", checked, ew, eh, aw, ah);
    }
    const int want = active();
    if (win && want != scaled) {
        scaled = want;
        real_wl_egl_window_resize(win, upX(kWinW), upY(kWinH), 0, 0);
        int n = 0;
        for (int i = 0; i < 64; ++i)
            if (follows(&texs[i]))
                resize(&texs[i]), ++n;
        if (haveViewport) {
            vpScaled = boundScaled();
            vpScaled ? real_glViewport(upX(vx), upY(vy), upX(vw), upY(vh)) : real_glViewport(vx, vy, vw, vh);
        }
        note("%s: buffer %dx%d, %d render textures", want ? "/run/nachmi/cam came: native size" : "/run/nachmi/cam gone: stock size",
             upX(kWinW), upY(kWinH), n);
    }
    return r;
}
