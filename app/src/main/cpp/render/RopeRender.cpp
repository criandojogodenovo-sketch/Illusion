// render/RopeRender.cpp — o RENDER POR LINHA da corda (1.2.8 · ADR-011).
//
// Um quadro = um glBufferSubData (os pares de pontos) + um glDrawArrays
// GL_LINES. A espessura: o glLineWidth(2) é PEDIDO (o GLES só GARANTE 1
// — o driver do C33 pode clampar; a corda fica 1 px — o documento
// honesto da lição MEDIUMP: o que a spec garante é o que a casa afirma).
#include "render/RopeRender.h"
#include "render/GlDebug.h"   // os contadores GL da casa
#include "platform/Log.h"
#include <GLES3/gl3.h>

namespace vv {

namespace {

// o mesmo molde do ParticleRenderer.cpp (cada renderer é autónomo)
u32 compileShader(u32 type, const char* src) {
    const u32 sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    i32 ok = GL_FALSE;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[512];
        glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
        LOGE("RopeRender: falha ao compilar shader: %s", log);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

// O SHADER mínimo: posição no mundo × uVP + cor constante. Sem texturas,
// sem luz, SEM ints no FS (a lição P0 do MEDIUMP mora aqui).
constexpr const char* kVertexSrc =
    "#version 300 es\n"
    "precision highp float;\n"
    "layout(location=0) in vec3 aPos;\n"
    "uniform mat4 uVP;\n"
    "void main() {\n"
    "    gl_Position = uVP * vec4(aPos, 1.0);\n"
    "}\n";

constexpr const char* kFragmentSrc =
    "#version 300 es\n"
    "precision highp float;\n"
    "uniform vec4 uCol;\n"
    "out vec4 o;\n"
    "void main() {\n"
    "    o = uCol;\n"
    "}\n";

// o buffer de scratch do upload (25 pontos → 24 segmentos → 48 vértices)
f32 sLine[RopeRender::kMaxPts * 2 * 3];

} // namespace

bool RopeRender::init() {
    const u32 vs = compileShader(GL_VERTEX_SHADER, kVertexSrc);
    const u32 fs = compileShader(GL_FRAGMENT_SHADER, kFragmentSrc);
    if (!vs || !fs) {
        // 1.2.14 (Bloco B): a causa viaja no renderer
        std::snprintf(errBuf_, sizeof(errBuf_),
                      "o shader da corda não compilou (%s — o detalhe está "
                      "no engine.log)",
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
        LOGE("RopeRender: falha ao linkar programa: %s", log);
        std::snprintf(errBuf_, sizeof(errBuf_),
                      "o programa da corda não ligou (o detalhe está no "
                      "engine.log)");
        return false;
    }
    locVP_ = glGetUniformLocation(prog_, "uVP");
    locCol_ = glGetUniformLocation(prog_, "uCol");
    // o VAO do atributo (loc 0, 3 floats) + o VBO DINÂMICO (o teto: os
    // 48 vértices da corda mais longa — nunca realoca em runtime)
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(sLine), nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(f32),
                          reinterpret_cast<const void*>(0));
    glBindVertexArray(0);
    gldbg::onCreated(gldbg::Kind::Program, 1);
    gldbg::onCreated(gldbg::Kind::Vao, 1);
    gldbg::onCreated(gldbg::Kind::Buffer, 1);
    // 1.2.26: o «pronto» também no engine.log (a CONSOLA vê o boot).
    // NOTA HONESTA do fallback: o shader da corda JÁ É o mínimo garantido
    // (posição + cor constante — 5 linhas, sem Fresnel, sem inteiros); um
    // «fallback simples» seria IDÊNTICO a ele — se até ele falhar, o
    // DrawDiag reporta o motivo de sempre (nunca o silêncio)
    elog::info("RopeRender: pronto (1 draw call GL_LINES por corda)");
    LOGI("RopeRender: pronto (1 draw call GL_LINES por corda)");
    return true;
}

void RopeRender::destroy() {
    if (vbo_) { glDeleteBuffers(1, &vbo_); vbo_ = 0;
                gldbg::onDestroyed(gldbg::Kind::Buffer, 1); }
    if (vao_) { glDeleteVertexArrays(1, &vao_); vao_ = 0;
                gldbg::onDestroyed(gldbg::Kind::Vao, 1); }
    if (prog_) { glDeleteProgram(prog_); prog_ = 0;
                 gldbg::onDestroyed(gldbg::Kind::Program, 1); }
    locVP_ = locCol_ = -1;
    vertexCount_ = 0;
}

DrawStats RopeRender::draw(const f32* vp, const Vec3* pts, u32 n,
                           const f32 col[4]) {
    DrawStats st;
    if (!ok() || !pts || n < 2 || n > kMaxPts) {
        return st;   // sem corda para desenhar (ou maior que o teto: nada)
    }
    // os PARES: o segmento i liga pts[i]→pts[i+1] (2·(n−1) vértices)
    u32 k = 0;
    for (u32 i = 0; i + 1 < n; ++i) {
        sLine[k++] = pts[i].x;
        sLine[k++] = pts[i].y;
        sLine[k++] = pts[i].z;
        sLine[k++] = pts[i + 1].x;
        sLine[k++] = pts[i + 1].y;
        sLine[k++] = pts[i + 1].z;
    }
    glUseProgram(prog_);
    if (locVP_ >= 0) {
        glUniformMatrix4fv(locVP_, 1, GL_FALSE, vp);
    }
    if (locCol_ >= 0) {
        glUniform4f(locCol_, col[0], col[1], col[2], col[3]);
    }
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferSubData(GL_ARRAY_BUFFER, 0, k * sizeof(f32), sLine);
    // a espessura PEDIDA (o driver pode clampar a 1 — documentado acima)
    glLineWidth(2.0f);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(k / 3u));
    glBindVertexArray(0);
    vertexCount_ = k / 3u;
    st.vertices = vertexCount_;
    st.drawCalls = 1;
    return st;
}

} // namespace vv
