#include "VideoDisplay.h"
#include "ClusterPipe.h"
#include <f1x/openauto/Common/Log.hpp>
#define WL_EGL_PLATFORM 1
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <imxvpuapi/imxvpuapi.h>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <dlfcn.h>
#include <type_traits>
#include <poll.h>

namespace sink = aap_protobuf::service::media::sink::message;
namespace input = aap_protobuf::service::inputsource::message;
using f1x::openauto::autoapp::projection::TouchEvent;
using f1x::openauto::autoapp::projection::TouchPoint;

const char VideoDisplay::kSurfaceName[] = "NACHMI_AA";

static bool validWidth(int w) { return w == 1632 || w == 1344 || w == 1920; }
static std::atomic<int> gWidth{ [] {
    const char *e = std::getenv("NACHMI_AA_WIDTH");
    return e && validWidth(std::atoi(e)) ? std::atoi(e) : 1632;
}() };

int VideoDisplay::width() { return gWidth; }

bool VideoDisplay::setWidth(int w)
{
    if (!validWidth(w))
        return false;
    gWidth = w;
    return true;
}

// libwayland-client 1.x C API, declared here because the host's headers are newer than the unit's library (as
// newhmi/src/shell/IviShell.cpp).
extern "C" {
struct wl_display;
struct wl_proxy;
struct wl_egl_window;
struct wl_interface {
    const char *name;
    int version;
    int method_count;
    const void *methods;
    int event_count;
    const void *events;
};
extern const struct wl_interface wl_registry_interface;
extern const struct wl_interface wl_compositor_interface;
extern const struct wl_interface wl_surface_interface;
extern const struct wl_interface wl_seat_interface;
extern const struct wl_interface wl_touch_interface;
extern const struct wl_interface wl_ivi_interface;  // register_surface(o wl_surface, s id): wl-ivi-protocol.h
extern const struct wl_interface wl_ivi_shell_interface;
extern const struct wl_interface wl_ivi_animation_group_interface;
wl_display *wl_display_connect(const char *name);
void wl_display_disconnect(wl_display *display);
int wl_display_roundtrip(wl_display *display);
int wl_display_dispatch_pending(wl_display *display);
int wl_display_flush(wl_display *display);
int wl_display_get_fd(wl_display *display);
int wl_display_prepare_read(wl_display *display);
int wl_display_read_events(wl_display *display);
void wl_display_cancel_read(wl_display *display);
wl_proxy *wl_proxy_marshal_constructor(wl_proxy *proxy, uint32_t opcode, const wl_interface *iface, ...);
void wl_proxy_marshal(wl_proxy *proxy, uint32_t opcode, ...);
int wl_proxy_add_listener(wl_proxy *proxy, void (**implementation)(void), void *data);
void wl_proxy_destroy(wl_proxy *proxy);
wl_egl_window *wl_egl_window_create(wl_proxy *surface, int width, int height);
void wl_egl_window_destroy(wl_egl_window *window);
}
#include "../../wl-ivi/wl-ivi-protocol.h"

// Vivante GL_VIV_direct_texture (values from gstreamer-imx's eglvivsink): the texture reads a YUV frame in place.
#define GL_VIV_I420 0x8FC5
typedef void (*TexDirectVIVMap)(GLenum target, GLsizei width, GLsizei height, GLenum format, GLvoid **logical,
                                const GLuint *physical);
typedef void (*TexDirectInvalidateVIV)(GLenum target);

namespace {

// The fingers on our surface, as Android Auto wants them: every event carries all fingers, actionIndex names the
// one that changed.
struct Touch {
    VideoDisplay::TouchSink sink;
    std::vector<TouchPoint> points;

    static uint32_t phoneX(int32_t fixed)
    {
        return fixed / 256 + (VideoDisplay::touchInVideo() ? (VideoDisplay::kVideoWidth - VideoDisplay::width()) / 2 : 0);
    }
    static uint32_t phoneY(int32_t fixed)
    {
        return fixed / 256 + (VideoDisplay::touchInVideo() ? (VideoDisplay::kVideoHeight - VideoDisplay::kHeight) / 2 : 0);
    }

    void send(input::PointerAction action, size_t index)
    {
        if (sink)
            sink(TouchEvent{ action, points, uint32_t(index) });
    }
    size_t find(int32_t id) const
    {
        for (size_t i = 0; i < points.size(); i++)
            if (points[i].pointerId == uint32_t(id))
                return i;
        return points.size();
    }

    static void onDown(void *data, wl_proxy *, uint32_t, uint32_t, wl_proxy *, int32_t id, int32_t x, int32_t y)
    {
        Touch *t = static_cast<Touch *>(data);
        t->points.push_back(TouchPoint{ phoneX(x), phoneY(y), uint32_t(id) });
        t->send(t->points.size() == 1 ? input::ACTION_DOWN : input::ACTION_POINTER_DOWN, t->points.size() - 1);
    }
    static void onUp(void *data, wl_proxy *, uint32_t, uint32_t, int32_t id)
    {
        Touch *t = static_cast<Touch *>(data);
        size_t i = t->find(id);
        if (i == t->points.size())
            return;
        t->send(t->points.size() == 1 ? input::ACTION_UP : input::ACTION_POINTER_UP, i);
        t->points.erase(t->points.begin() + i);
    }
    static void onMotion(void *data, wl_proxy *, uint32_t, int32_t id, int32_t x, int32_t y)
    {
        Touch *t = static_cast<Touch *>(data);
        size_t i = t->find(id);
        if (i == t->points.size())
            return;
        t->points[i].x = phoneX(x);
        t->points[i].y = phoneY(y);
        t->send(input::ACTION_MOVED, i);
    }
    static void onFrame(void *, wl_proxy *) {}
    // the compositor took the touch away (e.g. our surface hidden): lift every finger
    static void onCancel(void *data, wl_proxy *)
    {
        Touch *t = static_cast<Touch *>(data);
        while (!t->points.empty()) {
            t->send(t->points.size() == 1 ? input::ACTION_UP : input::ACTION_POINTER_UP, t->points.size() - 1);
            t->points.pop_back();
        }
    }
};

struct Wayland {
    wl_display *display = nullptr;
    wl_proxy *compositor = nullptr, *ivi = nullptr, *shell = nullptr, *surface = nullptr, *seat = nullptr,
             *touchDevice = nullptr;
    Touch *touch = nullptr;
    wl_egl_window *window = nullptr;

    static void onGlobal(void *data, wl_proxy *registry, uint32_t name, const char *iface, uint32_t)
    {
        Wayland *w = static_cast<Wayland *>(data);
        auto bind = [&](const wl_interface &i) {
            return wl_proxy_marshal_constructor(registry, 0 /* bind */, &i, name, i.name, 1u, (void *)0);
        };
        if (!w->compositor && std::strcmp(iface, wl_compositor_interface.name) == 0)
            w->compositor = bind(wl_compositor_interface);
        if (!w->ivi && std::strcmp(iface, wl_ivi_interface.name) == 0)
            w->ivi = bind(wl_ivi_interface);
        if (!w->shell && std::strcmp(iface, wl_ivi_shell_interface.name) == 0)
            w->shell = bind(wl_ivi_shell_interface);
        if (!w->seat && w->touch && std::strcmp(iface, wl_seat_interface.name) == 0) {  // no touch: no seat
            w->seat = bind(wl_seat_interface);  // v1: capabilities only
            static void (*listener[])(void) = { (void (*)(void))onSeatCapabilities };
            wl_proxy_add_listener(w->seat, listener, w);
        }
    }
    static void onSeatCapabilities(void *data, wl_proxy *seat, uint32_t caps)
    {
        Wayland *w = static_cast<Wayland *>(data);
        if (!(caps & 4 /* touch */) || w->touchDevice)
            return;
        w->touchDevice = wl_proxy_marshal_constructor(seat, 2 /* get_touch */, &wl_touch_interface, (void *)0);
        static void (*listener[])(void) = { (void (*)(void))Touch::onDown, (void (*)(void))Touch::onUp,
                                            (void (*)(void))Touch::onMotion, (void (*)(void))Touch::onFrame,
                                            (void (*)(void))Touch::onCancel };
        wl_proxy_add_listener(w->touchDevice, listener, w->touch);
        OPENAUTO_LOG(info) << "[VideoDisplay] touch from the compositor's seat";
    }
    static void onGlobalRemove(void *, wl_proxy *, uint32_t) {}

    bool open(const VideoDisplay::View &view)
    {
        setenv("WL_SEAT_FILTER", "2", 0);  // the vendor libwayland-client then only shows seat 2 (Handwriting)
        display = wl_display_connect(nullptr);
        if (!display) {
            OPENAUTO_LOG(error) << "[VideoDisplay] no Wayland display (XDG_RUNTIME_DIR?)";
            return false;
        }
        wl_proxy *registry = wl_proxy_marshal_constructor(reinterpret_cast<wl_proxy *>(display), 1 /* get_registry */,
                                                          &wl_registry_interface, (void *)0);
        static void (*listener[])(void) = { (void (*)(void))onGlobal, (void (*)(void))onGlobalRemove };
        wl_proxy_add_listener(registry, listener, this);
        wl_display_roundtrip(display);
        wl_display_roundtrip(display);  // the seat's capabilities
        if (!touchDevice && touch)
            OPENAUTO_LOG(error) << "[VideoDisplay] no touch seat";
        if (!compositor || !ivi) {
            OPENAUTO_LOG(error) << "[VideoDisplay] compositor offers no wl_compositor or wl_ivi";
            return false;
        }
        surface = wl_proxy_marshal_constructor(compositor, 0 /* create_surface */, &wl_surface_interface, (void *)0);
        // the compositor manages (and our HMI places) only surfaces registered under a name
        wl_proxy_marshal(ivi, 0 /* register_surface */, surface, view.surface);
        window = wl_egl_window_create(surface, view.width, view.height);
        return window != nullptr;
    }

    // NACHMI_AA_PLACE: as IviShell::place in our HMI: beside the left column (full screen: at 0), 1:1, on top, visible.
    void place()
    {
        if (!shell)
            return;
        wl_proxy *group = wl_proxy_marshal_constructor(shell, 0 /* create_animation_group */,
                                                       &wl_ivi_animation_group_interface, (void *)0);
        auto bezier = [&](uint32_t prop, int a, int b) {
            int fa = a * 256, fb = b * 256;
            wl_proxy_marshal(group, 6 /* animate_cubicbezier2d */, VideoDisplay::kSurfaceName, prop, 0u, 0u,
                             fa / 3, fb / 3, 2 * (fa / 3), 2 * (fb / 3), fa, fb, 0u, 0u);
        };
        bezier(0 /* position */, VideoDisplay::width() == 1920 ? 0 : 288, 0);
        bezier(6 /* size */, VideoDisplay::width(), VideoDisplay::kHeight);
        wl_proxy_marshal(group, 5 /* animate_scalar */, VideoDisplay::kSurfaceName, 1u /* z-order */, 0u, 0u, 100 * 256, 0u, 0u);
        wl_proxy_marshal(group, 5 /* animate_scalar */, VideoDisplay::kSurfaceName, 2u /* opacity */, 0u, 0u, 256, 0u, 0u);
        wl_proxy_marshal(group, 0 /* start */);
        wl_display_flush(display);
        OPENAUTO_LOG(info) << "[VideoDisplay] placed " << VideoDisplay::kSurfaceName << " ourselves";
    }

    // Reads and handles what the compositor sent (touches), without waiting.
    void pump()
    {
        while (wl_display_prepare_read(display) != 0)
            wl_display_dispatch_pending(display);
        wl_display_flush(display);
        pollfd p{ wl_display_get_fd(display), POLLIN, 0 };
        if (poll(&p, 1, 0) > 0)
            wl_display_read_events(display);
        else
            wl_display_cancel_read(display);
        wl_display_dispatch_pending(display);
    }

    void close()
    {
        if (window)
            wl_egl_window_destroy(window);
        if (surface) {
            wl_proxy_marshal(surface, 0 /* destroy */);
            wl_proxy_destroy(surface);
        }
        if (display)
            wl_display_disconnect(display);  // also drops compositor, ivi and shell on the server
        *this = Wayland();
    }
};

struct Gles {
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLContext context = EGL_NO_CONTEXT;
    EGLSurface surface = EGL_NO_SURFACE;
    GLuint program = 0, texture = 0;
    GLint uvAttr = -1, posAttr = -1;
    TexDirectVIVMap texMap = nullptr;
    TexDirectInvalidateVIV texInvalidate = nullptr;

    VideoDisplay::View view;

    bool open(Wayland &wl, const VideoDisplay::View &v)
    {
        view = v;
        display = eglGetDisplay(reinterpret_cast<EGLNativeDisplayType>(wl.display));
        EGLint major = 0, minor = 0;
        if (display == EGL_NO_DISPLAY || !eglInitialize(display, &major, &minor)) {
            OPENAUTO_LOG(error) << "[VideoDisplay] eglInitialize failed";
            return false;
        }
        eglBindAPI(EGL_OPENGL_ES_API);
        const EGLint configAttrs[] = { EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
                                       EGL_BLUE_SIZE, 8, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE };
        EGLConfig config;
        EGLint n = 0;
        if (!eglChooseConfig(display, configAttrs, &config, 1, &n) || n < 1) {
            OPENAUTO_LOG(error) << "[VideoDisplay] no EGL config";
            return false;
        }
        const EGLint contextAttrs[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
        context = eglCreateContext(display, config, EGL_NO_CONTEXT, contextAttrs);
        surface = eglCreateWindowSurface(display, config, reinterpret_cast<EGLNativeWindowType>(wl.window), nullptr);
        if (context == EGL_NO_CONTEXT || surface == EGL_NO_SURFACE || !eglMakeCurrent(display, surface, surface, context)) {
            OPENAUTO_LOG(error) << "[VideoDisplay] EGL context/surface failed: 0x" << std::hex << eglGetError();
            return false;
        }
        return setup();
    }

    // An EGL display, surface and context made elsewhere (the window manager's, on the cluster)
    bool adopt(EGLDisplay d, EGLSurface s, EGLContext c, const VideoDisplay::View &v)
    {
        view = v;
        display = d;
        surface = s;
        context = c;
        adopted = true;
        if (!eglMakeCurrent(display, surface, surface, context)) {
            OPENAUTO_LOG(error) << "[VideoDisplay] eglMakeCurrent on the cluster: 0x" << std::hex << eglGetError();
            return false;
        }
        return setup();
    }

    bool adopted = false;  // not ours to destroy

    bool setup()
    {
        texMap = reinterpret_cast<TexDirectVIVMap>(eglGetProcAddress("glTexDirectVIVMap"));
        texInvalidate = reinterpret_cast<TexDirectInvalidateVIV>(eglGetProcAddress("glTexDirectInvalidateVIV"));
        if (!texMap || !texInvalidate) {
            OPENAUTO_LOG(error) << "[VideoDisplay] no glTexDirectVIVMap";
            return false;
        }
        OPENAUTO_LOG(info) << "[VideoDisplay] EGL " << eglQueryString(display, EGL_VERSION) << ", " << glGetString(GL_RENDERER);

        const char *vs = "attribute vec2 pos; attribute vec2 uv; varying vec2 v;\n"
                         "void main() { gl_Position = vec4(pos, 0.0, 1.0); v = uv; }\n";
        const char *fs = "precision mediump float; varying vec2 v; uniform sampler2D tex;\n"
                         "void main() { gl_FragColor = vec4(texture2D(tex, v).rgb, 1.0); }\n";
        program = glCreateProgram();
        for (auto s : { std::make_pair(GL_VERTEX_SHADER, vs), std::make_pair(GL_FRAGMENT_SHADER, fs) }) {
            GLuint shader = glCreateShader(s.first);
            glShaderSource(shader, 1, &s.second, nullptr);
            glCompileShader(shader);
            GLint ok = 0;
            glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
            if (!ok) {
                char log[512] = "";
                glGetShaderInfoLog(shader, sizeof log, nullptr, log);
                OPENAUTO_LOG(error) << "[VideoDisplay] shader: " << log;
                return false;
            }
            glAttachShader(program, shader);
        }
        glLinkProgram(program);
        glUseProgram(program);
        posAttr = glGetAttribLocation(program, "pos");
        uvAttr = glGetAttribLocation(program, "uv");
        glUniform1i(glGetUniformLocation(program, "tex"), 0);
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        // the main picture is 1:1; the cluster's smaller views are scaled
        const GLint filter = adopted ? GL_LINEAR : GL_NEAREST;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        glViewport(0, 0, view.width, view.height);
        return glGetError() == GL_NO_ERROR;
    }

    // Draws the view's part of a decoded I420 frame (stride x height pixels in memory), 1:1.
    void draw(uint8_t *virt, imx_vpu_phys_addr_t phys, unsigned stride, unsigned height)
    {
        draw(virt, phys, stride, height, ClusterLayout::Rect{ view.x, view.y, view.width, view.height },
             ClusterLayout::Rect{ 0, 0, view.width, view.height }, false);
    }

    // Draws src of the frame into dst of the surface (GL coordinates); clear: the rest of the surface black first
    void draw(uint8_t *virt, imx_vpu_phys_addr_t phys, unsigned stride, unsigned height, const ClusterLayout::Rect &src,
              const ClusterLayout::Rect &dst, bool clear)
    {
        if (clear) {
            glViewport(0, 0, view.width, view.height);
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        glViewport(dst.x, dst.y, dst.w, dst.h);
        GLvoid *logical = virt;
        GLuint physical = static_cast<GLuint>(phys);
        texMap(GL_TEXTURE_2D, stride, height, GL_VIV_I420, &logical, &physical);
        texInvalidate(GL_TEXTURE_2D);
        const float x0 = float(src.x) / stride, x1 = x0 + float(src.w) / stride;
        const float y0 = float(src.y) / height, y1 = y0 + float(src.h) / height;
        const GLfloat pos[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
        const GLfloat uv[] = { x0, y1, x1, y1, x0, y0, x1, y0 };  // row 0 of the frame is the top
        glVertexAttribPointer(posAttr, 2, GL_FLOAT, GL_FALSE, 0, pos);
        glVertexAttribPointer(uvAttr, 2, GL_FLOAT, GL_FALSE, 0, uv);
        glEnableVertexAttribArray(posAttr);
        glEnableVertexAttribArray(uvAttr);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        eglSwapBuffers(display, surface);
    }

    // The cluster's test pattern (Cluster diagnostics) in dst (GL coordinates), the rest black: mid grey, a line
    // every 40 px, a lighter one every 200 px (counted from dst's top left), an accent-blue cross through the middle.
    // Plain scissored clears: no shader of its own. From a photo of the cluster the lines give where its own drawing
    // (the white car arrow) sits in the phone's picture.
    void pattern(const ClusterLayout::Rect &dst)
    {
        glViewport(0, 0, view.width, view.height);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);
        auto fill = [](int x, int y, int w, int h, float r, float g, float b) {
            glScissor(x, y, w, h);
            glClearColor(r, g, b, 1);
            glClear(GL_COLOR_BUFFER_BIT);
        };
        fill(dst.x, dst.y, dst.w, dst.h, 0.45f, 0.47f, 0.50f);
        const int top = dst.y + dst.h;  // GL counts up from the bottom; the grid counts down from the top
        for (int i = 0; i <= dst.w; i += 40)
            i % 200 ? fill(dst.x + i, dst.y, 1, dst.h, 0.30f, 0.32f, 0.35f) : fill(dst.x + i - 1, dst.y, 3, dst.h, 0.85f, 0.87f, 0.90f);
        for (int i = 0; i <= dst.h; i += 40)
            i % 200 ? fill(dst.x, top - i - 1, dst.w, 1, 0.30f, 0.32f, 0.35f) : fill(dst.x, top - i - 2, dst.w, 3, 0.85f, 0.87f, 0.90f);
        fill(dst.x + dst.w / 2 - 2, dst.y, 4, dst.h, 0.16f, 0.62f, 1.0f);
        fill(dst.x, dst.y + dst.h / 2 - 2, dst.w, 4, 0.16f, 0.62f, 1.0f);
        glDisable(GL_SCISSOR_TEST);
        eglSwapBuffers(display, surface);
    }

    void close()
    {
        if (adopted) {  // the window manager's: only let go of it
            if (display != EGL_NO_DISPLAY)
                eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            *this = Gles();
            return;
        }
        if (display != EGL_NO_DISPLAY) {
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            if (surface != EGL_NO_SURFACE)
                eglDestroySurface(display, surface);
            if (context != EGL_NO_CONTEXT)
                eglDestroyContext(display, context);
            eglTerminate(display);
        }
        *this = Gles();
    }
};

// The instrument cluster's picture through the vendor window manager (notes/cluster-display.md, path A): we register as
// its "NAV" client, as the vendor GenKit does (which must not run: the server refuses a second NAV while the first one
// lives), get its EGL surface on /dev/fb2 (Vivante fbdev, full 800x480) and tell it which graphics mode the cluster's
// view wants. Its library is the unit's own, opened at run time (nothing of it is in our build).
struct ClusterSurface {
    struct EglSet {
        EGLDisplay dpy;
        EGLSurface surf;
        EGLContext ctx;
    };
    void *lib = nullptr;
    int (*clientInit)() = nullptr;
    int (*registerCallback)(void (*)(int)) = nullptr;
    int (*registerClient)(const char *) = nullptr;
    int (*createBg)(EglSet *) = nullptr;
    int (*setMode)(EGLSurface, int) = nullptr;
    int (*setVisibility)(EGLSurface, int) = nullptr;
    void (*clientDeinit)() = nullptr;
    EglSet egl{ EGL_NO_DISPLAY, EGL_NO_SURFACE, EGL_NO_CONTEXT };
    int view = -1;  // the view whose mode was set last
    static std::atomic<bool> &allowed()
    {
        static std::atomic<bool> a{ true };  // until the server says otherwise
        return a;
    }
    static void onRendering(int allowedNow)
    {
        if (allowed() != (allowedNow != 0))
            OPENAUTO_LOG(info) << "[cluster] rendering " << (allowedNow ? "allowed" : "not allowed") << " (" << allowedNow << ")";
        allowed() = allowedNow != 0;
    }

    bool open()
    {
        const char *path = std::getenv("NACHMI_AA_WMLIB") ? std::getenv("NACHMI_AA_WMLIB") : "/usr/lib/libWindowManagerLib.so";
        lib = dlopen(path, RTLD_NOW);
        if (!lib) {
            OPENAUTO_LOG(error) << "[cluster] " << dlerror();
            return false;
        }
        bool all = true;
        auto get = [&](auto &fn, const char *name) {
            fn = reinterpret_cast<typename std::remove_reference<decltype(fn)>::type>(dlsym(lib, name));
            if (!fn) {
                OPENAUTO_LOG(error) << "[cluster] " << path << " has no " << name;
                all = false;
            }
        };
        get(clientInit, "WM_ClientInit");
        get(registerCallback, "WM_RenderingAllowed_RegisterCallback");
        get(registerClient, "WM_RegisterNewClient");
        get(createBg, "WM_EGLCreateBGSurface");
        get(setMode, "WM_SetGraphicsMode");
        get(setVisibility, "WM_SetVisibility");
        get(clientDeinit, "WM_ClientDeinit");
        if (!all)
            return false;
        // 2 = the server runs, 1 = the car has no cluster video, 0 = the server is not up yet: up to 20 s
        int r = 0;
        for (int i = 0; i < 40 && (r = clientInit()) == 0; i++)
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        if (r != 2) {
            OPENAUTO_LOG(error) << "[cluster] window manager: " << (r == 1 ? "no cluster video in this car" : "not running")
                                << " (WM_ClientInit " << r << ")";
            return false;
        }
        registerCallback(onRendering);
        r = registerClient("NAV");
        if (r != 2) {
            OPENAUTO_LOG(error) << "[cluster] window manager refused us as NAV (" << r << "): is GenKit running?";
            return false;
        }
        r = createBg(&egl);
        if (r != 1 || egl.surf == EGL_NO_SURFACE) {
            OPENAUTO_LOG(error) << "[cluster] no surface on the cluster (WM_EGLCreateBGSurface " << r << ", EGL 0x"
                                << std::hex << eglGetError() << ")";
            return false;
        }
        OPENAUTO_LOG(info) << "[cluster] NAV client of the window manager, surface on /dev/fb2";
        return true;
    }

    // The cluster's view (774): its graphics mode, then shown or hidden (GenKit's order)
    void apply(int v)
    {
        if (v == view || !setMode)
            return;
        view = v;
        const int mode = ClusterLayout::graphicsMode(v);
        int a = setMode(egl.surf, mode), b = setVisibility(egl.surf, mode != 0);
        OPENAUTO_LOG(info) << "[cluster] view " << v << ": graphics mode " << mode << (mode ? ", visible" : ", hidden")
                           << " (" << a << ", " << b << ")";
    }

    void close()
    {
        if (setVisibility && egl.surf != EGL_NO_SURFACE)
            setVisibility(egl.surf, 0);  // the server sets the cluster back to idle
        if (clientDeinit && egl.surf != EGL_NO_SURFACE)
            clientDeinit();
        // shortcut: the library stays loaded (its threads may still run until the process ends, which it does
        // soon after: one cluster process per phone session)
        *this = ClusterSurface();
        if (lib)
            OPENAUTO_LOG(info) << "[cluster] window manager left";
    }
};

struct Decoder {
    ImxVpuDecoder *vpu = nullptr;
    ImxVpuDMABuffer *bitstream = nullptr;
    std::vector<ImxVpuFramebuffer> framebuffers;
    std::vector<ImxVpuDMABuffer *> buffers;
    ImxVpuFramebufferSizes sizes{};
    bool loaded = false;

    // libimxvpuapi asks for the VPU's minimum plus 5 spare frame buffers (MIN_NUM_FREE_FB_REQUIRED, for GStreamer's
    // queues); only its imx_vpu_dec_check_if_can_decode needs those, not the decoding. At 1080p each takes 3.6 MB of
    // contiguous memory, of which there are about 34 MB (8 fitted on the car).
    static const unsigned kLibSpare = 5;

    // Frame buffers beyond the VPU's minimum. The main picture: 3 (the one on the screen, the one being drawn, one
    // waiting for the drawing thread): 6 at 1080p, 21.9 MB. It had 4 (7, 25.6 MB) until the cluster's decoder needed
    // room (car 2026-12-20: "Physical memory allocation error" with the main picture's 6.8 + 25.6 MB taken; owner chose
    // one frame buffer less over a software decoder). The cluster's: 2 (5 of 0.6 MB at 800x480).
    unsigned extra = 3;

    // the VPU read the stream's SPS: frame buffers for it
    static int onInitialInfo(ImxVpuDecoder *, ImxVpuDecInitialInfo *info, unsigned int, void *data)
    {
        Decoder *d = static_cast<Decoder *>(data);
        d->freeFramebuffers();
        imx_vpu_calc_framebuffer_sizes(info->color_format, info->frame_width, info->frame_height,
                                       info->framebuffer_alignment, info->interlacing, 0, &d->sizes);
        unsigned count = info->min_num_required_framebuffers - kLibSpare + d->extra;
        OPENAUTO_LOG(info) << "[VideoDisplay] stream " << info->frame_width << "x" << info->frame_height << ", "
                           << count << " frame buffers of " << d->sizes.total_size << " bytes, stride "
                           << d->sizes.y_stride << ", height " << d->sizes.aligned_frame_height;
        d->framebuffers.resize(count);
        for (unsigned i = 0; i < count; i++) {
            ImxVpuDMABuffer *b = imx_vpu_dma_buffer_allocate(imx_vpu_dec_get_default_allocator(), d->sizes.total_size,
                                                             info->framebuffer_alignment, 0);
            if (!b) {
                OPENAUTO_LOG(error) << "[VideoDisplay] frame buffer " << i << " not allocated (contiguous memory)";
                d->framebuffers.resize(i);
                return 0;
            }
            d->buffers.push_back(b);
            imx_vpu_fill_framebuffer_params(&d->framebuffers[i], &d->sizes, b, nullptr);
        }
        return imx_vpu_dec_register_framebuffers(d->vpu, d->framebuffers.data(), count) == IMX_VPU_DEC_RETURN_CODE_OK;
    }

    // libimxvpuapi counts its users of the VPU without a lock; the main picture and the cluster's open and close on
    // threads of their own
    static std::mutex &vpuLock()
    {
        static std::mutex m;
        return m;
    }

    bool open()
    {
        std::lock_guard<std::mutex> lock(vpuLock());
        if (imx_vpu_dec_load() != IMX_VPU_DEC_RETURN_CODE_OK) {
            OPENAUTO_LOG(error) << "[VideoDisplay] VPU firmware not loaded";
            return false;
        }
        loaded = true;
        size_t size;
        unsigned int alignment;
        imx_vpu_dec_get_bitstream_buffer_info(&size, &alignment);
        bitstream = imx_vpu_dma_buffer_allocate(imx_vpu_dec_get_default_allocator(), size, alignment, 0);
        if (!bitstream) {
            OPENAUTO_LOG(error) << "[VideoDisplay] no bitstream buffer of " << size << " bytes (contiguous memory)";
            return false;
        }
        OPENAUTO_LOG(info) << "[VideoDisplay] bitstream buffer of " << size << " bytes";
        ImxVpuDecOpenParams params{};
        params.codec_format = IMX_VPU_CODEC_FORMAT_H264;
        params.enable_frame_reordering = 0;  // baseline profile has no B frames: every frame out at once
        ImxVpuDecReturnCodes r = imx_vpu_dec_open(&vpu, &params, bitstream, onInitialInfo, this);
        if (r != IMX_VPU_DEC_RETURN_CODE_OK) {
            OPENAUTO_LOG(error) << "[VideoDisplay] imx_vpu_dec_open: " << imx_vpu_dec_error_string(r);
            vpu = nullptr;
            return false;
        }
        return true;
    }

    void freeFramebuffers()
    {
        for (ImxVpuDMABuffer *b : buffers)
            imx_vpu_dma_buffer_deallocate(b);
        buffers.clear();
        framebuffers.clear();
    }

    void close()
    {
        std::lock_guard<std::mutex> lock(vpuLock());
        if (vpu)
            imx_vpu_dec_close(vpu);
        freeFramebuffers();
        if (bitstream)
            imx_vpu_dma_buffer_deallocate(bitstream);
        if (loaded)
            imx_vpu_dec_unload();
        *this = Decoder();
    }
};

// SPS (7) and PPS (8) only: the phone's codec configuration, sent on its own before the first frame
bool onlyParameterSets(const std::vector<uint8_t> &d)
{
    bool any = false;
    for (size_t i = 0; i + 3 < d.size(); i++)
        if (d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1) {
            int type = d[i + 3] & 0x1f;
            if (type != 7 && type != 8)
                return false;
            any = true;
        }
    return any;
}

}  // namespace

VideoDisplay::VideoDisplay(Pointer capture, TouchSink touch) : capture_(std::move(capture)), touch_(std::move(touch)) {}

VideoDisplay::VideoDisplay(const ClusterLayout &layout, int fps)
    : fixed_(View{ ClusterLayout::kSurfaceName, ClusterLayout::kWidth, ClusterLayout::kHeight, 0, 0 }), fps_(fps),
      cluster_(true), layout_(layout)
{
}

VideoDisplay::View VideoDisplay::view() const
{
    if (fixed_.surface)
        return fixed_;
    return View{ kSurfaceName, width(), kHeight, (kVideoWidth - width()) / 2, (kVideoHeight - kHeight) / 2 };
}

VideoDisplay::~VideoDisplay()
{
    stop();
}

bool VideoDisplay::init()
{
    if (capture_)
        capture_->init();
    std::lock_guard<std::mutex> lock(mutex_);
    if (thread_.joinable())
        return true;
    stopping_ = false;
    queue_.clear();
    thread_ = std::thread(&VideoDisplay::run, this);
    return true;
}

void VideoDisplay::write(aasdk::messenger::Timestamp::ValueType timestamp, const aasdk::common::DataConstBuffer &buffer)
{
    if (capture_)
        capture_->write(timestamp, buffer);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        // the phone does not wait for the decoder (each frame is acked at once): a decode thread stuck for 10 s would
        // fill the RAM. shortcut: dropped frames spoil the picture until the next IDR (the phone sends one only at
        // the start), but it is lost by then anyway; a stall here needs looking into (log line below).
        if (queue_.size() >= 300) {
            OPENAUTO_LOG(error) << "[nachmi-aa] video decoder stalled: " << queue_.size() << " frames dropped";
            queue_.clear();
        }
        queue_.emplace_back(buffer.cdata, buffer.cdata + buffer.size);
    }
    wake_.notify_one();
}

void VideoDisplay::stop()
{
    if (capture_)
        capture_->stop();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_one();
    if (thread_.joinable() && thread_.get_id() != std::this_thread::get_id())
        thread_.join();
}

bool VideoDisplay::touchInVideo()
{
    static const bool video = std::getenv("NACHMI_AA_TOUCH") && std::strcmp(std::getenv("NACHMI_AA_TOUCH"), "video") == 0;
    return video;
}

QRect VideoDisplay::touchscreen()
{
    return touchInVideo() ? QRect(0, 0, kVideoWidth, kVideoHeight) : QRect(0, 0, width(), kHeight);
}

// 60 fps (owner, 2026-12-20): a 1080p decode takes ~9.5 ms (car run 2026-12-16), well inside 16.7 ms. Smooth only
// with the panel at 60 Hz (Developer settings, PanelRate); at the vendor's 49.65 Hz some frames are never shown.
sink::VideoFrameRateType VideoDisplay::getVideoFPS() const { return fps_ == 30 ? sink::VIDEO_FPS_30 : sink::VIDEO_FPS_60; }
sink::VideoCodecResolutionType VideoDisplay::getVideoResolution() const
{
    return fixed_.surface ? sink::VIDEO_800x480 : sink::VIDEO_1920x1080;
}

size_t VideoDisplay::getScreenDPI() const
{
    const char *dpi = std::getenv("NACHMI_AA_DPI");
    return dpi && std::atoi(dpi) > 0 ? std::atoi(dpi) : 240;
}

void VideoDisplay::run()
{
    Touch touch{ touch_, {} };
    Wayland wl;
    wl.touch = touch_ ? &touch : nullptr;
    const View v = view();  // the main picture's width can change between sessions
    Gles gl;
    Decoder dec;
    // tests: NACHMI_AA_NOGL=1 skips EGL (decode only), NACHMI_AA_NOVPU=1 skips the decoder (frames dropped)
    auto flag = [](const char *name) { return std::getenv(name) && std::strcmp(std::getenv(name), "1") == 0; };
    const bool noGl = flag("NACHMI_AA_NOGL"), noVpu = flag("NACHMI_AA_NOVPU");
    ClusterSurface cs;
    if (cluster_)
        setenv("FB_MULTI_BUFFER", "3", 1);  // as genkit.service: fb2 keeps its memory (three pages, 800x1440)
    bool up = cluster_ ? cs.open() && (noGl || gl.adopt(cs.egl.dpy, cs.egl.surf, cs.egl.ctx, v))
                       : wl.open(v) && (noGl || gl.open(wl, v));
    if (cluster_ && up && !noVpu) {
        // the cluster's decoder: buffers for 800x480, and only once the main picture has its frame buffers (`go`), so
        // the contiguous memory left over is ours and the main picture never goes without; frames queue meanwhile
        imx_vpu_dec_set_max_frame_size(ClusterLayout::kWidth, ClusterLayout::kHeight);
        dec.extra = 2;
        std::unique_lock<std::mutex> lock(mutex_);
        if (!go_)
            OPENAUTO_LOG(info) << "[cluster] waiting for the main picture's decoder";
        wake_.wait(lock, [this] { return stopping_ || go_; });
    }
    up = up && (noVpu || dec.open());
    if (!up)
        OPENAUTO_LOG(error) << "[VideoDisplay] not shown; frames are dropped";
    // NACHMI_AA_NODRAW=1: decode only (tests: tells the decoder's problems from the drawing's)
    const bool noDraw = flag("NACHMI_AA_NODRAW") || noGl;
    bool place = up && !fixed_.surface && std::getenv("NACHMI_AA_PLACE") && std::strcmp(std::getenv("NACHMI_AA_PLACE"), "1") == 0;

    // Two threads (car 2026-12-20, 60 fps: only ~82 % of the decoded frames were shown): this one draws and talks to
    // the compositor (touches), a second one decodes. One after the other, an 11 ms decode and a swap that waits for
    // the compositor's next frame did not fit in 16.7 ms, so frames piled up and were skipped. Now the decoder hands
    // its frames over in order (`ready`) and this thread draws one per pass, a swap being about one refresh. Up to
    // kWaiting wait (car 17:48: ~14 % of the frames came in bursts under 8 ms and drawing only the newest skipped as
    // many; the Maps re-centre looked choppy); more than that and the oldest is skipped, so the delay stays small.
    // Frame buffers go back to the VPU only on the decoder's thread (`giveBack`), before its next decode.
    size_t decoded = 0, skipped = 0, errors = 0;
    double decodeMs = 0;
    std::atomic<size_t> drawn{ 0 };
    std::vector<uint8_t> config;  // SPS/PPS, given to the VPU with the next frame
    // One encoded frame to the VPU; the decoded frame, if one came out
    auto decodeOne = [&](std::vector<uint8_t> &frame) -> ImxVpuFramebuffer * {
        if (decoded == 0)
            OPENAUTO_LOG(info) << "[VideoDisplay] decoding " << frame.size() << " bytes, first NAL type "
                               << (frame.size() > 4 ? frame[4] & 0x1f : -1);
        if (onlyParameterSets(frame)) {
            config.insert(config.end(), frame.begin(), frame.end());
            return nullptr;
        }
        if (!config.empty()) {
            frame.insert(frame.begin(), config.begin(), config.end());
            config.clear();
        }
        ImxVpuEncodedFrame in{};
        in.data = frame.data();
        in.data_size = frame.size();
        unsigned int output = 0;
        auto t0 = std::chrono::steady_clock::now();
        imx_vpu_dec_set_codec_data(dec.vpu, nullptr, 0);
        ImxVpuDecReturnCodes r = imx_vpu_dec_decode(dec.vpu, &in, &output);
        decodeMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (r != IMX_VPU_DEC_RETURN_CODE_OK) {
            if (errors++ < 10)
                OPENAUTO_LOG(error) << "[VideoDisplay] decode: " << imx_vpu_dec_error_string(r);
            return nullptr;
        }
        if (output & IMX_VPU_DEC_OUTPUT_CODE_VIDEO_PARAMS_CHANGED)
            OPENAUTO_LOG(error) << "[VideoDisplay] stream parameters changed (not handled)";
        if (!(output & IMX_VPU_DEC_OUTPUT_CODE_DECODED_FRAME_AVAILABLE))
            return nullptr;
        ImxVpuRawFrame raw;
        imx_vpu_dec_get_decoded_frame(dec.vpu, &raw);
        if (decoded++ == 0) {
            OPENAUTO_LOG(info) << "[VideoDisplay] " << v.surface << ": first frame decoded";
            if (!cluster_)
                ClusterPipe::mainReady(true);  // its frame buffers are in: the cluster's decoder may take the rest
        }
        if (decoded % 300 == 0)
            OPENAUTO_LOG(info) << "[VideoDisplay] " << v.surface << ": " << decoded << " decoded, " << drawn
                               << " drawn, " << skipped << " skipped, " << decodeMs / decoded << " ms per decode";
        return raw.framebuffer;
    };

    if (cluster_) {
        // The cluster's picture on one thread: decode what has come, draw only the newest. So it holds at most two
        // frame buffers beyond the VPU's minimum (the one on the cluster, the newest decoded): dec.extra 2. The
        // cluster refreshes at 25 Hz, the phone sends 30 fps: some frames are never drawn.
        ImxVpuFramebuffer *shown = nullptr, *newest = nullptr;
        // the view's part of a frame, drawn before its mode is set (no old picture shows); nothing while the cluster
        // shows no map or the window manager gives the screen to someone else (the rear camera)
        auto drawFrame = [&](ImxVpuFramebuffer *fb, int view) {
            ClusterLayout::Rect src{}, dst{};
            if (layout_.area(view, &src, &dst) && ClusterSurface::allowed()) {
                uint8_t *virt = imx_vpu_dma_buffer_map(fb->dma_buffer, IMX_VPU_MAPPING_FLAG_READ);
                gl.draw(virt, imx_vpu_dma_buffer_get_physical_address(fb->dma_buffer), fb->y_stride,
                        dec.sizes.aligned_frame_height, src, dst, true);
                imx_vpu_dma_buffer_unmap(fb->dma_buffer);
            }
            cs.apply(view);
        };
        int lastPicture = 0;
        bool stale = false;  // the cluster shows the test pattern or nothing, not the last frame
        for (;;) {
            std::vector<uint8_t> frame;
            bool more = false;
            {
                // at least every 200 ms, so a change of the picture (Cluster diagnostics) shows while the phone sends
                // nothing (a still map). system_clock: steady_clock waits need glibc 2.30, the unit has 2.18
                std::unique_lock<std::mutex> lock(mutex_);
                wake_.wait_until(lock, std::chrono::system_clock::now() + std::chrono::milliseconds(200),
                                 [this] { return stopping_ || !queue_.empty(); });
                if (stopping_)
                    break;
                if (!queue_.empty()) {
                    frame = std::move(queue_.front());
                    queue_.pop_front();
                    more = !queue_.empty();
                }
            }
            if (!up || noVpu)
                continue;
            if (!frame.empty())
                if (ImxVpuFramebuffer *fb = decodeOne(frame)) {
                    if (newest) {
                        imx_vpu_dec_mark_framebuffer_as_displayed(dec.vpu, newest);
                        skipped++;
                    }
                    newest = fb;
                }
            if (more || noDraw)
                continue;
            const int view = clusterView_, picture = clusterPicture_;
            if (picture != lastPicture) {
                OPENAUTO_LOG(info) << "[cluster] picture " << (picture == 1 ? "test pattern" : picture == 2 ? "none" : "map");
                lastPicture = picture;
            }
            if (picture != 0) {
                // the test pattern or nothing; the phone's frames are still decoded (the newest kept, for going back)
                if (newest) {
                    if (shown)
                        imx_vpu_dec_mark_framebuffer_as_displayed(dec.vpu, shown);
                    shown = newest;
                    newest = nullptr;
                }
                ClusterLayout::Rect src{}, dst{};
                if (picture == 1 && layout_.area(view, &src, &dst) && ClusterSurface::allowed())
                    gl.pattern(dst);
                cs.apply(picture == 1 ? view : 0);
                stale = true;
                continue;
            }
            if (!newest) {
                if (shown && stale) {  // back from a test with a still map: the last frame again
                    drawFrame(shown, view);
                    stale = false;
                }
                continue;
            }
            drawFrame(newest, view);
            stale = false;
            if (shown)
                imx_vpu_dec_mark_framebuffer_as_displayed(dec.vpu, shown);
            shown = newest;
            newest = nullptr;
            if (drawn++ == 0)
                OPENAUTO_LOG(info) << "[VideoDisplay] " << v.surface << ": first frame on the screen";
        }
        OPENAUTO_LOG(info) << "[VideoDisplay] " << v.surface << " stop: " << decoded << " decoded, " << drawn
                           << " drawn, " << skipped << " skipped";
        gl.close();
        dec.close();
        cs.close();
        return;
    }

    std::mutex fm;
    std::condition_variable fcv;
    // frames that may wait for the drawing thread: the frame buffers beyond the VPU's minimum less the one being
    // drawn and the one still on the screen (dec.extra 3: 1; it was 2 with 4)
    const size_t kWaiting = dec.extra - 2;
    std::deque<ImxVpuFramebuffer *> ready;  // decoded, not drawn yet, oldest first
    std::vector<ImxVpuFramebuffer *> giveBack;
    bool decoderDone = false;

    std::thread decoder([&]() {
        for (;;) {
            std::vector<uint8_t> frame;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                wake_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
                if (stopping_)
                    break;
                frame = std::move(queue_.front());
                queue_.pop_front();
            }
            if (!up || noVpu)
                continue;
            {
                std::lock_guard<std::mutex> lock(fm);
                for (ImxVpuFramebuffer *fb : giveBack)
                    imx_vpu_dec_mark_framebuffer_as_displayed(dec.vpu, fb);
                giveBack.clear();
            }
            ImxVpuFramebuffer *decodedFb = decodeOne(frame);
            if (!decodedFb)
                continue;
            if (noDraw) {
                imx_vpu_dec_mark_framebuffer_as_displayed(dec.vpu, decodedFb);
            } else {
                ImxVpuFramebuffer *old = nullptr;
                {
                    std::lock_guard<std::mutex> lock(fm);
                    ready.push_back(decodedFb);
                    if (ready.size() > kWaiting) {  // the drawing is too far behind: the oldest waiting is skipped
                        old = ready.front();
                        ready.pop_front();
                    }
                }
                fcv.notify_one();
                if (old) {
                    imx_vpu_dec_mark_framebuffer_as_displayed(dec.vpu, old);
                    skipped++;
                }
            }
        }
        std::lock_guard<std::mutex> lock(fm);
        decoderDone = true;
        fcv.notify_one();
    });

    ImxVpuFramebuffer *shown = nullptr;  // on the screen now: back to the VPU once the next one is
    for (;;) {
        ImxVpuFramebuffer *fb = nullptr;
        {
            std::unique_lock<std::mutex> lock(fm);
            // touches come between frames too: look at the compositor at least every 10 ms
            // (system_clock: a steady_clock wait needs pthread_cond_clockwait, glibc 2.30; the unit has 2.18)
            fcv.wait_until(lock, std::chrono::system_clock::now() + std::chrono::milliseconds(10),
                           [&] { return decoderDone || !ready.empty(); });
            if (decoderDone)
                break;
            if (!ready.empty()) {
                fb = ready.front();
                ready.pop_front();
            }
        }
        if (up)
            wl.pump();
        if (!fb)
            continue;
        uint8_t *virt = imx_vpu_dma_buffer_map(fb->dma_buffer, IMX_VPU_MAPPING_FLAG_READ);
        gl.draw(virt, imx_vpu_dma_buffer_get_physical_address(fb->dma_buffer), fb->y_stride, dec.sizes.aligned_frame_height);
        imx_vpu_dma_buffer_unmap(fb->dma_buffer);
        {
            std::lock_guard<std::mutex> lock(fm);
            if (shown)
                giveBack.push_back(shown);
        }
        shown = fb;
        if (drawn++ == 0) {
            OPENAUTO_LOG(info) << "[VideoDisplay] " << v.surface << ": first frame on the screen";
            if (place)
                wl.place();
        }
    }
    decoder.join();

    OPENAUTO_LOG(info) << "[VideoDisplay] " << v.surface << " stop: " << decoded << " decoded, " << drawn << " drawn, " << skipped << " skipped";
    gl.close();
    dec.close();
    ClusterPipe::mainReady(false);
    wl.close();
}

