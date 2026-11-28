#pragma once
// editor-bridge/EditorBridge.h — A PONTE EDITOR↔ENGINE do ILLUSION (Etapa 1
// do ROADMAP, antecipada ao mínimo que a reconstrução Compose precisa).
//
// O CONTRATO (ROADMAP-ILUSION.md §6, decisão D-2 aplicada):
//   · A UI Compose NÃO toca no estado da engine — fala SÓ com esta ponte;
//   · Comandos são ASSÍNCRONOS: o lado JNI enfileira (mutex curto) e o
//     FRAME LOOP da engine drena no ponto SEGURO (bridge::frameTick, logo
//     depois do drain do InputState) — a thread de render NUNCA bloqueia
//     à espera da UI e a UI nunca espera a engine;
//   · O estado volta por SNAPSHOTS IMUTÁVEIS: o frameTick constrói o JSON
//     de estado (árvore de TICs, seleção, transform, componentes, consola,
//     estatísticas, play) e publica por troca de string (o lado JNI lê
//     uma CÓPIA sob o mesmo mutex curto) — o padrão PlaySnapshot é o molde;
//   · Operações de ficheiros correm NA THREAD DA ENGINE via ProjectStorage
//     (o MESMO caminho SAF/Fs do editor C++ — scoped storage respeitado
//     por construção; uma operação que falhou devolve false e a CAUSA no
//     fsResults do snapshot — nunca um sucesso fingido);
//   · Miniaturas: o frameTick materializa até kThumbBudget PNGs por frame
//     (ThumbIndex — o MESMO índice do browser C++) num registo de blobs
//     limitado (LRU); o JNI copia os bytes sob mutex — decode fica no lado
//     Kotlin (assíncrono, fora da render path).
//
// THREADING (o mapa):
//   thread JNI (main Android)  : enqueueCommand / snapshotCopy / blobCopy /
//                                ping / install / shutdown
//   thread engine (android_main): frameTick (drain + executar + publicar)
//   As estruturas partilhadas: fila de comandos (deque+mutex), o snapshot
//   (string+mutex) e os blobs (map+mutex) — críticos de microssegundos,
//   nunca na render path.
//
// GL-free / Android-free: compila e roda na suíte do CI Linux (os testes
// test_editor_bridge.cpp instalam um Host com Scene+FakeStorage reais).
// A bridge NÃO conhece a UI (nem a C++ nem a Compose) — é a única
// superfície que os dois lados partilham.
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "core/Handle.h"
#include "core/ProjectStorage.h"
#include "core/Types.h"
#include "render/DrawStats.h"

namespace vv {

class Scene;
struct Tic;

namespace bridge {

// versão do CONTRATO da bridge (o ping do lado Kotlin confere; mudanças
// incompatíveis no JSON sobem este número — a UI recusa falar com uma
// bridge mais velha em vez de mentir com parse quebrado)
constexpr u32 kProtocol = 1;

// orçamento de miniaturas materializadas por frameTick (o browser pede;
// a engine serve devagar — 2 por frame nunca rouba o orçamento do render)
constexpr int kThumbBudget = 2;
// teto do registo de blobs (LRU simples por tick de uso)
constexpr int kBlobMaxEntries = 96;
// teto de UM blob (thumb 256×256 PNG típico 20–120 KB; 512 KB = defesa)
constexpr size_t kBlobMaxBytes = 512u * 1024u;

// ---- o lado da ENGINE instala isto (main.cpp, 1 chamada) ----------------
struct Host {
    // estado LIDO pela bridge (ponteiros vivos enquanto a engine viver)
    Scene*          scene = nullptr;        // a cena ATIVA
    // o storage vem por FUNÇÃO: o unique_ptr do main troca entre projetos
    // — um ponteiro cru instalado no boot ficaria VELHO (o acesso é no
    // frame, sempre ao ATIVO; nullptr = sem projeto aberto)
    ProjectStorage* (*storage)() = nullptr;
    Handle*         selected = nullptr;    // &g_editor.selected
    const bool*     playMode = nullptr;    // &g_editor.playMode
    const bool*     paused = nullptr;      // &g_editor.paused
    const f32*      fps = nullptr;         // o fps do status line
    const DrawStats* drawStats = nullptr;  // os contadores da FONTE ÚNICA
    const char*     (*projectName)() = nullptr;   // nome do projeto aberto
    const char*     (*activeScene)() = nullptr;   // cena ativa do manifesto

    // o job de import (atómicos do g_importJob — leitura segura)
    const std::atomic<bool>* importActive = nullptr;
    const std::atomic<u64>*  importBytesDone = nullptr;
    const std::atomic<u64>*  importBytesTotal = nullptr;

    // AÇÕES que vivem no main.cpp (a bridge não as duplica — chama as
    // MESMAS funções que os botões C++ chamam; ponteiros de função porque
    // as originais vivem em anonymous namespace)
    void  (*enterPlay)() = nullptr;
    void  (*leavePlay)() = nullptr;
    void  (*setPaused)(bool) = nullptr;
    Handle (*createTicPreset)(const char* preset) = nullptr;  // invalid=erro
    bool  (*deleteTic)(Handle) = nullptr;                     // undoável
    bool  (*renameTic)(Handle, const char*) = nullptr;
    bool  (*startImport)(const char* absPath, const char* safeName) = nullptr;
    void  (*refreshCatalog)() = nullptr;   // pós file-op (meshes/textures)
    int   (*gizmoMode)() = nullptr;        // 0=mover 1=rodar 2=escalar
    void  (*setGizmoMode)(int mode) = nullptr;
    void  (*resetCamera)() = nullptr;      // o «Repor câmara» da 0.12-Z2 F2
    // touch → InputState (o MESMO estado puro do AInputQueue; o overlay
    // Compose injeta os toques da zona do viewport por aqui)
    void  (*touchDown)(f32 x, f32 y, i32 pointerId) = nullptr;
    void  (*touchMove)(f32 x, f32 y, i32 pointerId) = nullptr;
    void  (*touchUp)(f32 x, f32 y, i32 pointerId) = nullptr;
};

// instala/desinstala (android_main arranque/termo; idempotente)
void install(const Host& host);
void shutdown();
bool installed();

// ---- lado JNI (thread Android main; NÃO toca na Scene) ------------------
// enfileira um comando JSON (objeto {"op": "..."}). Devolve true se foi
// aceito (formato mínimo validado AQUI; semântica na engine). Comandos
// desconhecidos viram linha E/ na consola — a UI vê o erro no snapshot.
bool enqueueCommand(const char* json, size_t len);

// CÓPIA do último snapshot publicado ("" se ainda nenhum — a UI mostra o
// estado de carregamento honesto, nunca dados velhos fingindo-se atuais)
std::string snapshotCopy();

// CÓPIA dos bytes de um blob pedido ("thumb:<rel>") — false = ausente (a
// UI pede de novo no próximo tick; o frameTick materializa devagar)
bool blobCopy(const std::string& key, std::vector<u8>& out);

// ping de sanidade: "ok <protocolo> <projeto>" ou "nok"
std::string ping();

// ---- lado ENGINE (thread do android_main) --------------------------------
// drena a fila, executa, publica o snapshot (throttle interno) e serve
// miniaturas. Chamado 1× por frame ANTES do draw da UI.
void frameTick(f32 dt);

// liga/desliga o overlay Compose na engine: quando ON, o main.cpp deixa de
// desenhar os painéis C++ (o viewport ganha o contentRect inteiro — o
// MESMO efeito visual do modo Play, sem tocar no playMode). O fallback
// (overlay OFF) devolve o editor C++ INTACTO — nenhuma funcionalidade é
// removida, é a coexistência de transição do ROADMAP §5-3.
bool composeOverlayActive();

} // namespace bridge
} // namespace vv
