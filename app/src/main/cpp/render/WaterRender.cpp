// render/WaterRender.cpp — o RENDER DA ÁGUA (1.2.9 · ADR-006 — SIMPLES).
//
// Um quadro = uniforms (a onda + o céu/sol do frame) + 1 glDrawElements
// GL_TRIANGLES. O estado GL (o molde do ParticleRenderer): BLEND ON com
// src-alpha, DEPTH TEST ON, DEPTH WRITE OFF (transparente), CULL OFF (a
// água vê-se por baixo) — e a REPOSIÇÃO no fim (depth write ON, blend
// OFF, cull ON — o estado da casa entre passes).
#include "render/WaterRender.h"
#include "render/WaterShader.h"   // a FONTE ÚNICA do GLSL (a réplica da onda)
#include "render/GlDebug.h"
#include "platform/Log.h"
#include "platform/EngineLog.h"   // 1.2.26: o aviso do fallback vai À CONSOLA (o engine.log que o tail lê)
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
        LOGE("WaterRender: falha ao compilar shader: %s", log);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

// 1.2.26 (Bloco 1): compila + LIGA um par de shaders (0 = falhou — o
// detalhe EXATO do GL já foi ao engine.log pelo LOGE do compile/link;
// o erro GL que sobra é DRENADO para o passo seguinte não herdar o
// pecado de trás)
u32 buildProgram(const char* vsSrc, const char* fsSrc) {
    const u32 vs = compileShader(GL_VERTEX_SHADER, vsSrc);
    const u32 fs = compileShader(GL_FRAGMENT_SHADER, fsSrc);
    if (!vs || !fs) {
        return 0;
    }
    const u32 prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    i32 ok = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[512];
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        LOGE("WaterRender: falha ao linkar programa: %s", log);
        (void)glGetError();   // drena: o fallback parte de erro limpo
        glDeleteProgram(prog);
        return 0;
    }
    (void)glGetError();
    return prog;
}

// o VBO dos vértices da grelha: (kMaxSegs+1)² × 2 floats (aPos unitária)
f32 sGrid[(WaterRender::kMaxSegs + 1) * (WaterRender::kMaxSegs + 1) * 2];
// os índices do teto: kMaxSegs² × 2 triângulos × 3 índices
u16 sIdx[WaterRender::kMaxSegs * WaterRender::kMaxSegs * 6];

} // namespace

bool WaterRender::init() {
    // 1.2.26 (Bloco 1): o caminho COMPLETO (onda + Fresnel de 2 termos)
    // e, se o shader FALHAR, o SIMPLES GARANTIDO (cor+alpha, sem
    // Fresnel) — a regra do dono: shader falhado NÃO é água invisível;
    // é água SIMPLES + o AVISO na Consola (o detalhe exato do GLSL
    // ficou nos LOGE do compile/link do engine.log)
    fallback_ = false;
    prog_ = buildProgram(agua::kVertexSrc, agua::kFragmentSrc);
    if (prog_ == 0) {
        // 1.2.26: o AVISO na CONSOLA (elog — o engine.log que a Consola
        // lê; o LOGW do logcat fica para o logcat)
        elog::warn("WaterRender: o shader COMPLETO falhou — o SIMPLES "
                   "garantido assume (cor+alpha, SEM Fresnel); a água "
                   "DESENHA na mesma");
        LOGW("WaterRender: o shader COMPLETO falhou — o SIMPLES garantido "
             "assume (cor+alpha, SEM Fresnel)");
        prog_ = buildProgram(agua::kVertexSimpleSrc, agua::kFragmentSimpleSrc);
        if (prog_ == 0) {
            // 1.2.14 (Bloco B): a causa viaja no renderer (o detalhe do
            // GL já foi ao engine.log pelos LOGE do compileShader)
            std::snprintf(errBuf_, sizeof(errBuf_),
                          "o shader da água falhou até no SIMPLES "
                          "garantido (o detalhe está no engine.log)");
            return false;
        }
        fallback_ = true;
    } else {
        errBuf_[0] = 0;
    }
    locVP_ = glGetUniformLocation(prog_, "uVP");
    locOrigin_ = glGetUniformLocation(prog_, "uOrigin");
    locHalf_ = glGetUniformLocation(prog_, "uHalf");
    locWindDir_ = glGetUniformLocation(prog_, "uWindDir");
    locTime_ = glGetUniformLocation(prog_, "uTime");
    locWave_ = glGetUniformLocation(prog_, "uWave");
    locEye_ = glGetUniformLocation(prog_, "uEye");
    locWaterCol_ = glGetUniformLocation(prog_, "uWaterCol");
    locHorizon_ = glGetUniformLocation(prog_, "uHorizon");
    locZenith_ = glGetUniformLocation(prog_, "uZenith");
    locSunCol_ = glGetUniformLocation(prog_, "uSunCol");
    locSunDir_ = glGetUniformLocation(prog_, "uSunDir");
    locAlpha_ = glGetUniformLocation(prog_, "uAlpha");
    // a grelha unitária [-1,1]² no TETO (65×65 — nasce UMA VEZ; os
    // índices re-escrevem só quando a contagem muda)
    for (u32 j = 0; j <= kMaxSegs; ++j) {
        for (u32 i = 0; i <= kMaxSegs; ++i) {
            sGrid[(j * (kMaxSegs + 1) + i) * 2 + 0] =
                static_cast<f32>(i) * (2.0f / static_cast<f32>(kMaxSegs)) - 1.0f;
            sGrid[(j * (kMaxSegs + 1) + i) * 2 + 1] =
                static_cast<f32>(j) * (2.0f / static_cast<f32>(kMaxSegs)) - 1.0f;
        }
    }
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ibo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(sGrid), sGrid, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(f32),
                          reinterpret_cast<const void*>(0));
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(sIdx), nullptr,
                 GL_DYNAMIC_DRAW);
    segs_ = 0;   // força a 1.ª escrita dos índices no draw
    glBindVertexArray(0);
    gldbg::onCreated(gldbg::Kind::Program, 1);
    gldbg::onCreated(gldbg::Kind::Vao, 1);
    gldbg::onCreated(gldbg::Kind::Buffer, 2);
    // 1.2.26: o «pronto» também no engine.log — a CONSOLA do editor vê
    // o renderer nascer (o dono lê o boot no device sem adb)
    elog::info("WaterRender: pronto (1 draw GL_TRIANGLES por TIC de água)%s",
               fallback_ ? " — shader SIMPLES (fallback ativo)" : "");
    LOGI("WaterRender: pronto (1 draw GL_TRIANGLES por TIC de água)");
    return true;
}

void WaterRender::destroy() {
    if (ibo_) { glDeleteBuffers(1, &ibo_); ibo_ = 0;
                gldbg::onDestroyed(gldbg::Kind::Buffer, 1); }
    if (vbo_) { glDeleteBuffers(1, &vbo_); vbo_ = 0;
                gldbg::onDestroyed(gldbg::Kind::Buffer, 1); }
    if (vao_) { glDeleteVertexArrays(1, &vao_); vao_ = 0;
                gldbg::onDestroyed(gldbg::Kind::Vao, 1); }
    if (prog_) { glDeleteProgram(prog_); prog_ = 0;
                 gldbg::onDestroyed(gldbg::Kind::Program, 1); }
    locVP_ = locOrigin_ = locHalf_ = locWindDir_ = locTime_ = -1;
    locWave_ = locEye_ = locWaterCol_ = locHorizon_ = -1;
    locZenith_ = locSunCol_ = locSunDir_ = locAlpha_ = -1;
    vertexCount_ = 0;
    segs_ = 0;
    fallback_ = false;
    errBuf_[0] = 0;
}

// a tesselação da meia-largura: ~2 amostras por meio-comprimento da
// onda principal (λ/2), CLAMPADA a [8, kMaxSegs] — a água pequena fica
// barata (a default: 8×8 = 128 triângulos)
u32 WaterRender::segmentsOf(f32 halfX) const {
    const f32 segs = halfX * 2.0f / (agua::kLambda1 * 0.5f);
    if (segs <= 8.0f) {
        return 8;
    }
    if (segs >= static_cast<f32>(kMaxSegs)) {
        return kMaxSegs;
    }
    return static_cast<u32>(segs + 0.5f);
}

DrawStats WaterRender::draw(const Params& p) {
    DrawStats st;
    if (!ok() || !p.vp) {
        return st;
    }
    f32 hx = p.half[0] >= 0.0f ? p.half[0] : -p.half[0];
    if (hx < 1e-4f) {
        return st;   // a água degenerada não desenha
    }
    f32 hz = p.half[1] >= 0.0f ? p.half[1] : -p.half[1];
    // a SIMETRIA: a grelha é quadrada — o menor dos lados manda na
    // tesselação (o maior estica os segmentos; honesto e barato)
    const f32 m = hx < hz ? hx : hz;
    const u32 segs = segmentsOf(m);
    if (segs != segs_) {
        // os índices da tesselação NOVA (uma escrita por mudança)
        u32 k = 0;
        for (u32 j = 0; j < segs; ++j) {
            for (u32 i = 0; i < segs; ++i) {
                const u32 a = j * (segs + 1) + i;
                const u32 b = a + 1;
                const u32 c = a + segs + 1;
                const u32 d = c + 1;
                sIdx[k++] = static_cast<u16>(a);
                sIdx[k++] = static_cast<u16>(c);
                sIdx[k++] = static_cast<u16>(b);
                sIdx[k++] = static_cast<u16>(b);
                sIdx[k++] = static_cast<u16>(c);
                sIdx[k++] = static_cast<u16>(d);
            }
        }
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
        glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0,
                        k * sizeof(u16), sIdx);
        segs_ = segs;
    }
    glUseProgram(prog_);
    if (locVP_ >= 0) {
        glUniformMatrix4fv(locVP_, 1, GL_FALSE, p.vp);
    }
    if (locOrigin_ >= 0) {
        glUniform3f(locOrigin_, p.origin[0], p.origin[1], p.origin[2]);
    }
    if (locHalf_ >= 0) {
        glUniform2f(locHalf_, hx, hz);
    }
    if (locWindDir_ >= 0) {
        glUniform3f(locWindDir_, p.windDir[0], p.windDir[1], p.windDir[2]);
    }
    if (locTime_ >= 0) {
        glUniform1f(locTime_, p.time);
    }
    if (locWave_ >= 0) {
        glUniform1f(locWave_, p.waveHeight);
    }
    if (locEye_ >= 0) {
        glUniform3f(locEye_, p.eye[0], p.eye[1], p.eye[2]);
    }
    if (locWaterCol_ >= 0) {
        glUniform3f(locWaterCol_, p.color[0], p.color[1], p.color[2]);
    }
    if (locHorizon_ >= 0) {
        glUniform3f(locHorizon_, p.horizon[0], p.horizon[1], p.horizon[2]);
    }
    if (locZenith_ >= 0) {
        glUniform3f(locZenith_, p.zenith[0], p.zenith[1], p.zenith[2]);
    }
    if (locSunCol_ >= 0) {
        glUniform3f(locSunCol_, p.sunCol[0], p.sunCol[1], p.sunCol[2]);
    }
    if (locSunDir_ >= 0) {
        glUniform3f(locSunDir_, p.sunDir[0], p.sunDir[1], p.sunDir[2]);
    }
    if (locAlpha_ >= 0) {
        glUniform1f(locAlpha_, p.alpha);
    }
    // o ESTADO do passe transparente (o molde do ParticleRenderer): o
    // blend src-alpha LIGA, o depth TESTA mas NÃO ESCREVE, o CULL desliga
    // (a água por baixo) — e a REPOSIÇÃO da casa no fim
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(vao_);
    const u32 n = segs * segs * 6;
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(n),
                   GL_UNSIGNED_SHORT, reinterpret_cast<const void*>(0));
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    vertexCount_ = n;
    st.vertices = n;
    st.drawCalls = 1;
    return st;
}

} // namespace vv
