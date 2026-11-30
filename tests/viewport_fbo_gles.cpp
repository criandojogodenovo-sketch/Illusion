// Standalone real-driver test (e.g. Linux Mesa):
// c++ -std=c++17 -Iapp/src/main/cpp tests/viewport_fbo_gles.cpp -lEGL -lGLESv2 -o /tmp/viewport_fbo
// EGL_PLATFORM=surfaceless /tmp/viewport_fbo
#include <EGL/egl.h>
#include <cassert>
#include <cstdio>
#include "render/ViewportFbo.h"

int main() {
    using namespace vv;
    using namespace vv::scene_scale;
    const Size viewport{1152, 640};
    assert((scene_scale::plan(viewport, 50, 4096).size == Size{576, 320}));
    assert((scene_scale::plan(viewport, 75, 4096).size == Size{864, 480}));
    assert(scene_scale::plan(viewport, 100, 4096).size == viewport);
    assert((scene_scale::plan(viewport, 125, 4096).size == Size{1440, 800}));
    assert((scene_scale::plan(viewport, 150, 4096).size == Size{1728, 960}));
    assert((scene_scale::plan(viewport, 200, 4096).size == Size{2304, 1280}));
    assert((scene_scale::plan(viewport, -1080, 4096).size == Size{1944, 1080}));
    assert((scene_scale::plan(viewport, -1440, 4096).size == Size{2592, 1440}));
    const auto limited = scene_scale::plan({2000, 500}, 200, 800);
    assert((limited.limited && limited.size == Size{800, 200}));
    assert(scene_scale::plan({8000, 4000}, 200, 16384).limited);
    assert(scene_scale::plan({}, 200, 800).size.width == 0);
    assert(scene_scale::plan(viewport, 1, 800).size.width == 0);

    Meter meter;
    meter.frame = {100, viewport, viewport};
    for (int i = 0; i <= 32; ++i) meter.present(5.0 + i / 60.0);
    assert(meter.fps == 60.0f && meter.baseline == 60.0f);
    meter.frame = {50, viewport, {576, 320}, true};
    meter.present(5.6);
    assert(meter.fps == 0.0f && meter.baseline == 60.0f);
    for (int i = 1; i <= 17; ++i) meter.present(5.6 + i / 30.0);
    assert(meter.fps == 30.0f && meter.baseline == 60.0f);
    meter.frame = {};
    meter.present(6.3);
    assert(meter.fps == 0.0f && meter.baseline == 0.0f);

    const EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint major = 0, minor = 0;
    assert(eglInitialize(display, &major, &minor));
    assert(eglBindAPI(EGL_OPENGL_ES_API));
    const EGLint cfgAttrs[] = {
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 24, EGL_NONE,
    };
    EGLConfig config{};
    EGLint count = 0;
    assert(eglChooseConfig(display, cfgAttrs, &config, 1, &count) && count == 1);
    const EGLint surfAttrs[] = {EGL_WIDTH, 128, EGL_HEIGHT, 96, EGL_NONE};
    const EGLint ctxAttrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    const EGLSurface surface = eglCreatePbufferSurface(display, config, surfAttrs);
    const EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, ctxAttrs);
    assert(eglMakeCurrent(display, surface, surface, context));

    ViewportFbo fbo;
    const Size drawRect{80, 48};
    const auto paint = [&](int mode) {
        glClearColor(0, 0, 1, 1); // untouched default framebuffer is blue
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        const auto plan = fbo.plan(drawRect, mode);
        assert(fbo.begin(plan.size));
        GLint activeFbo = 0, vp[4] = {};
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &activeFbo);
        glGetIntegerv(GL_VIEWPORT, vp);
        assert(activeFbo > 0 && vp[0] == 0 && vp[1] == 0);
        assert(vp[2] == plan.size.width && vp[3] == plan.size.height);
        glClearColor(1, 0, 0, 1); // only the populated FBO pixels are red
        glClear(GL_COLOR_BUFFER_BIT);
        fbo.present(11, 17, drawRect);
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &activeFbo);
        assert(activeFbo == 0);
        unsigned char outside[4], bottomLeft[4], topRight[4];
        glReadPixels(10, 17, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, outside);
        glReadPixels(11, 17, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, bottomLeft);
        glReadPixels(90, 64, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, topRight);
        assert(outside[0] == 0 && outside[2] == 255);
        assert(bottomLeft[0] == 255 && bottomLeft[2] == 0);
        assert(topRight[0] == 255 && topRight[2] == 0);
        assert(glGetError() == GL_NO_ERROR);
        std::printf("mode %d: FBO %dx%d -> 80x48; exact destination/edges verified\n",
                    mode, plan.size.width, plan.size.height);
    };
    for (int mode : {50, 75, 125, 150, 200, -1080, -1440}) paint(mode);
    fbo.invalidate();
    paint(125);
    fbo.invalidate();
    assert(gldbg::createdOf(gldbg::Kind::Fbo) == gldbg::destroyedOf(gldbg::Kind::Fbo));

    const EGLint msaaAttrs[] = {
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_SAMPLE_BUFFERS, 1, EGL_SAMPLES, 4, EGL_NONE,
    };
    EGLConfig msaaConfig{};
    if (eglChooseConfig(display, msaaAttrs, &msaaConfig, 1, &count) && count > 0) {
        const EGLSurface multisampled = eglCreatePbufferSurface(display, msaaConfig, surfAttrs);
        const EGLContext msaaContext = eglCreateContext(display, msaaConfig, EGL_NO_CONTEXT, ctxAttrs);
        assert(eglMakeCurrent(display, multisampled, multisampled, msaaContext));
        assert(fbo.plan(drawRect, 50).size == Size{});
        assert(glGetError() == GL_NO_ERROR);
        std::puts("MSAA EGL back buffer rejected without a blit");
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        eglDestroyContext(display, msaaContext);
        eglDestroySurface(display, multisampled);
    }
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(display, context);
    eglDestroySurface(display, surface);
    eglTerminate(display);
}
