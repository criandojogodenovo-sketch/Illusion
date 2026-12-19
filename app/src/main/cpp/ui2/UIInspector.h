#pragma once
// ui2/UIInspector.h — ILLUSION UI 2.0 (FASE 7 — o INSPECTOR: o complemento).
//
// POSIÇÃO NA ARQUITECTURA (a ordem do complemento da FASE 7): o MODELO de
// inspecção e edição das propriedades dos elementos da UI2 — a ferramenta
// que o painel do hospedeiro (UIApp) apresenta. ASSENTE nos sistemas
// REAIS das FASES 1–5: lê o nome/tipo/pais/filhos do UIDocument (F1), o
// rect-base e o estilo de layout do UILayoutEngine (F2), a transformação
// do UITransformEngine (F3 — escreve por set_transform, o caminho SEGURO
// que invalida o nó e a subárvore; NÃO há segundo sistema de matrizes),
// a pintura do UIRenderer (F4 — set_paint/find_paint) e o estado dos 17
// do UIComponentStyles (F5). NÃO cria tabelas novas: o Inspector é um
// SERVIÇO de leitura/escrita sobre as tabelas LATERAIS de sempre —
// «conforme os dados realmente suportados», nada inventado.
//
// O MODELO DE PROPRIEDADES (a honestidade da ordem):
//  · cada propriedade tem uma CHAVE estável («pos.x», «rot», «texto»…) e um
//    TIPO (Info = só leitura; Text = editável por texto; Float = editável
//    por número);
//  · a LISTA por elemento deriva do TIPO de componente (ComponentKind) e
//    do estado REAL das tabelas: um Slider expõe «valor/vmin/vmax», um
//    Texto NÃO; um Image expõe «imagem», um Botão NÃO; «largura/altura»
//    só quando o modo do eixo é Fixed (a dimensão explícita é o campo
//    real; Stretch/Hug não têm número para editar). NENHUM campo falso.
//  · as propriedades de transformação (pos/rot/escala/pivô) escrevem pelo
//    TransformStyle da FASE 3 — matrizes, cache e INVALIDAÇÃO do motor de
//    sempre (afervado: needs_update sobe, update limpa, a global segue).
//
// A SELECÇÃO (a sincronização exigida): o Inspector guarda o UID
// seleccionado; select() valida contra o documento (só elementos
// ANEXADOS); a leitura (collect) verifique-se sozinha — um elemento
// REMOVIDO auto-limpa a selecção (nunca apresenta propriedades de um
// elemento que já não existe). clear_selection() explicita. O hospedeiro
// liga a selecção do VIEWPORT (o press sobre um elemento) a este estado;
// a Hierarquia da FASE 8 usará o MESMO estado (sem o duplicar).
//
// SANIDADE (o contrato da casa): NaN/infinito em set_float é RECUSADO
// (o estado fica intacto — nunca um valor lixo nas tabelas); chaves
// desconhecidas ou não suportadas pelo tipo recusam; propriedades Info
// recusam escrita; os campos respeitam os limites do sistema (pivô/alfa
// clamp01, inset/espacamento/borda ≥ 0, o texto trunca aos buffers FIXOS
// da F5). Tudo determinístico, afervado em teste.
//
// DESEMPENHO (Realme C33): collect() é por OPERAÇÃO (selecção/refresh do
// painel — nunca por frame); os buffers são MEMBROS FIXOS (zero alocação:
// a lista de propriedades vive num array de kMaxProps entradas, os textos
// em buffers char[112]); set_* é O(1) + a invalidação dos motores. Sem
// cache próprio para estragar: cada leitura vai às tabelas REAIS.
#include <cstddef>
#include <cstdint>

#include "ui2/UID.h"

namespace vv {
namespace ui2 {

class UIDocument;
class UILayoutEngine;
class UITransformEngine;
class UIComponentStyles;
class UIRenderer;
class UIComponent;

/// O Inspector de elementos da UI2 (o modelo — FASE 7, complemento).
class UIInspector {
public:
    /// O tipo de apresentação/edição de uma propriedade.
    enum class PropType : unsigned char {
        Info = 0,   // só leitura (tipo, uid, pai, filhos, rect, knob…)
        Text,       // editável por texto (nome, texto, imagem)
        Float,      // editável por número (pos/rot/escala/alfa/valor…)
    };

    /// Uma propriedade apresentada (a lista vive em buffer FIXO).
    struct Prop {
        const char* key = "";      // a chave estável ("pos.x", "rot"…)
        PropType type = PropType::Info;
        bool editable = false;
        float value = 0.f;          // o valor corrente (Float)
        float vmin = 0.f;           // o piso (Float; vmin==vmax==0 ⇒ livre)
        float vmax = 0.f;           // o teto (Float)
        char text[112] = {};        // o valor como TEXTO (todos os tipos)
    };

    /// Capacidade da lista (o máximo real de um elemento: ~24 com todos
    /// os grupos — folga para os condicionais por tipo).
    static constexpr int kMaxProps = 40;

    /// Os contadores honestos (o Inspector é AFERVADO, não afirmado).
    struct Stats {
        std::uint64_t selects = 0;     // select() aceites
        std::uint64_t select_refused = 0;
        std::uint64_t cleared = 0;     // auto-limpeza de selecção morta
        std::uint64_t collects = 0;    // collect() executados
        std::uint64_t writes = 0;       // set_* aceites
        std::uint64_t write_refused = 0;
    };

    UIInspector() = default;
    ~UIInspector() = default;
    UIInspector(const UIInspector&) = delete;
    UIInspector& operator=(const UIInspector&) = delete;

    // ---- ligação aos sistemas REAIS (o hospedeiro liga os de sempre) ----
    /// Liga o documento + os motores/tabelas de sempre (tudo de leitura e
    /// escrita pelas APIs PÚBLICAS — nenhuma amizade, nenhum backdoor).
    void bind(UIDocument* doc, UILayoutEngine* layout,
              UITransformEngine* trans, UIComponentStyles* comps,
              UIRenderer* rend) noexcept {
        doc_ = doc;
        layout_ = layout;
        trans_ = trans;
        comps_ = comps;
        rend_ = rend;
        selected_ = UID{};
        stats_ = Stats{};
    }
    bool bound() const noexcept { return doc_ != nullptr; }

    // ---- a selecção (a sincronização com o viewport) -----------------------
    /// Selecciona (false sse desligado/elemento desconhecido ou destacado).
    bool select(UID id);
    /// Limpa a selecção (o painel do hospedeiro esconde).
    void clear_selection() noexcept;
    /// O UID seleccionado (0 = nenhuma).
    UID selection() const noexcept { return selected_; }
    /// A selecção continua ANEXADA ao documento? (a verificação da
    /// sincronização: um elemento removido não pode ser inspecionado).
    bool selection_attached() const noexcept;

    // ---- a leitura (as propriedades REAIS do elemento seleccionado) -------
    /// Recolhe a lista de propriedades do seleccionado para o buffer
    /// interno (0 sse sem selecção válida — o auto-clear corre AQUI).
    /// A leitura vai SEMPRE às tabelas reais (nada cacheado entre si).
    int collect();
    /// A entrada i do último collect (nullptr fora do intervalo).
    const Prop* prop(int i) const noexcept;
    /// O índice da chave no último collect (−1 se ausente).
    int find(const char* key) const noexcept;
    /// O valor numérico da chave (Float OU o Info numérico — o rect, os
    /// contadores; o defeito se ausente ou propriedade de TEXTO).
    float prop_float(const char* key, float defeito = 0.f) const noexcept;
    /// O texto da chave no último collect ("" se ausente).
    const char* prop_text(const char* key) const noexcept;

    // ---- a edição (a escrita nas TABELAS REAIS) -----------------------------
    /// Escreve uma propriedade Text (nome/texto/imagem). false sse a
    /// chave não existe, não é Text, ou a selecção caiu.
    bool set_text(const char* key, const char* valor);
    /// Escreve uma propriedade Float (pos/rot/escala/alfa/valor/raio…).
    /// NaN/infinito RECUSADO (o estado fica intacto). false nos mesmos
    /// casos + Info (só leitura).
    bool set_float(const char* key, float valor);

    // ---- diagnóstico ----------------------------------------------------------
    const Stats& stats() const noexcept { return stats_; }
    void reset_stats() noexcept { stats_ = Stats{}; }

private:
    /// O elemento corrente com validação (nullptr sse inválido; o
    /// auto-limpeza corre aqui — a selecção nunca fica podre).
    const UIComponent* selected_node_() noexcept;

    UIDocument* doc_ = nullptr;
    UILayoutEngine* layout_ = nullptr;
    UITransformEngine* trans_ = nullptr;
    UIComponentStyles* comps_ = nullptr;
    UIRenderer* rend_ = nullptr;

    UID selected_{};
    Prop props_[kMaxProps];
    int count_ = 0;
    Stats stats_;
};

} // namespace ui2
} // namespace vv
