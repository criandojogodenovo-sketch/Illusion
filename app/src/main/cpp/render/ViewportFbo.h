#pragma once

#include <GLES3/gl3.h>
#include "render/GlDebug.h"
#include "render/SceneScale.h"

namespace vv {

// One single-sample target, only while scaling the Compose 3D viewport.
// Camera projection, touch, native gizmos and all UI stay in surface pixels.
class ViewportFbo {
public:
    void invalidate() {
        release();
        rejected_ = {};
        maxDimension_ = 0;
        plannedMode_ = 0;
    }

    scene_scale::Plan plan(scene_scale::Size viewport, int mode) {
        if (maxDimension_ == 0) {
            glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &maxDimension_);
            GLint viewportDims[2] = {};
            glGetIntegerv(GL_MAX_VIEWPORT_DIMS, viewportDims);
            maxDimension_ = std::min({maxDimension_, viewportDims[0], viewportDims[1]});
            GLint samples = 0;
            glGetIntegerv(GL_SAMPLES, &samples); // default EGL framebuffer is bound
            GLint colorType = 0, encoding = 0;
            glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_BACK,
                                                   GL_FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE, &colorType);
            glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_BACK,
                                                   GL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING, &encoding);
            // Scaled glBlitFramebuffer cannot write a multisampled buffer.
            // Do not silently change the color path on a non-linear/integer
            // EGL back buffer or a target that cannot report those attributes.
            if (samples > 0 || maxDimension_ < 1 || colorType != GL_UNSIGNED_NORMALIZED ||
                encoding != GL_LINEAR) {
                maxDimension_ = -1;
            }
        }
        if (plannedViewport_ != viewport || plannedMode_ != mode) {
            plannedMode_ = mode;
            plannedViewport_ = viewport;
            planned_ = scene_scale::plan(viewport, mode, maxDimension_);
        }
        return planned_;
    }

    bool begin(scene_scale::Size size) {
        if (size.width < 1 || size.height < 1 || size == rejected_) return false;
        if (size_ != size) {
            release(); // Do not hold two large allocations during a resize.
            glGenFramebuffers(1, &fbo_);
            if (fbo_) gldbg::onCreated(gldbg::Kind::Fbo, 1);
            glGenRenderbuffers(1, &color_);
            glGenRenderbuffers(1, &depth_);
            if (!fbo_ || !color_ || !depth_) return reject(size);
            glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
            glBindRenderbuffer(GL_RENDERBUFFER, color_);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, size.width, size.height);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                      GL_RENDERBUFFER, color_);
            glBindRenderbuffer(GL_RENDERBUFFER, depth_);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, size.width, size.height);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                      GL_RENDERBUFFER, depth_);
            glBindRenderbuffer(GL_RENDERBUFFER, 0);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
                return reject(size);
            }
            size_ = size;
            rejected_ = {};
        } else {
            glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
        }
        glDisable(GL_SCISSOR_TEST);
        glViewport(0, 0, size.width, size.height);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        return true;
    }

    void present(int x, int y, scene_scale::Size viewport) const {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glDisable(GL_SCISSOR_TEST);
        glBlitFramebuffer(0, 0, size_.width, size_.height,
                          x, y, x + viewport.width, y + viewport.height,
                          GL_COLOR_BUFFER_BIT, GL_LINEAR);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    void release() {
        if (depth_) glDeleteRenderbuffers(1, &depth_);
        if (color_) glDeleteRenderbuffers(1, &color_);
        if (fbo_) {
            glDeleteFramebuffers(1, &fbo_);
            gldbg::onDestroyed(gldbg::Kind::Fbo, 1);
        }
        fbo_ = color_ = depth_ = 0;
        size_ = {};
    }

private:
    bool reject(scene_scale::Size size) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        release();
        rejected_ = size;
        // Report allocation failure via telemetry; consume this operation's
        // GL error so the fallback does not count it again every frame.
        (void)glGetError();
        return false;
    }

    GLuint fbo_ = 0, color_ = 0, depth_ = 0;
    GLint maxDimension_ = 0;
    scene_scale::Size size_, rejected_;
    scene_scale::Size plannedViewport_;
    int plannedMode_ = 0;
    scene_scale::Plan planned_;
};

} // namespace vv
