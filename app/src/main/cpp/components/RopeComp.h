#pragma once
// components/RopeComp.h — A CORDA (1.2.8 · ADR-011: o perfil «corda»).
//
// "corda/fio (cadeia de pontos com restrições de distância, render por
// linha, bate e balança)" — o pedido do dono. Um TIC com Transform3D +
// RopeComp é o PREGO no mundo: o 1.º ponto segue a ORIGEM do TIC (a
// coluna da translação de tr->world — a MESMA leitura do impostor); os
// restantes caem/abanan por verlet com as restrições de distância.
//
// A física vive no PhysicsSystem::tick (o MESMO passo fixo dos corpos):
// gravidade + o VENTO (o perfil «corda» da tabela kWindProfiles — a
// corda lê o MESMO campo windAt das partículas e das folhas) + as
// restrições ×4 + o "BATE" (push-out dos pontos contra os colisores
// SÓLIDOS da cena e o terreno heightfield).
//
// O render é POR LINHA (render/RopeRender.{h,cpp}): N−1 segmentos num
// único draw call de linhas COM depth (a corda vive no mundo — é
// conteúdo de jogo, não chrome do editor).
//
// Runtime (pts/prev/init) NÃO serializa (o contrato de velocity/grounded:
// corda nova nasce esticada ao alto no 1.º tick de Play).
#include "core/Component.h"
#include "core/Types.h"
#include "math/Math.h"

#include <vector>

namespace vv {

class RopeComp : public Component {
public:
    // os tetos da casa (o clampFields afere; a 1.2.6 gosta de tetos):
    // 24 elos = 25 pontos = 24 segmentos por linha — chega para o cabo/ o
    // varal/ a ponte de corda de um jogo de telemóvel sem pesar o tick
    static constexpr i32 kSegMin = 2;
    static constexpr i32 kSegMax = 24;
    static constexpr f32 kLenMin = 0.1f;
    static constexpr f32 kLenMax = 20.0f;
    static constexpr f32 kRadMin = 0.01f;
    static constexpr f32 kRadMax = 0.5f;
    // os defaults da fábrica (o serializer grava SÓ não-defaults)
    static constexpr i32 kSegsDefault = 8;
    static constexpr f32 kLenDefault = 2.0f;
    static constexpr f32 kRadDefault = 0.05f;

    i32 segments = kSegsDefault;   // o nº de EL OS (pontos = segments+1)
    f32 length = kLenDefault;      // o comprimento TOTAL em unidades
    f32 radius = kRadDefault;       // o raio de colisão dos pontos

    // ---- runtime (NÃO serializado) ----------------------------------------
    // pts[i]: a posição do ponto i (o 0 é o prego); prev[i]: a posição do
    // tick anterior (a "velocidade" do verlet é pts−prev)
    std::vector<Vec3> pts;
    std::vector<Vec3> prev;
    bool init = false;   // nasce esticada ao alto no 1.º tick

    // o comprimento de UM elo (a restrição de distância)
    f32 segLen() const {
        return segments > 0 ? length / static_cast<f32>(segments) : 0.0f;
    }

    // a clamp de defesa (o padrão WindTIC/Environment)
    void clampFields() {
        if (segments < kSegMin) segments = kSegMin;
        if (segments > kSegMax) segments = kSegMax;
        if (length < kLenMin) length = kLenMin;
        if (length > kLenMax) length = kLenMax;
        if (radius < kRadMin) radius = kRadMin;
        if (radius > kRadMax) radius = kRadMax;
    }

    // o runtime morre (a edição de segments/length renasce no próximo tick
    // — o guarda do tick re-inicializa quando o nº de pontos muda)
    void resetRuntime() {
        pts.clear();
        prev.clear();
        init = false;
    }

    // 1.2.14 (Bloco B · a fase de paridade): A POSE DE NASCIMENTO como
    // FUNÇÃO PURA — a FONTE ÚNICA partilhada pelo tick da física E pelo
    // draw do editor (a física só avança em Play: SEM isto, a corda
    // NUNCA desenhava no editor — o print do dono «aparece na
    // Hierarquia, nada se vê»; com isto, o editor mostra a pose esticada
    // ao alto desde o 1.º frame, honesta, e o Play pende-a como sempre).
    // A física chama-A no (re)nascimento; o draw chama-A quando !init.
    void birthPose(const Vec3& anchor) {
        clampFields();
        const i32 n = segments + 1;
        pts.assign(static_cast<size_t>(n), Vec3{});
        prev.assign(static_cast<size_t>(n), Vec3{});
        const f32 sl0 = segLen();
        for (i32 i = 0; i < n; ++i) {
            pts[static_cast<size_t>(i)] =
                Vec3{anchor.x, anchor.y - sl0 * static_cast<f32>(i),
                     anchor.z};
            prev[static_cast<size_t>(i)] = pts[static_cast<size_t>(i)];
        }
        init = true;
    }

    // o nome canónico do componente (o serializer/Inspector)
    static const char* compName() { return "RopeComp"; }
};

} // namespace vv
