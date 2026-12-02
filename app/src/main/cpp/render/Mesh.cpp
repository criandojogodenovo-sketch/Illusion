#include "render/Mesh.h"
#include "render/GlDebug.h"   // 0.12-Z F0: contadores GL
#include "platform/Log.h"
#include <GLES3/gl3.h>
#include <cstddef>   // offsetof
#include <cmath>     // 0.8.9: isfinite (validação de geometria)
#include <vector>

namespace vv {

Mesh::~Mesh() {
    destroy();
}

// fase/terreno T1 — o movimento TRANSFERE os nomes GL (a origem fica
// limpa: o destrutor dela não apaga NADA — o vector do espelho do
// terreno mexe os Mesh ao crescer)
Mesh::Mesh(Mesh&& o) noexcept
    : vao_(o.vao_), vbo_(o.vbo_), ebo_(o.ebo_), skinVbo_(o.skinVbo_),
      splatVbo_(o.splatVbo_), vertexCount_(o.vertexCount_),
      indexCount_(o.indexCount_), boundsMin_(o.boundsMin_),
      boundsMax_(o.boundsMax_) {
    o.vao_ = 0;
    o.vbo_ = 0;
    o.ebo_ = 0;
    o.skinVbo_ = 0;
    o.splatVbo_ = 0;
    o.vertexCount_ = 0;
    o.indexCount_ = 0;
}

Mesh& Mesh::operator=(Mesh&& o) noexcept {
    if (this != &o) {
        destroy();
        vao_ = o.vao_;
        vbo_ = o.vbo_;
        ebo_ = o.ebo_;
        skinVbo_ = o.skinVbo_;
        splatVbo_ = o.splatVbo_;
        vertexCount_ = o.vertexCount_;
        indexCount_ = o.indexCount_;
        boundsMin_ = o.boundsMin_;
        boundsMax_ = o.boundsMax_;
        o.vao_ = 0;
        o.vbo_ = 0;
        o.ebo_ = 0;
        o.skinVbo_ = 0;
        o.splatVbo_ = 0;
        o.vertexCount_ = 0;
        o.indexCount_ = 0;
    }
    return *this;
}

// 1.2.4.3 — A VIGIA dos uploads (o «colar» do dono): cada glBufferData de
// GEOMETRIA soma aqui (a thread do render); o frameTick da bridge drena
// (lê+zero) para o "perf" do snapshot. Não é atómico POR DESENHO: os
// uploads e a drena correm na MESMA thread (a do render).
static u32 s_meshUploads = 0;
u32 drainMeshUploads() {
    const u32 n = s_meshUploads;
    s_meshUploads = 0;
    return n;
}

bool Mesh::create(const Vertex* vertices, u32 vertexCount,
                  const u16* indices, u32 indexCount) {
    return createSkinned(vertices, vertexCount, indices, indexCount,
                         nullptr, nullptr);
}

// 0.8.2 (F7): create + VBO de skin (aJoints/aWeights, locations 3/4).
// joints (u8) promovem-se a float no upload — o shader lê vec4 direto.
// fase/terreno T3 — o SPLAT (o MESMO molde do createSkinned: o VBO extra
// no atributo 5; splats = 3 floats por vértice [w1,w2,w3])
bool Mesh::createSplat(const Vertex* vertices, u32 vertexCount,
                      const u16* indices, u32 indexCount,
                      const f32* splats) {
    if (!createSkinned(vertices, vertexCount, indices, indexCount,
                       nullptr, nullptr)) {
        return false;
    }
    if (splats == nullptr) {
        return true;   // sem splat: o mesh de sempre (o lit ignora o loc 5)
    }
    glBindVertexArray(vao_);
    glGenBuffers(1, &splatVbo_);
    glBindBuffer(GL_ARRAY_BUFFER, splatVbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(vertexCount) * 3 * sizeof(f32),
                 splats, GL_STATIC_DRAW);
    ++s_meshUploads;   // 1.2.4.3: a vigia (o VBO do splat é um upload)
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(f32),
                          nullptr);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
    return true;
}

// fase/terreno T3 — o re-upload SÓ dos pesos (a pintura não mexe nas
// alturas: o VBO dos vértices fica como está)
bool Mesh::updateSplat(const f32* splats, u32 vertexCount) {
    if (!splatVbo_ || !splats || vertexCount == 0 ||
        vertexCount != vertexCount_) {
        return false;
    }
    glBindBuffer(GL_ARRAY_BUFFER, splatVbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(vertexCount) * 3 * sizeof(f32),
                 splats, GL_STATIC_DRAW);
    ++s_meshUploads;   // 1.2.4.3: a vigia (o re-upload dos pesos)
    return true;
}

bool Mesh::createSkinned(const Vertex* vertices, u32 vertexCount,
                         const u16* indices, u32 indexCount,
                         const u8* joints, const f32* weights) {
    if (!vertices || vertexCount == 0 || !indices || indexCount == 0) {
        LOGE("Mesh: dados inválidos (v=%u i=%u)", vertexCount, indexCount);
        return false;
    }
    if ((joints == nullptr) != (weights == nullptr)) {
        LOGE("Mesh: skin parcial (joints sem weights ou vice-versa)");
        return false;
    }
    destroy();

    // 0.8.9: AABB da geometria ANTES do upload — dados puros (host-testável).
    // Coordenadas NÃO finitas rejeitam o mesh na origem (o import nunca mais
    // sobe geometria com NaN/Inf — "à prova de falha" do prompt 0.8.9).
    // (depois do destroy(): um upload que falhe depois deixa bounds a zero —
    // mesh falhado = sem AABB, contrato do chamador)
    {
        Vec3 mn{vertices[0].pos.x, vertices[0].pos.y, vertices[0].pos.z};
        Vec3 mx = mn;
        for (u32 v = 1; v < vertexCount; ++v) {
            const Vec3& p = vertices[v].pos;
            if (!std::isfinite(p.x) || !std::isfinite(p.y) ||
                !std::isfinite(p.z)) {
                LOGE("Mesh: vértice %u com coordenada NÃO finita — upload "
                     "recusado", v);
                return false;
            }
            if (p.x < mn.x) mn.x = p.x;
            if (p.y < mn.y) mn.y = p.y;
            if (p.z < mn.z) mn.z = p.z;
            if (p.x > mx.x) mx.x = p.x;
            if (p.y > mx.y) mx.y = p.y;
            if (p.z > mx.z) mx.z = p.z;
        }
        boundsMin_ = mn;
        boundsMax_ = mx;
    }

    gldbg::onCreated(gldbg::Kind::Vao, 1);         // 0.12-Z F0
    gldbg::onCreated(gldbg::Kind::Buffer, 2);
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ebo_);
    if (!vao_ || !vbo_ || !ebo_) {
        LOGE("Mesh: falha ao criar buffers GL");
        destroy();
        return false;
    }

    glBindVertexArray(vao_);

    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(vertexCount) * sizeof(Vertex),
                 vertices, GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(indexCount) * sizeof(u16),
                 indices, GL_STATIC_DRAW);

    // aPos (location 0), aNormal (location 1) e aUV (location 2, F5) —
    // coincide com o Material lit (uv amostro a textura quando presente).
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<const void*>(offsetof(Vertex, pos)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<const void*>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<const void*>(offsetof(Vertex, uv)));

    // 0.8.2: skin VBO — 8 floats por vértice (joints float + weights)
    if (joints && weights) {
        glGenBuffers(1, &skinVbo_);
        gldbg::onCreated(gldbg::Kind::Buffer, 1);   // 0.12-Z F0 (skin)
        if (!skinVbo_) {
            LOGE("Mesh: falha ao criar o VBO de skin");
            destroy();
            return false;
        }
        glBindBuffer(GL_ARRAY_BUFFER, skinVbo_);
        std::vector<f32> skin;
        skin.reserve(static_cast<size_t>(vertexCount) * 8);
        for (u32 v = 0; v < vertexCount; ++v) {
            for (int c = 0; c < 4; ++c) {
                skin.push_back(static_cast<f32>(joints[v * 4 + c]));
            }
            for (int c = 0; c < 4; ++c) {
                skin.push_back(weights[v * 4 + c]);
            }
        }
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(skin.size()) * sizeof(f32),
                     skin.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(f32),
                              reinterpret_cast<const void*>(0));
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(f32),
                              reinterpret_cast<const void*>(4 * sizeof(f32)));
    }

    glBindVertexArray(0);

    vertexCount_ = vertexCount;
    indexCount_ = indexCount;
    s_meshUploads += 2;   // 1.2.4.3: a vigia (o VBO + o EBO do create)
    return true;
}

// fase/terreno T1 — os RE-UPLOADS do mesh vivo (a escultura do terreno):
// MESMO VAO/VBO/EBO, zero recriação de objetos GL. A validação isfinite é
// a MESMA do create (o upload de NaN morre AQUI).
bool Mesh::updateVertices(const Vertex* vertices, u32 vertexCount) {
    if (!vao_ || !vertices || vertexCount == 0 ||
        vertexCount != vertexCount_) {
        return false;   // nunca criado / count mudou — o chamador recria
    }
    for (u32 v = 0; v < vertexCount; ++v) {
        const Vec3& p = vertices[v].pos;
        if (!std::isfinite(p.x) || !std::isfinite(p.y) ||
            !std::isfinite(p.z)) {
            LOGE("Mesh: updateVertices %u com coordenada NÃO finita — "
                 "re-upload recusado", v);
            return false;   // o mesh fica com os dados de sempre (vivos)
        }
    }
    // o AABB refresca (dados puros — o pick/cull do terreno lê-o)
    {
        Vec3 mn{vertices[0].pos.x, vertices[0].pos.y, vertices[0].pos.z};
        Vec3 mx = mn;
        for (u32 v = 1; v < vertexCount; ++v) {
            const Vec3& p = vertices[v].pos;
            if (p.x < mn.x) mn.x = p.x;
            if (p.y < mn.y) mn.y = p.y;
            if (p.z < mn.z) mn.z = p.z;
            if (p.x > mx.x) mx.x = p.x;
            if (p.y > mx.y) mx.y = p.y;
            if (p.z > mx.z) mx.z = p.z;
        }
        boundsMin_ = mn;
        boundsMax_ = mx;
    }
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(vertexCount) * sizeof(Vertex),
                 vertices, GL_STATIC_DRAW);
    ++s_meshUploads;   // 1.2.4.3: a vigia (o re-upload da escultura)
    return true;
}

bool Mesh::updateIndices(const u16* indices, u32 indexCount) {
    if (!vao_ || !indices || indexCount == 0) {
        return false;
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(indexCount) * sizeof(u16),
                 indices, GL_STATIC_DRAW);
    indexCount_ = indexCount;
    ++s_meshUploads;   // 1.2.4.3: a vigia (a troca de LOD é um upload)
    return true;
}

// fase/terreno T3 — o VBO do splat (o MESMO ciclo do skin)
static void destroySplat(u32& vbo) {
    if (vbo) {
        glDeleteBuffers(1, &vbo);
        vbo = 0;
    }
}

void Mesh::destroy() {
    // 0.12-Z F0: o inventário da morte (vbo+ebo sempre que há vao; o skin
    // soma o seu próprio buffer)
    if (vao_) {
        gldbg::onDestroyed(gldbg::Kind::Vao, 1);
        gldbg::onDestroyed(gldbg::Kind::Buffer,
                           2 + (skinVbo_ ? 1 : 0) + (splatVbo_ ? 1 : 0));
    }
    if (ebo_) { glDeleteBuffers(1, &ebo_); ebo_ = 0; }
    if (skinVbo_) { glDeleteBuffers(1, &skinVbo_); skinVbo_ = 0; }   // 0.8.2
    if (splatVbo_) { glDeleteBuffers(1, &splatVbo_); splatVbo_ = 0; }  // T3
    if (vbo_) { glDeleteBuffers(1, &vbo_); vbo_ = 0; }
    if (vao_) { glDeleteVertexArrays(1, &vao_); vao_ = 0; }
    vertexCount_ = 0;
    indexCount_ = 0;
    boundsMin_ = Vec3{};   // 0.8.9: sem geometria, sem AABB
    boundsMax_ = Vec3{};
}

void Mesh::bind() const {
    glBindVertexArray(vao_);
}

void Mesh::draw() const {
    if (!vao_ || indexCount_ == 0) {
        return;
    }
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indexCount_),
                   GL_UNSIGNED_SHORT, nullptr);
}

// 0.11-W (3.5b): N cópias da MESMA geometria num draw — o GLES 3.0 core
// (o GE8320 do alvo suporta); a matriz por instância viaja no UBO.
void Mesh::drawInstanced(u32 instanceCount) const {
    if (!vao_ || indexCount_ == 0 || instanceCount == 0) {
        return;
    }
    glDrawElementsInstanced(GL_TRIANGLES, static_cast<GLsizei>(indexCount_),
                            GL_UNSIGNED_SHORT, nullptr,
                            static_cast<GLsizei>(instanceCount));
}

} // namespace vv
