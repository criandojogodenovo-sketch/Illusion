#pragma once
// ui2/UIApp.h — ILLUSION UI 2.0 (FASE 6 — a INTEGRAÇÃO NA APLICAÇÃO ANDROID).
//
// POSIÇÃO NA ARQUITECTURA (a ordem da FASE 6): o HOSPEDEIRO do sistema UI2
// no ciclo REAL da aplicação — o ÚNICO ficheiro do ui2/ que toca a camada
// da APP (platform/ + render/): as FASES 1–5 ficaram GL-free/Android-free
// por desenho (a disciplina da campanha); a integração PRECISA do InputState
// do glue, da fila do IME e do Renderer de sempre — este TU é a PONTE (o
// MESMO papel do editor-bridge: um só sítio toca os dois lados).
//
// O CICLO CONTRATADO (o de sempre da app, a mesma forma do UiContext):
//   INIT_WINDOW  → init(fonte, gpu, neutra, w, h, insets)  — a montagem
//   RESIZED      → resize(w, h, insets)   — a revisão invalida o layout SOZINHO
//   frame        → feed(input) → máscara de slots RECLAMADOS (o padrão
//                  claimed/gizmoClaimed/canvasClaimed do main.cpp)
//   frame        → draw(renderer) — ENTRE o fim da UI antiga e o endFrame
//                  do Renderer (o ponto registrado no RELATORIO-UI2-FASE5 §5)
//   TERM_WINDOW  → term() — os ids GL morreram; o cache de assets limpa
//
// A MÁSCARA DE CLAIM: o mesmo contrato dos TouchControls/gizmo/canvas —
// feed() devolve (1<<slot) por slot que NASCEU em cima de um componente
// interactivO OU de uma superfície visível do UI2 (a janela vidro reclamam
// o seu rect — o dedo na camada UI2 não orbita a câmara por baixo). O
// main.cpp soma-a à máscara que updateCameraOrbit/viewportTapClearsSelection
// já consomem.
//
// O DOCUMENTO (a integração REAL dos 17 componentes da FASE 5): um painel
// de vidro ancorado ao canto da ÁREA SEGURA, com os 17 tipos VIVOS — o
// botão conta toques (o rótulo actualiza), o slider ARRASTA e conduz a
// barra de vida, o toggle liga, o campo de texto recebe o IME do Android, o
// scroll DESLOCA o conteúdo (pela tabela lateral do layout da F2 — o offset
// do painel interno + invalidate: EXACTO, sem segunda árvore), o joystick
// segue o dedo (knob_x/knob_y), o TouchControls dispara os botões de acção.
// O estado visual vive NAS TABELAS LATERAIS de sempre (ComponentStyle da
// F5 + PaintStyle da F4) — NÃO há estado paralelo: feed() escreve nas
// tabelas, draw_document consome-as (o MESMO padrão do editor futuro).
//
// DESEMPENHO (Realme C33): o feed é O(toques) (hit-test descrito pela
// árvore VIVA, consultas O(1) às tabelas); o draw é a passagem de sempre
// (buffers reservados, zero alocação em estado estável); o scroll paga a
// INVALIDAÇÃO incremental da F2 (µs — as medições do RELATORIO-UI2-FASE2).
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ui2/UIAsset.h"
#include "ui2/UIComponents.h"
#include "ui2/UIDocument.h"
#include "ui2/UIHierarchyView.h"
#include "ui2/UIInspector.h"
#include "ui2/UILayoutEngine.h"
#include "ui2/UILibrary.h"
#include "ui2/UIRenderer.h"
#include "ui2/UITransformEngine.h"
#include "ui2/UIViewport.h"

namespace vv {

class FontAtlas;   // ui/FontAtlas.h (o MESMO atlas da UI antiga)
class GpuAssets;   // render/GpuAssets.h (o MESMO cache de texturas)
class Renderer;    // render/Renderer.h (a submissão de sempre)
class InputState;  // platform/InputState.h (os toques do glue)

namespace ui2 {

/// O hospedeiro do UI2 na aplicação (a FASE 6).
class UIApp {
public:
    /// O número de slots do InputState que o feed vigia (o da casa).
    static constexpr std::uint32_t kSlots = 8;

    UIApp() = default;
    ~UIApp() = default;
    UIApp(const UIApp&) = delete;
    UIApp& operator=(const UIApp&) = delete;

    // ---- hooks da app (o main liga as MESMAS acções da casa) ----------------
    /// O evento de INTERACÇÃO: o botão largado, o toggle virado, a linha do
    /// menu escolhida, o botão de acção dos TouchControls (o main liga o
    /// toast/log; o estado interno actualiza SEMPRE, o hook é o aviso).
    using ActionFn = void (*)(ComponentKind kind, UID id, void* user);
    void set_action_sink(ActionFn fn, void* user) noexcept {
        action_ = fn;
        actionUser_ = user;
    }
    /// O pedido do IME do Android (o foco do TextInput pede MOSTRA/ESCONDE —
    /// o main liga ao jniImeShow/jniImeHide da StorageBridge).
    using ImeFn = void (*)(bool mostrar, void* user);
    void set_ime_sink(ImeFn fn, void* user) noexcept {
        ime_ = fn;
        imeUser_ = user;
    }

    // ---- ciclo de vida ---------------------------------------------------------
    /// A MONTAGEM (INIT_WINDOW, depois da fonte e do renderer prontos):
    /// os adaptadores sobre o atlas e o GpuAssets de SEMPRE + a textura
    /// branca (a neutra do placeholder) + o documento dos 17 + os buffers
    /// reservados do emissor. w/h/insets FÍSICOS da superfície corrente.
    void init(const FontAtlas* fonte, GpuAssets* gpu, std::uint32_t neutra,
              float w, float h, const SafeAreaInsets& insets);
    /// O desmonte (TERM_WINDOW: os ids GL morreram — o cache de refs limpa;
    /// a CPU pode remontar no próximo INIT com init()).
    void term();
    bool ready() const noexcept { return ready_; }

    /// O RESIZE (WINDOW_RESIZED/CONTENT_RECT_CHANGED): viewport e área
    /// segura FÍSICOS — a revisão do resolvedor sobe e o layout invalida
    /// SOZINHO no próximo draw (o contrato da FASE 2).
    void resize(float w, float h, const SafeAreaInsets& insets);

    /// A ACODAGEM (por frame — no-op se não muda): o rect FÍSICO da JANELHA
    /// 3D (o buraco publicado pela Compose na 1.2.0 · o centerRect do
    /// editor C++ · o contentRect do Play) — o painel acoda ao canto
    /// sup.-dir. DELE: em modo Compose os toques reencaminhados chegam ao
    /// g_input EXACTAMENTE ali (a bridge injecta o buraco — a 1.2.0), e nos
    /// outros modos o rect é o de sempre. A escrita é na TABELA lateral do
    /// layout (offsets da raiz + invalidate — por MUDANÇA, nunca por frame).
    void dock(float vrX, float vrY, float vrW, float vrH);

    // ---- o frame ---------------------------------------------------------------
    /// O INPUT do frame (os toques FÍSICOS do glue): converte ao espaço
    /// lógico, faz o hit-test pela árvore VIVA (as consultas O(1) da FASE 3
    /// — o MESMO caminho do picking), conduz os gestos por tipo de
    /// componente e devolve a MÁSCARA de slots reclamados (1<<slot). Consome
    /// também a fila do IME para o TextInput focado (o mecanismo do Android
    /// da casa — platform/ImeQueue.h).
    std::uint32_t feed(const InputState& input);

    /// O DESENHO do frame: begin_frame(resolvedor) → a matriz do frame
    /// (lógico→físico: origem + escala do Expand da FASE 2) →
    /// draw_document (layout → transform → peles) → submit ao Renderer de
    /// SEMPRE. Chamado ENTRE o g_ui.endFrame() e o g_renderer.endFrame().
    void draw(Renderer& renderer);

    // ---- acesso de teste (o padrão ForTest da casa) ----------------------------
    const UIDocument& docForTest() const { return doc_; }
    const UIComponentStyles& componentsForTest() const { return comps_; }
    const ViewportResolver& viewportForTest() const {
        return layout_.viewport();
    }
    const UIRenderer& rendererForTest() const { return rend_; }
    /// O rótulo de contagem (o alvo do botão — os testes lêem o estado).
    const char* counterTextForTest() const;
    /// O UID focado do TextInput (0 = nenhum).
    UID focusedForTest() const { return focused_; }
    /// A contagem de eventos disparados (o botão/toggle/menu/acção).
    std::uint64_t actionsForTest() const { return actions_; }
    /// Os testes da auditoria lêem a JANELA virtual (a D3 afervável).
    int hierScrollForTest() const { return hierScroll_; }
    int bibScrollForTest() const { return bibScroll_; }
    /// O painel está aberto (expandido) ou só o botão?
    bool expandedForTest() const { return expanded_; }
    /// A última máscara de claims do feed (1<<slot — o contrato do main).
    std::uint32_t lastClaimForTest() const { return lastClaim_; }

    // ---- a BIBLIOTECA (FASE 8): o catálogo REAL chega pelo main ---------
    /// O SCAN da biblioteca: a lista de refs do catálogo do projecto (o
    /// g_catalog da app — o main liga-o) + a validação REAL (a resolução
    /// pela UIAsset/GpuAssets da F4 — os inválidos ficam marcados).
    void set_texture_catalog(const char* const* refs, std::size_t n);

    // ---- acesso de teste às FERRAMENTAS (FASE 8) ---------------------------
    const UIHierarchyView& hierForTest() const { return hierView_; }
    UIHierarchyView& hierMutForTest() { return hierView_; }
    const UILibrary& libraryForTest() const { return lib_; }
    int tabFerrForTest() const { return tabFerr_; }
    bool painelFerrVisForTest() const {
        const PaintStyle* p = rend_.find_paint(btnTabHier_);
        return (p != nullptr) && p->visible;
    }
    UID hierRowForTest(int i) const {
        return (i >= 0 && i < kFerrRows) ? hierRowPool_[i] : UID{};
    }
    UID bibRowForTest(int i) const {
        return (i >= 0 && i < kBibRows) ? bibRowPool_[i] : UID{};
    }
    UID btnTabHierForTest() const { return btnTabHier_; }
    UID btnTabBiblForTest() const { return btnTabBibl_; }
    UID btnAddForTest() const { return btnAdd_; }
    UID btnDelForTest() const { return btnDel_; }
    UID btnUpForTest() const { return btnUp_; }
    UID btnDnForTest() const { return btnDn_; }
    std::size_t docSizeForTest() const { return doc_.size(); }

    // ---- acesso de teste ao INSPECTOR (o complemento da FASE 7) ----------
    /// O modelo do Inspector (as leituras/escritas pelas tabelas REAIS).
    UIInspector& inspectorForTest() { return inspector_; }
    /// O modo INSP está ligado (o opt-in: sem ele o feed segue F6/F7 exacto).
    bool inspModeForTest() const { return inspMode_; }
    /// O rect do painel do Inspector (false sse não montado).
    bool inspPanelRectForTest(float* x, float* y, float* w, float* h) const {
        return rectForTest(painelInsp_, x, y, w, h);
    }
    /// Os campos do painel (os alvos do IME — os testes lhes tocam).
    UID btnInspForTest() const { return btnInsp_; }
    UID fldNomeForTest() const { return fldNome_; }
    UID fldPosxForTest() const { return fldPosx_; }
    UID fldPosyForTest() const { return fldPosy_; }
    UID fldRotForTest() const { return fldRot_; }
    UID fldEscxForTest() const { return fldEscx_; }
    UID fldEscyForTest() const { return fldEscy_; }
    UID fldAlfaForTest() const { return fldAlfa_; }
    UID fldTextoForTest() const { return fldTexto_; }
    UID fldValorForTest() const { return fldValor_; }
    UID fldImagemForTest() const { return fldImagem_; }
    /// O rótulo do TIPO (a linha só-leitura do painel).
    UID lblTipoForTest() const { return lblTipoValor_; }
    /// O rect da raiz (o sítio do painel — píxeis/afirmações por posição).
    /// FASE 7-complemento: a raiz ganhou o PAPEL de BANCADA invisível (o
    /// painel de vidro dos 17 é o FILHO painelDemo_) — o contrato do teste
    /// segue o MESMO: o rect devolvido é o do PAINEL DEMO (o sítio de
    /// sempre, os mesmos números).
    bool rootRectForTest(float* x, float* y, float* w, float* h) const;
    /// O rect de QUALQUER componente (a consulta O(1) da tabela da F2).
    bool rectForTest(UID id, float* x, float* y, float* w, float* h) const;
    /// O estado de um componente (a tabela da F5) e a pintura (a da F4).
    const ComponentStyle* styleForTest(UID id) const {
        return comps_.find_style(id);
    }
    /// Escreve uma transformação num componente (o gancho de TESTE da F7:
    /// os gestos agora correm no espaço LOCAL do alvo — a prova vive sob
    /// rotação/escala; TransformStyle é o tipo da FASE 3).
    void setTransformForTest(UID id, const TransformStyle& st) {
        trans_.set_transform(doc_, id, st);
    }
    /// O motor de transformações (a leitura da F7-complemento: o quad
    /// transformado do elemento editado pelo Inspector — a prova de que a
    /// edição chega à MATRIZ REAL, não a um valor solto).
    const UITransformEngine& transForTest() const { return trans_; }
    const PaintStyle* paintForTest(UID id) const {
        return rend_.find_paint(id);
    }
    // os UIDs do documento montado (os testes de input precisam deles)
    UID rootForTest() const { return root_; }
    UID painelDemoForTest() const { return painelDemo_; }
    UID btnMenuForTest() const { return btnMenu_; }
    UID btnContarForTest() const { return btnContar_; }
    UID sliderForTest() const { return slider_; }
    UID barraForTest() const { return barra_; }
    UID toggleForTest() const { return toggle_; }
    UID campoForTest() const { return campo_; }
    UID scrollForTest() const { return scroll_; }
    UID painelScrollForTest() const { return painelScroll_; }
    UID menuForTest() const { return menu_; }
    UID artigoForTest() const { return artigo_; }
    UID imagemForTest() const { return imagem_; }
    UID joystickForTest() const { return joystick_; }
    UID controlosForTest() const { return controlos_; }

private:
    void build_document_();
    void build_inspector_panel_();
    void apply_expanded_state_();
    void update_estado_label_();

    // ---- o INSPECTOR (o complemento da FASE 7) ----------------------------
    /// O UID pertence à SUBÁRVORE do painel do Inspector? (as suas próprias
    /// ferramentas não seleccionam — o Inspector não inspeciona a si mesmo)
    bool is_inspector_uid_(UID id) const;
    /// O UID é um CAMPO do painel (TextInput de edição)?
    bool is_inspector_field_(UID id) const;
    /// A chave de propriedade de um campo ("" sse não é campo).
    const char* insp_field_key_(UID id) const;
    /// O COMMIT de um campo (o Enter do IME): lê o texto do campo, escreve
    /// pela propriedade correspondente no elemento SELECIONADO e refresca
    /// (a escrita pelas TABELAS REAIS via UIInspector).
    void insp_commit_(UID campo);
    /// Mostra/esconde o painel do Inspector (a subárvore inteira).
    void insp_visible_(bool on);
    /// O REFRESH: recolhe as propriedades do seleccionado e escreve os
    /// campos do painel (o campo FOCADO fica intacto — o utilizador escreve).
    void insp_refresh_();
    // ---- as FERRAMENTAS (FASE 8 — hierarquia/biblioteca) ---------------
    /// A montagem do painel de ferramentas (abas + barra de operações +
    /// scroll + os POOLS de linhas).
    void build_tools_panel_();
    /// A subárvore do painel de ferramentas (mostrar/esconder).
    void ferr_visible_(bool on);
    /// A linha i do pool da hierarquia? (−1 se não é linha).
    int hier_row_index_(UID id) const;
    /// A linha i do pool da biblioteca? (−1 se não é linha).
    int bib_row_index_(UID id) const;
    /// O refresh das ferramentas: a vista da hierarquia + as linhas ligadas
    /// + as abas e os pools (por OPERAÇÃO — o dirty marca-se nos eventos).
    /// A JANELA VIRTUAL: as linhas do pool mostram as entradas
    /// [hierScroll_ .. hierScroll_+kFerrRows) da vista — o scroll das
    /// ferramentas é VIRTUAL (o pan vira a janela sobre a lista INTEIRA).
    /// A SELECÇÃO fora da janela AUTO-REVELA (a linha do elemento
    /// seleccionado fica VISÍVEL — a sincronia da ordem §3).
    void ferr_refresh_();
    /// O PAN VIRTUAL das ferramentas: o arrasto (em linhas de 28 px) move
    /// a janela hierScroll_/bibScroll_ sobre a lista total da ABA corrente.
    /// Devolve true sse a janela mudou (o refresh das linhas segue).
    bool ferr_pan_virtual_(int emLinhas);
    /// O SCAN da biblioteca (a validação REAL pelos adaptadores).
    void scan_library_();

    /// O hit-test de um toque (devolve o UID do componente interativo ou
    /// da superfície visível apanhado pelo ponto lógico).
    struct Hit {
        UID uid;
        ComponentKind kind = ComponentKind::Panel;
        bool interactive = false;   // botão/slider/toggle/campo/scroll/joystick/menu/TouchControls
        bool surface = false;       // uma superfície com fill visível (a janela reclama)
    };
    bool hit_test_(const UIComponent& no, const Vec2& p, Hit* out) const;
    /// A zona do joystick do COMPOSTO no espaço local (a MESMA geometria
    /// da pele: círculo joyR = h·0.45 centrado a 22%×50% — F7).
    bool joy_zona_(UID uid, const Vec2& local) const;
    /// Escreve o knob pelo toque LOCAL (o standalone e o composto — os
    /// centros/alcances da pele da F5 — F7).
    void joy_atualiza_(UID uid, ComponentKind kind, const Vec2& local);
    /// O RELEASE de um gesto reclamado (o commit por tipo: dispara/flipa/
    /// foca/mola). Devolve true sse disparou a acção.
    bool pointer_release_(std::uint32_t slot, const InputState& input);
    void fire_action_(ComponentKind kind, UID id);

    // ---- os 17 (os UIDs do documento montado) ----------------------------------
    UID root_{}, painelDemo_{}, btnMenu_{}, btnInsp_{}, card_{}, coluna_{},
        lblEstado_{}, btnContar_{},
        slider_{}, barra_{}, toggle_{}, campo_{}, scroll_{}, painelScroll_{},
        colunaScroll_{}, menu_{}, artigo_{}, imagem_{}, linha_{}, joystick_{},
        controlos_{};

    // ---- o INSPECTOR (o complemento da FASE 7) -----------------------------
    UIInspector inspector_;        // o modelo (as tabelas REAIS de sempre)
    bool inspMode_ = false;       // o opt-in: ligado pelo botao «insp»
    bool inspDirty_ = false;      // o refresh pendente (por OPERACAO)

    // o painel do inspector (os UIDs da montagem)
    UID painelInsp_{}, inspCard_{}, inspColuna_{}, lblTipoValor_{};

    /// O painel de ferramentas (FASE 8): a hierarquia e a biblioteca em
    /// abas — as linhas da lista pelo POOL fixo de botões com a JANELA
    /// VIRTUAL (a cura da D3: TODAS as entradas da vista ficam ALCANÇÁVEIS
    /// pelo arrasto — o offset avança sobre a lista inteira, as linhas do
    /// pool mostram a janela [offset .. offset+rows)).
    static constexpr int kFerrRows = 12;
    static constexpr int kBibRows = 8;
    UID painelFerr_{}, tabsRow_{}, btnTabHier_{}, btnTabBibl_{}, opsRow_{},
        btnAdd_{}, btnDel_{}, btnUp_{}, btnDn_{}, scrollFerr_{},
        painelScrollFerr_{}, colunaHier_{}, colunaBibl_{};
    UID hierRowPool_[kFerrRows] = {};
    UID bibRowPool_[kBibRows] = {};
    UIHierarchyView hierView_;   // a vista achatada da árvore VIVA
    UILibrary lib_;              // a biblioteca dos recursos REAIS
    int tabFerr_ = 0;           // 0=hierarquia · 1=biblioteca
    int hierCount_ = 0;         // as linhas da última vista
    int hierScroll_ = 0;       // a JANELA virtual: o índice da 1.ª linha visível (D3)
    int bibScroll_ = 0;        // idem na biblioteca (D3)
    int hierVis_ = 0;          // as linhas VISÍVEIS de facto (a janela FÍSICA do scroll — D3)
    int bibVis_ = 0;           // idem na biblioteca
    UID hierRevelada_{};       // a selecção que a janela JÁ revela (a auto-revelação só MEXE na MUDANÇA — nunca cola a janela ao seleccionado)
    float hierRowBase_[kFerrRows][4] = {};  // o fill BASE de cada linha (a cura do realce composto D15: o +25% aplica-se SEMPRE sobre a base — nunca sobre o já realçado)
    bool hierRowSel_[kFerrRows] = {};       // a linha estava acesa na passagem anterior?
    std::vector<std::string> catRefs_;   // o catálogo em STASH (main entrega)
    UID rowNome_{}, rowTipo_{}, rowPosx_{}, rowPosy_{}, rowRot_{}, rowEscx_{},
        rowEscy_{}, rowAlfa_{}, rowTexto_{}, rowValor_{}, rowImagem_;
    UID fldNome_{}, fldPosx_{}, fldPosy_{}, fldRot_{}, fldEscx_{}, fldEscy_{},
        fldAlfa_{}, fldTexto_{}, fldValor_{}, fldImagem_;

    // ---- os gestos por slot (o rasto do feed) ----------------------------------
    struct Track {
        UID uid{};                 // o componente reclamado
        ComponentKind kind = ComponentKind::Panel;
        Vec2 start{};               // o ponto do PRESS no espaço LOCAL do
                                     // alvo (a âncora do gesto — F7: o dy do
                                     // pan e as fracções seguem CORRECTAS sob
                                     // rotação/escala pelo picking da F3)
        Vec2 last{};               // o ponto lógico do último move
        float panBase = 0.f;       // o offset do scroll ao pegar
        bool joy = false;          // F7: nasceu na ZONA do joystick do composto
        bool list = false;         // D3: o press numa LINHA das ferramentas —
                                     // o arrasto vira a JANELA VIRTUAL
        float panY0 = 0.f;         // D3: o doc-y do PRESS (a âncora do pan virtual)
        bool active = false;
    };
    Track track_[kSlots] = {};

    UID focused_{};                // o TextInput com o foco do IME
    bool expanded_ = false;        // o painel abre pelo botão (o footprint pequeno)
    std::uint64_t taps_ = 0;       // o contador do botão (o rótulo ecoa)
    std::uint64_t actions_ = 0;    // os eventos disparados
    std::uint32_t lastClaim_ = 0;  // a última máscara do feed (a prova do claim)

    ActionFn action_ = nullptr;
    void* actionUser_ = nullptr;
    ImeFn ime_ = nullptr;
    void* imeUser_ = nullptr;

    bool ready_ = false;

    // o último rect da JANELHA 3D (o dock re-acoda ao expandir/recolher:
    // a âncora é à aresta INFERIOR — a altura muda e o painel cresce PARA
    // CIMA no MESMO frame, sem o glitch de um frame fora do sítio)
    float dockVr_[4] = {0.f, 0.f, 0.f, 0.f};
    bool dockValid_ = false;

    // a pilha UI2 completa (UM de cada — a ÚNICA instância; o MESMO ciclo
    // de sempre: documento + tabelas laterais + emissor + assets)
    UIDocument doc_{"ui2-app"};
    UILayoutEngine layout_;
    UITransformEngine trans_;
    UIRenderer rend_;
    UIComponentStyles comps_;
    UIAsset assets_;
    FontAtlasSource fonteAdaptador_{nullptr};
    GpuAssetsSource imagensAdaptador_{nullptr, 0u};
    Mat2D frameMat_ = Mat2D::identity();   // lógico→físico (recomputa no resize)
};

} // namespace ui2
} // namespace vv
