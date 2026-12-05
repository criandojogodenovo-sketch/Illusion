#pragma once
// components/DialogComp.h — O DIÁLOGO (1.2.12 · ADR-008 P3: os NPCs e os
// diálogos do dono).
//
// O pedido do dono (FASE 5 · ADR-008 §Decisão 3): um componente Dialog
// (lista de falas + opções + alvo) + o painel UiRuntime + o comando V.ONI
// `dialog(nome)` para abrir. Este header é o CONTEÚDO (os dados); o
// runtime do painel vive em ui/DialogRuntime.{h,cpp} (a máquina de
// estados + o feed do dedo + o draw — GL-free no núcleo, o padrão
// PlayWidgets da 1.2.7).
//
// O MODELO (ramos e condições, o pedido da FASE 5): cada FALA pode ter
// até 2 OPÇÕES (o ecrã 800×360 dp — o limite honesto do ADR-008 §riscos
// «painéis de diálogo têm limite de linhas»). Cada opção traz:
//   · o RÓTULO (o texto do botão; "" = a opção não existe)
//   · o DESTINO (i32: -1 = fechar o diálogo; 0..N = a linha seguinte a
//     mostrar — o SALTO é a RAMIFICAÇÃO)
//   · a CONDIÇÃO (uma EXPRESSÃO V.ONI em texto, avaliada na hora pela
//     V.ONI do próprio TIC — ui/DialogRuntime pede ao VoniSystem; ""
//     = sempre visível; a condição FALSA esconde a opção)
//   · os COMANDOS (comandos V.ONI em texto, corridos ao ESCOLHER —
//     playSound/destroy/dialog… o MESMO registo de sempre)
//
// A FALA sem opções visíveis AVANÇA por toque (a próxima linha; a última
// fecha) — a conversa linear fica natural sem config nenhuma.
//
// O ÁUDIO por linha fica FORA (a decisão do ADR-008 §3: «sem áudio por
// linha até a gravação valer a pena»); o `playSound` nos COMANDOS cobre
// o efeito.
//
// Campos (a aba Diálogos edita; o serializer grava SÓ o "dlg" quando há
// falas — projeto antigo fica byte a byte):
//   falas — a lista (o teto kMaxFalas corta na clampFields)
//
// GL-free: corre nos testes do CI Linux (os pins afiram o round-trip e
// as clamps).
#include "core/Component.h"
#include "core/Types.h"

#include <string>
#include <vector>

namespace vv {

class DialogComp : public Component {
public:
    // os tetos da casa (o clampFields afere; documentados — o ecrã
    // 800×360 e o texto do painel cabem)
    static constexpr u32 kMaxFalas   = 64;    // o teto da conversa
    static constexpr u32 kMaxTexto   = 200;   // chars por fala/rótulo
    static constexpr u32 kMaxComando = 160;   // chars por bloco de comandos

    // UMA FALA do diálogo (a linha + as 2 opções de ramificação)
    struct Fala {
        std::string who;    // quem fala (o nome no painel; "" = sem nome)
        std::string text;   // a fala
        // a opção A (a de cima) — rótulo "" = não existe
        std::string optA;
        std::string optB;         // a opção B (a de baixo)
        i32 nextA = -1;           // -1 = fechar; 0..N = a linha do salto
        i32 nextB = -1;
        std::string condA;        // condição V.ONI da opção ("" = sempre)
        std::string condB;
        std::string cmdA;         // comandos V.ONI ao escolher ("" = nada)
        std::string cmdB;

        bool hasOptions() const {
            return !optA.empty() || !optB.empty();
        }
    };

    std::vector<Fala> falas;

    // a clamp de defesa (o padrão WaterComp/VegetationComp: nada de
    // comportamento novo por corrupção — os tetos cortam, o texto trunca)
    void clampFields() {
        if (falas.size() > kMaxFalas) {
            falas.resize(kMaxFalas);
        }
        for (Fala& f : falas) {
            if (f.who.size() > kMaxTexto) {
                f.who = f.who.substr(0, kMaxTexto);
            }
            if (f.text.size() > kMaxTexto) {
                f.text = f.text.substr(0, kMaxTexto);
            }
            if (f.optA.size() > kMaxTexto) {
                f.optA = f.optA.substr(0, kMaxTexto);
            }
            if (f.optB.size() > kMaxTexto) {
                f.optB = f.optB.substr(0, kMaxTexto);
            }
            if (f.condA.size() > kMaxTexto) {
                f.condA = f.condA.substr(0, kMaxTexto);
            }
            if (f.condB.size() > kMaxTexto) {
                f.condB = f.condB.substr(0, kMaxTexto);
            }
            if (f.cmdA.size() > kMaxComando) {
                f.cmdA = f.cmdA.substr(0, kMaxComando);
            }
            if (f.cmdB.size() > kMaxComando) {
                f.cmdB = f.cmdB.substr(0, kMaxComando);
            }
            // o SALTO vive no intervalo válido: destino além da última
            // linha fecha o diálogo (o honesto "acabou", nunca índice
            // fantasma) — recalculado pelo runtime com o tamanho VIVO
            // (aqui só o piso: destinos negativos fora do -1 canônico
            // viram fechar)
            if (f.nextA < -1) f.nextA = -1;
            if (f.nextB < -1) f.nextB = -1;
        }
    }

    // o nome canónico do componente (o serializer/Inspector)
    static const char* compName() { return "DialogComp"; }
};

// ---------------------------------------------------------------------------
// 1.2.12 — AS PURAS DO DIÁLOGO. O destino do SALTO resolvido contra o
// tamanho VIVO da lista (o clampFields só afera o piso; aqui o teto):
// destino >= falas.size() = FECHAR (a conversa acabou — nunca um índice
// fantasma a crashar o painel).
// ---------------------------------------------------------------------------
namespace dlgdata {

// o destino VALIDADO de uma opção: -1 = fechar; 0..size-1 = salto
inline i32 resolveNext(i32 next, size_t falasCount) {
    if (next < 0) return -1;                      // fechar (o -1 canônico)
    if (static_cast<size_t>(next) >= falasCount) {
        return -1;   // além do fim = acabou (o honesto, nunca fantasma)
    }
    return next;
}

} // namespace dlgdata
} // namespace vv
