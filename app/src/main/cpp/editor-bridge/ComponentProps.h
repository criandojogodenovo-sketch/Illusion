#pragma once
// editor-bridge/ComponentProps.h — A REFLEXÃO POR COMPONENTE (1.2.13 · a
// fase de paridade e reparação do dono).
//
// O PEDIDO (a auditoria do dono, 1.2.12): «em vez de registar campo a
// campo, publica todas as props do componente pela mesma tabela que o
// motor usa (reflexão por componente), com tipos (número, bool, cor,
// vector, texto, enum, asset)». Até aqui o caminho de UM campo do
// Inspector vivia em TRÊS sítios da bridge (a publicação no
// componentsJson, a lista branca no setComponentPropValue e o serializer
// — o trio que o R-078 vigia); a tabela AQUI é a FONTE ÚNICA da
// publicação E da escrita: a bridge PERCORRE a tabela, o motor detém os
// metadados e o gate R-078 continua a aferir o trio contra ELA.
//
// O CONTRATO de cada PropDesc (nenhum campo fora da tabela é editável;
// nenhum campo da tabela fica sem leitura/escrita):
//   · id      — a chave do setComponentProp (o MESMO de sempre; a UI e
//               os pins antigos não mudam um byte);
//   · type    — Num(n) · Bool(b) · Str(s) · Vec(a) · Choice(e) · Asset(t)
//               (o vocabulário do protocolo 2 + o asset da fase de
//               paridade: caminho com o picker dos importados);
//   · read    — o VALOR como string do protocolo ("%.4g" p/ números,
//               "sim/não" p/ bools, "a,b,c" p/ vetores, o id da escolha,
//               o caminho do asset — com o placeholder honesto "(sem)");
//   · write   — a defesa vive AQUI (tipos estritos, clamps, re-nascimentos
//               — o MESMO comportamento da lista branca de sempre);
//   · visible — a condição por estado (o range só existe se a luz não for
//               direcional; os raios 3D só com o posicional ligado…).
//
// CAMADAS: lê components/ (os tipos) e core/Json.h — NÃO lê ui/ e NÃO
// desenha. O afterSet é o pós-escrita DO COMPONENTE (clampFields,
// resetRuntime, applyWeatherToTarget — os efeitos que vivem no motor).
#include "core/Types.h"
#include "core/Json.h"

namespace vv {

// (forwards no nível vv — um Handle/ComponentStore declarado DENTRO de
// bridge seria OUTRO tipo: a lição da compilação desta 1.2.25)
struct Handle;
class ComponentStore;

class Scene;
class Tic;

namespace bridge {

// o tipo da prop — o vocabulário do protocolo (n/b/s/a/e) + o asset
enum class PType : u8 {
    Num,     // 'n' — número com min/max/step
    Bool,    // 'b' — sim/não
    Str,     // 's' — texto livre
    Vec,     // 'a' — array de f32 (vecN componentes; hex = cor)
    Choice,  // 'e' — enumeração por id canónico
    Asset,   // 't' — caminho de asset (o picker dos importados)
};

struct PChoice {
    const char* id;     // o valor canónico (o MESMO do .goni)
    const char* label;  // o rótulo PT
};

struct PropDesc {
    const char* id;      // o contrato do setComponentProp
    const char* label;   // o rótulo PT do Inspector
    PType       type;
    bool        writable;
    double      minV, maxV, step;      // Num/Vec (os limites da edição)
    u8          vecN;                  // 3 ou 4 (Vec)
    bool        hex;                   // cor: o chip/seletor na UI
    bool        linear;                // cor LINEAR (o seletor converte à exibição)
    const PChoice* choices;            // Choice (termina em {nullptr,nullptr})
    // a condição de publicação (nullptr = publica sempre) — o range da luz
    // direcional, os raios 3D do áudio, os campos por kind do Control…
    bool (*visible)(const void* comp);
    // o max DINÂMICO (nullptr = maxV) — o inner da Spot lê o outer CORRENTE
    double (*maxFn)(const void* comp);
    Json  (*read)(const void* comp);               // o valor (string do protocolo)
    bool  (*write)(void* comp, const Json& value); // a defesa vive AQUI
};

struct CompDesc {
    const char* name;    // a chave do registo (attach/detach/setComponentProp)
    const char* label;   // o título no Inspector
    const PropDesc* props;
    u16         nProps;
    const char* hint;    // a dica sob os campos (nullptr = sem)
    // o rótulo DINÂMICO (nullptr = label) — o Control nomeia-se pelo kind
    const char* (*labelFn)(const void* comp);
    // o pós-escrita DO COMPONENTE (nullptr = sem): clampFields,
    // resetRuntime, applyWeatherToTarget — os efeitos que pertencem ao
    // motor, não à prop individual
    void (*afterSet)(Scene& s, Tic& t, void* comp);
};

// a tabela INTEIRA por nome de componente (nullptr se desconhecido — a
// bridge recusa como sempre). A ORDEM dos CompDesc no ficheiro .cpp é a
// ORDEM de publicação no Inspector (a ordem de sempre, byte a byte).
const CompDesc* compDescOf(const char* name);

// a INSTÂNCIA do componente pelo nome do registo (o espelho do attach:
// o nome do kAllComps == o nome no ComponentRegistry == o storage do
// tipo) — 1.2.25 (adendo V.ONI): sai do EditorBridge.cpp para a tabela
// (a reflexão lê e escreve POR ELA; a V.ONI e a bridge partilham o
// MESMO caminho). nullptr = o TIC não tem esse componente.
void* componentByName(ComponentStore& cs, Handle h, const std::string& name);

// utilitário do protocolo: o char do tipo ('n'/'b'/'s'/'a'/'e'/'t')
char pTypeChar(PType t);

} // namespace bridge
} // namespace vv
