#pragma once
// render/Mesh.h — geometria estática no GPU (VBO + VAO + index buffer).
// Criada uma vez a partir de arrays de Vertex; draw() desenha com índices.
// Layout dos atributos deve coincidir com o pipeline do Material (location
// 0 = aPos, 1 = aNormal, 2 = aUV).
//
// 0.8.2 (F7): SKINNED — createSkinned acrescenta um VBO de skin (8 floats
// por vértice: aJoints vec4 + aWeights vec4, locations 3/4). O shader lit
// pesa as 4 influências contra uBones[64] quando uSkin != 0; um mesh
// estático (create) mantém o comportamento de sempre (atributos 3/4 não
// ligados → valor constante; uSkin=0 ignora-os).
#include "core/Types.h"
#include "render/Vertex.h"

namespace vv {

// 1.2.4.3 — A VIGIA dos uploads (o perfil do «colar» do dono no C33):
// cada upload de geometria (create*/updateVertices/updateIndices/
// updateSplat) soma no contador interno do Mesh.cpp (a thread do render
// — a MESMA que drena); o frameTick da bridge lê e ZERA por
// drainMeshUploads() e publica no objeto ADITIVO "perf" do snapshot
// (a UI afere se o terreno/escultura re-sobem dados todos os frames).
u32 drainMeshUploads();

class Mesh {
public:
    Mesh() = default;
    ~Mesh();                              // liberta GL se ainda dono
    Mesh(const Mesh&) = delete;           // recurso de GL: não copiável
    Mesh& operator=(const Mesh&) = delete;
    // fase/terreno T1: MOVÍVEL noexcept — o espelho GPU do terreno guarda
    // um std::vector<Mesh> (um por chunk); o movimento TRANSFERE os nomes
    // GL (a origem fica limpa — o destrutor dela não apaga NADA)
    Mesh(Mesh&& o) noexcept;
    Mesh& operator=(Mesh&& o) noexcept;

    // Faz upload da geometria; não mantém ponteiros para os arrays.
    bool create(const Vertex* vertices, u32 vertexCount,
                const u16* indices, u32 indexCount);

    // 0.8.2 (F7): idem + ATRIBUTOS DE SKIN (joints/weights: 4+4 floats por
    // vértice, arrays com vertexCount*4 elementos). Falha se algum for
    // nulo (skin parcial não vale nada — o MeshData só preenche ambos).
    bool createSkinned(const Vertex* vertices, u32 vertexCount,
                       const u16* indices, u32 indexCount,
                       const u8* joints, const f32* weights);

    // fase/terreno T3 — O SPLAT: idem + os PESOS das camadas de textura
    // (3 floats por vértice, no atributo 5 — o MESMO truque do skin: só o
    // VAO do terreno liga o 5; os meshes de sempre nem o têm).
    bool createSplat(const Vertex* vertices, u32 vertexCount,
                     const u16* indices, u32 indexCount,
                     const f32* splats);
    // re-upload SÓ dos pesos (a pintura não mexe nas alturas)
    bool updateSplat(const f32* splats, u32 vertexCount);

    // fase/terreno T1 — o RE-UPLOAD BARATO do mesh VIVO (a escultura do
    // terreno muda os vértices SEM recriar os buffers GL):
    //   updateVertices(v, n) — o MESMO vertexCount do create (o VBO é
    //     re-especificado; o AABB refresca; a validação isfinite é a MESMA
    //     do create — o upload de NaN/Inf morre AQUI, como no create);
    //   updateIndices(i, n)  — o indexCount PODE MUDAR (o LOD troca o
    //     passo dos quads — o EBO re-especifica com o count novo).
    // Sem VAO (nunca criado / já destruído) devolve false — o chamador
    // cria por create() primeiro. Skinned: o VBO de skin não mexe (o
    // terreno não é skinado; um mesh skinado NÃO deve chamar isto).
    bool updateVertices(const Vertex* vertices, u32 vertexCount);
    bool updateIndices(const u16* indices, u32 indexCount);

    void destroy();

    void bind() const;
    void draw() const;                    // glDrawElements(GL_TRIANGLES)
    // 0.11-W (3.5b): N cópias da MESMA geometria num draw (glDrawElements-
    // Instanced; a matriz por instância vem do UBO "Instances" do lit — o
    // setInstancing(true)+setInstances do drawMeshInstanced manda). O teto
    // de 64 por draw é do chamador (LitMaterial::kMaxInstances).
    void drawInstanced(u32 instanceCount) const;

    u32 vertexCount() const { return vertexCount_; }
    u32 indexCount() const { return indexCount_; }
    bool ok() const { return vao_ != 0; }
    bool skinned() const { return skinVbo_ != 0; }   // 0.8.2
    bool splat() const { return splatVbo_ != 0; }    // fase/terreno T3

    // 0.8.9: AABB da GEOMETRIA carregada (calculado no create a partir dos
    // vértices — DADOS, sem GL). Alimenta (1) a NORMALIZAÇÃO UNIFORME do
    // import (fator único = alvo/maiorEixo — proporções preservadas) e
    // (2) o FAR DINÂMICO do editor/Play (AABB da cena). Degenerado/vazio →
    // {0,0,0} (o chamador trata: escala 1, cena vazia).
    const Vec3& boundsMin() const { return boundsMin_; }
    const Vec3& boundsMax() const { return boundsMax_; }
    Vec3 boundsExtent() const {
        return Vec3{boundsMax_.x - boundsMin_.x, boundsMax_.y - boundsMin_.y,
                    boundsMax_.z - boundsMin_.z};
    }
    f32 boundsMaxExtent() const {
        const Vec3 e = boundsExtent();
        f32 m = e.x;
        if (e.y > m) m = e.y;
        if (e.z > m) m = e.z;
        return m;
    }

private:
    u32 vao_ = 0;
    u32 vbo_ = 0;
    u32 ebo_ = 0;
    u32 skinVbo_ = 0;   // 0.8.2: aJoints/aWeights (locations 3/4)
    u32 splatVbo_ = 0;  // fase/terreno T3: aSplat (location 5)
    u32 vertexCount_ = 0;
    u32 indexCount_ = 0;
    Vec3 boundsMin_{};   // 0.8.9: AABB (dados — ver acima)
    Vec3 boundsMax_{};
};

} // namespace vv
