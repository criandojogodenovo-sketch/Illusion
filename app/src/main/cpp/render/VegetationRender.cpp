// render/VegetationRender.cpp — o RENDER DA VEGETAÇÃO (1.2.9 · ADR-006).
//
// Um quadro por TIC = um glBufferSubData (as plantas do vegPlant — ≤ 512
// × 16 B) + UM glDrawArraysInstanced(TRIANGLE_STRIP, 0, 4, count) — o
// MESMO molde do ParticleRenderer (o canto divisor 0, a planta divisor
// 1). O estado GL: o passe OPAQUE (blend OFF, depth write ON — o
// descarte dura do FS é o MASK; o CULL desliga — o billboard encara a
// câmara dos dois lados) e a REPOSIÇÃO da casa no fim.
#include "render/VegetationRender.h"
#include "render/VegetationShader.h"   // o GLSL (o billboard + o vento)
#include "render/GlDebug.h"
#include "platform/Log.h"
#include <GLES3/gl3.h>

namespace vv {

namespace {

// o MESMO molde do RopeRender.cpp (cada renderer é autónomo)
u32 compileShader(u32 type, const char* src) {
    const u32 sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    i32 ok = GL_FALSE;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[512];
        glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
        LOGE("VegetationRender: falha ao compilar shader: %s", log);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

// os 4 cantos do quad [-1,1]² (TRIANGLE_STRIP — o MESMO do ParticleRenderer)
constexpr f32 kCorners[4 * 2] = {
    -1.0f, -1.0f,
     1.0f, -1.0f,
    -1.0f,  1.0f,
     1.0f,  1.0f,
};

// o scratch do upload (o teto do plantio — nunca realoca em runtime)
veg::VegInstance sPlants[VegetationRender::kMaxPlants];

} // namespace

bool VegetationRender::init() {
    const u32 vs = compileShader(GL_VERTEX_SHADER, veg::kVertexSrc);
    const u32 fs = compileShader(GL_FRAGMENT_SHADER, veg::kFragmentSrc);
    if (!vs || !fs) {
        // 1.2.14 (Bloco B): a causa viaja no renderer
        std::snprintf(errBuf_, sizeof(errBuf_),
                      "o shader da vegetação não compilou (%s — o detalhe "
                      "está no engine.log)",
                      !vs ? "vertex" : "fragment");
        return false;
    }
    prog_ = glCreateProgram();
    glAttachShader(prog_, vs);
    glAttachShader(prog_, fs);
    glLinkProgram(prog_);
    glDeleteShader(vs);
    glDeleteShader(fs);
    i32 ok = GL_FALSE;
    glGetProgramiv(prog_, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[512];
        glGetProgramInfoLog(prog_, sizeof(log), nullptr, log);
        LOGE("VegetationRender: falha ao linkar programa: %s", log);
        std::snprintf(errBuf_, sizeof(errBuf_),
                      "o programa da vegetação não ligou (o detalhe está "
                      "no engine.log)");
        return false;
    }
    locVP_ = glGetUniformLocation(prog_, "uVP");
    locEye_ = glGetUniformLocation(prog_, "uEye");
    locSize_ = glGetUniformLocation(prog_, "uSize");
    locSway_ = glGetUniformLocation(prog_, "uSway");
    locWindDir_ = glGetUniformLocation(prog_, "uWindDir");
    locWindStrength_ = glGetUniformLocation(prog_, "uWindStrength");
    locWindGust_ = glGetUniformLocation(prog_, "uWindGust");
    locWindNoise_ = glGetUniformLocation(prog_, "uWindNoise");
    locTime_ = glGetUniformLocation(prog_, "uTime");
    locColor_ = glGetUniformLocation(prog_, "uColor");
    locTrunkCol_ = glGetUniformLocation(prog_, "uTrunkCol");
    locKind_ = glGetUniformLocation(prog_, "uKind");
    // o canto do quad (loc 0) + as plantas (loc 1, divisor 1 — o MESMO
    // par de buffers do ParticleRenderer)
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vboCorner_);
    glGenBuffers(1, &vboPlants_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vboCorner_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kCorners), kCorners, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(f32),
                          reinterpret_cast<const void*>(0));
    glBindBuffer(GL_ARRAY_BUFFER, vboPlants_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(sPlants), nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 4 * sizeof(f32),
                          reinterpret_cast<const void*>(0));
    glVertexAttribDivisor(1, 1);
    glBindVertexArray(0);
    gldbg::onCreated(gldbg::Kind::Program, 1);
    gldbg::onCreated(gldbg::Kind::Vao, 1);
    gldbg::onCreated(gldbg::Kind::Buffer, 2);
    LOGI("VegetationRender: pronto (1 draw instanciado por TIC de vegetação)");
    return true;
}

void VegetationRender::destroy() {
    if (vboPlants_) { glDeleteBuffers(1, &vboPlants_); vboPlants_ = 0;
                      gldbg::onDestroyed(gldbg::Kind::Buffer, 1); }
    if (vboCorner_) { glDeleteBuffers(1, &vboCorner_); vboCorner_ = 0;
                      gldbg::onDestroyed(gldbg::Kind::Buffer, 1); }
    if (vao_) { glDeleteVertexArrays(1, &vao_); vao_ = 0;
                gldbg::onDestroyed(gldbg::Kind::Vao, 1); }
    if (prog_) { glDeleteProgram(prog_); prog_ = 0;
                 gldbg::onDestroyed(gldbg::Kind::Program, 1); }
    locVP_ = locEye_ = locSize_ = locSway_ = -1;
    locWindDir_ = locWindStrength_ = locWindGust_ = locWindNoise_ = -1;
    locTime_ = locColor_ = locTrunkCol_ = locKind_ = -1;
    vertexCount_ = 0;
}

DrawStats VegetationRender::draw(const Params& p) {
    DrawStats st;
    if (!ok() || !p.vp || !p.plants || p.count == 0) {
        return st;
    }
    u32 n = p.count;
    if (n > kMaxPlants) {
        n = kMaxPlants;   // o TETO por área (a defesa do draw — nunca falha)
    }
    for (u32 i = 0; i < n; ++i) {
        sPlants[i] = p.plants[i];
    }
    glUseProgram(prog_);
    if (locVP_ >= 0) {
        glUniformMatrix4fv(locVP_, 1, GL_FALSE, p.vp);
    }
    if (locEye_ >= 0) {
        glUniform3f(locEye_, p.eye[0], p.eye[1], p.eye[2]);
    }
    if (locSize_ >= 0) {
        glUniform2f(locSize_, p.sizeW, p.sizeH);
    }
    if (locSway_ >= 0) {
        glUniform1f(locSway_, p.swayA);
    }
    if (locWindDir_ >= 0) {
        glUniform3f(locWindDir_, p.windDir[0], p.windDir[1], p.windDir[2]);
    }
    if (locWindStrength_ >= 0) {
        glUniform1f(locWindStrength_, p.windStrength);
    }
    if (locWindGust_ >= 0) {
        glUniform2f(locWindGust_, p.windGust[0], p.windGust[1]);
    }
    if (locWindNoise_ >= 0) {
        glUniform2f(locWindNoise_, p.windNoise[0], p.windNoise[1]);
    }
    if (locTime_ >= 0) {
        glUniform1f(locTime_, p.time);
    }
    f32 col[3];
    f32 trunk[3];
    veg::vegColor(p.kind, col);
    veg::vegTrunkColor(trunk);
    if (locColor_ >= 0) {
        glUniform3f(locColor_, col[0], col[1], col[2]);
    }
    if (locTrunkCol_ >= 0) {
        glUniform3f(locTrunkCol_, trunk[0], trunk[1], trunk[2]);
    }
    if (locKind_ >= 0) {
        glUniform1i(locKind_, static_cast<i32>(p.kind));
    }
    // o ESTADO do passe opaco (o desenho é MASK/discard — o depth write
    // fica ON): blend OFF, cull OFF (o billboard é dos dois lados)
    glDisable(GL_CULL_FACE);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vboPlants_);
    glBufferSubData(GL_ARRAY_BUFFER, 0, n * sizeof(veg::VegInstance),
                    sPlants);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(n));
    glBindVertexArray(0);
    glEnable(GL_CULL_FACE);
    vertexCount_ = 4u * n;
    st.vertices = vertexCount_;
    st.drawCalls = 1;
    return st;
}

} // namespace vv
