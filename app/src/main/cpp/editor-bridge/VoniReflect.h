#pragma once
// editor-bridge/VoniReflect.h — A V.ONI LÊ/ESCREVE A TABELA DO INSPECTOR
// (1.2.25 · o adendo V.ONI do Bloco F da fase dos prints 1.2.19).
//
// O PEDIDO do dono: a V.ONI é a linguagem ÚNICA da engine — tudo o que o
// Inspector edita, o script lê e escreve PELA MESMA TABELA (o
// ComponentProps — a fonte única da 1.2.13; o gate R-078 afere o trio
// publicação↔escrita↔serializer contra ELA). Os nomes são os do registo
// (AguaComp, AudioPlayer, Control…) e os campos os MESMOS ids do
// setComponentProp — o script e o Inspector NÃO podem divergir.
//
//   get:  tic.COMPONENTE.campo         → voni::Value
//   set:  tic.COMPONENTE.campo=valor   → a defesa é a do pd.write de
//         sempre (tipos estritos, clamps, afterSet — o MESMO caminho da
//         bridge; nenhuma escrita silenciosa falada)
//
// OS TIPOS (a tabela → a linguagem):
//   Num 'n'   → Num          · escrita aceita Num/Int
//   Bool 'b'  → Bool         · escrita aceita Bool
//   Str 's'   → Txt          · escrita aceita Txt
//   Choice 'e'→ Txt (o id canónico — o MESMO do .goni; o write valida)
//   Asset 't' → Txt (o caminho)  · escrita aceita Txt
//   Vec 'a' 3 → Vec3 (o .x/.y/.z da cadeia segue a funcionar)
//              · escrita aceita Vec3
//   Vec 'a' 4 → Txt "r,g,b,a" (a linguagem NÃO tem Vec4; escreve-se o
//              Texto com os 4 — nunca um Vec3 que mudaria o alfa em
//              silêncio)
//
// Os ERROS ENSINAM (o padrão da casa): o componente fora da tabela · o
// TIC sem o componente (diz o attach) · a prop desconhecida · a
// só-de-leitura · o tipo que não serve.
#include <string>

#include "voni/Voni.h"

namespace vv {

class Scene;
struct Tic;

namespace bridge {

// lê UMA prop pela tabela (o protocolo da tabela → voni::Value)
bool compPropGetVoni(Scene& s, Tic& t, const char* comp, const char* prop,
                     voni::Value& out, std::string& err);

// escreve UMA prop pela tabela (voni::Value → o Json do protocolo →
// pd.write + afterSet — o MESMO caminho do setComponentProp da bridge)
bool compPropSetVoni(Scene& s, Tic& t, const char* comp, const char* prop,
                     const voni::Value& v, std::string& err);

} // namespace bridge
} // namespace vv
