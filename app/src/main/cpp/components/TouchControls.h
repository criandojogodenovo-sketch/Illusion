#pragma once
// components/TouchControls.h — controlos de toque EDITÁVEIS (0.7.3; F4-D).
//
// Implementação concreta de InputSource (physics/InputSource.h): joystick
// virtual + 1 botão "jump". Tema mono. Layout DERIVÁVEL: pos (fração da
// área útil), tamanho (escala do raio) e sensibilidade (multiplicador do
// eixo) são CAMPOS do componente — editáveis no Inspector de UI do editor
// 2D (a UI do Player passa a ser esta instância) e serializados no .goni.
// O default reproduz o layout fixo da 0.6.x no ecrã de referência
// (1600×720): relX 0.09375 (=150px), relY 0.7361 (=530px), size/sens 1.
//
// O input é GL-free e host-testável: o main alimenta touchBegin/Move/End
// a partir do InputState e o PhysicsSystem lê axis()/action() via InputMap.
// O DESENHO (quad batch, só em modo Play) vive no ui/ — este ficheiro não
// toca em GL. O layout vem de layoutFor (frações da ÁREA ÚTIL — resolução
// independente desde 0.7.3; era fixo em px).
#include "core/Component.h"
#include "math/Math.h"
#include "physics/InputSource.h"

namespace vv {

class TouchControls : public Component, public InputSource {
public:
    // layout (px, origem topo-esquerda da ÁREA ÚTIL; deriva dos campos)
    struct Layout {
        f32 joyCX, joyCY, joyR;      // centro + raio do joystick
        f32 btnX, btnY, btnW, btnH;  // rect do botão jump
        f32 btn2X, btn2Y, btn2W, btn2H;   // 1.2.6: o 2.º botão (acao2)
    };

    // ---- campos EDITÁVEIS (0.7.3; serializados quando não-default) --------
    // pos: fração da área útil [0..1] (o centro do joystick)
    f32 relX = 0.09375f;   // default = 150px num ecrã 1600 de largura
    f32 relY = 0.7361f;    // default = 530px num ecrã 720 de altura
    f32 size = 1.0f;       // escala do raio (75px base)
    f32 sens = 1.0f;       // multiplicador do eixo (clamp |a|<=1)
    // 0.12-B (B-2): ZONA MORTA — fração do raio em que o eixo lê 0 (o dedo
    // perto do centro não arrasta o player). 0 = o comportamento de sempre
    // (byte-compat: o campo só viaja no .goni quando != 0)
    f32 dead = 0.0f;
    f32 colR = 0.1804f, colG = 0.1804f, colB = 0.1804f;   // mono LINE

    // 1.2.6 (ADR-004 P1) — O 2.º BOTÃO DE AÇÃO («acao2»): a MESMA máquina
    // de slots do jump (ownsSlot/câmara); pos em frações da área útil
    // (−1 = o default derivado: à ESQUERDA do jump), tamanho em escala e
    // cor próprios. Gravado no .goni SÓ quando != default (byte-compat).
    f32 btn2RelX = -1.0f;
    f32 btn2RelY = -1.0f;
    f32 btn2Size = 1.0f;
    f32 btn2R = 0.1804f, btn2G = 0.4078f, btn2B = 0.1804f;   // verde LINE

    // 1.3.3 (a linha TPS — AUDITORIA-TPS §3) — O CONTROLO DE OLHAR:
    // lookMode 0 = LIVRE (qualquer dedo não reclamado arrasta a câmara —
    // o de sempre, byte-compat); 1 = a ZONA dedicada (o rect de centro
    // lookX/lookY e largura/altura totais lookW/lookH, em frações da
    // área útil); 2 = o JOYSTICK DIREITO (o círculo do stick centrado em
    // lookX/lookY, com o raio do size — o knob desenha). lookSens
    // multiplica o delta do arrasto (1 = o delta cru do dedo). Gravados
    // no .goni SÓ quando != default (o contrato da casa).
    i32 lookMode = 0;
    f32 lookX = 0.875f;    // o centro da zona/stick (fração da área útil)
    f32 lookY = 0.55f;
    f32 lookW = 0.25f;     // a largura TOTAL da zona (mode 1)
    f32 lookH = 0.80f;     // a altura TOTAL da zona (mode 1)
    f32 lookSens = 1.0f;   // o multiplicador do delta (mode 0 fica cru)

    // layout DERIVADO dos campos (o default reproduz o fixo da 0.6.x)
    Layout layoutFor(f32 aw, f32 ah) const;
    // layout FIXO da 0.6.x (compat: testes/contratos antigos)
    static Layout layout(f32 sw, f32 sh);

    // ---- alimentação de input (por frame, a partir do InputState) ----------
    // devolve true se o toque nasceu dentro de um controlo (o main usa isto
    // para NÃO entregar o gesto à câmara de orbit). USA o layout EDITÁVEL.
    bool touchBegin(u32 slot, f32 x, f32 y, f32 sw, f32 sh);
    void touchMove(u32 slot, f32 x, f32 y);
    void touchEnd(u32 slot);

    // ---- InputSource --------------------------------------------------------
    // eixo do joystick em [-1,1]² (x = direita, y = CIMA do ecrã); 0 sem
    // toque; MULTIPLICADO pela sensibilidade (clamp no círculo unitário)
    Vec2 axis() const override;
    // "jump" = botão premido; "acao2" = o 2.º botão; outros nomes → false
    bool action(const char* name) const override;

    // ---- estado para o desenho (ui/) ----------------------------------------
    bool joystickActive() const { return joySlot_ >= 0; }
    f32  knobX() const { return joyX_; }   // pos do dedo (px ecrã)
    f32  knobY() const { return joyY_; }
    bool buttonHeld() const { return btnHeld_; }
    bool button2Held() const { return btn2Held_; }   // 1.2.6: o «acao2»
    // o slot está reclamado por um controlo (câmara não pode usar o dedo)
    bool ownsSlot(u32 slot) const {
        return joySlot_ == static_cast<i32>(slot) ||
               btnSlot_ == static_cast<i32>(slot) ||
               btn2Slot_ == static_cast<i32>(slot);
    }
    f32  baseX() const { return baseX_; }  // centro do joystick no layout
    f32  baseY() const { return baseY_; }

    // ---- 1.3.3: o CONTROLO DE OLHAR (o main chama em Play, por dedo) ------
    // O press nasce LOOK? mode 0 → TRUE sempre (o LIVRE de sempre); mode 1
    // → dentro do rect da zona; mode 2 → dentro do círculo do stick. O
    // main só deixa o dedo alimentar o olhar quando devolve true.
    bool lookPress(u32 slot, f32 x, f32 y, f32 aw, f32 ah);
    // o move do dedo de olhar (o knob do stick para o desenho; o DELTA
    // em si é o main quem soma ao g_lookDx — a fonte única de sempre)
    void lookMove(u32 slot, f32 x, f32 y);
    void lookEnd(u32 slot);
    bool ownsLook(u32 slot) const {
        return lookSlot_ == static_cast<i32>(slot);
    }
    // o multiplicador do delta do olhar (mode 0 = 1 CRU — o byte-compat)
    f32 lookDeltaScale() const { return lookMode <= 0 ? 1.0f : lookSens; }
    // a zona/stick para o DESENHO (mode 1: rect total w×h; mode 2: o círculo
    // do stick com o raio do size) — coords de área útil
    void lookLayoutFor(f32 aw, f32 ah, f32& cx, f32& cy, f32& w, f32& h) const;
    // o knob do stick de olhar (mode 2 — o offset do dedo clamped ao raio)
    bool lookJoyActive() const { return lookSlot_ >= 0; }
    f32  lookKnobX() const { return lookKnobX_; }
    f32  lookKnobY() const { return lookKnobY_; }

private:
    i32  joySlot_ = -1;
    f32  baseX_ = 0.0f;    // centro do joystick (do layout EDITÁVEL)
    f32  baseY_ = 0.0f;
    f32  radius_ = 1.0f;
    f32  joyX_ = 0.0f;     // pos atual do dedo
    f32  joyY_ = 0.0f;
    i32  btnSlot_ = -1;
    bool btnHeld_ = false;
    i32  btn2Slot_ = -1;    // 1.2.6: o 2.º botão
    bool btn2Held_ = false;
    i32  lookSlot_ = -1;    // 1.3.3: o dedo de olhar
    f32  lookBaseX_ = 0.0f; // o centro do stick de olhar (mode 2)
    f32  lookBaseY_ = 0.0f;
    f32  lookKnobX_ = 0.0f; // o offset do dedo (clamped ao raio)
    f32  lookKnobY_ = 0.0f;
};

} // namespace vv
