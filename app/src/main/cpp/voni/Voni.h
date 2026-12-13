#pragma once
// voni/Voni.h — API PÚBLICA da linguagem V.ONI v0 (0.9.2 §3, §§9-12).
//
// A V.ONI é a linguagem de scripting FECHADA da G.One VV (spec transcrita
// na campanha 0.9.2 — ÚNICA fonte de verdade). Este header é o contrato:
//
//   voni::Error   — erro com LINHA (spec §12: "erros com linha no editor e
//                   no log"; NUNCA crash)
//   voni::Value   — os 7 tipos fechados da spec §4: Int Num Txt Bool Vec2
//                   Vec3 TIC (booleanos true/false)
//   voni::Host    — interface PURA da engine (a ponte vive em
//                   VoniEngineHost; o core NÃO inclui nada da engine —
//                   host-testável no CI Linux)
//   voni::Script  — compila (gramática isolada em VoniGrammar.cpp 🔶) e
//                   corre: top-level 1× → on moment 1× → allmoments/frame
//                   (a "central" que agenda é o VoniSystem na engine)
//
// SANDBOX (spec §12): o core NÃO tem APIs de ficheiro/rede/sistema — o
// isolamento é ESTRUTURAL (não há o que chamar). Budget de instruções por
// tick + profundidade de chamadas 256 com abort legível.
//
// GL-free / Android-free / engine-free: roda nos testes do CI Linux.
#include "core/Types.h"

#include <string>
#include <vector>

namespace voni {

// aliases do engine (vv::) importados — a V.ONI usa a mesma largura fixa
using vv::u8;
using vv::u32;
using vv::u64;
using vv::i32;   // 1.2.5: o voiceId do playSound (a voz AGARRADA à run)
using vv::i64;
using vv::f32;
using vv::f64;

// ---------------------------------------------------------------------------
// tipos fechados (spec §4 🔶: Int, Num, Txt, Bool, Vec2, Vec3, TIC)
// ---------------------------------------------------------------------------
enum class Type : u8 {
    None = 0,
    Int,    // i64
    Num,    // f64
    Txt,    // std::string
    Bool,   // bool
    Vec2,   // 2×f32
    Vec3,   // 3×f32
    Tic,    // referência por NOME a um TIC da cena (resolvido via Host)
};

std::string typeName(Type t);              // "Int"… (nomes da spec)
bool        typeFromName(const char* s, Type& out);   // "Num" → Type::Num

// ---------------------------------------------------------------------------
// valor de run-time
// ---------------------------------------------------------------------------
struct Value {
    Type t = Type::None;
    i64       i = 0;                // Int
    f64       n = 0.0;              // Num
    std::string s;                  // Txt
    bool      b = false;            // Bool
    f32       v2[2] = {0, 0};       // Vec2
    f32       v3[3] = {0, 0, 0};    // Vec3
    std::string tic;                // TIC (nome)

    static Value ofInt(i64 v)               { Value x; x.t = Type::Int; x.i = v; return x; }
    static Value ofNum(f64 v)               { Value x; x.t = Type::Num; x.n = v; return x; }
    static Value ofTxt(std::string v)       { Value x; x.t = Type::Txt; x.s = std::move(v); return x; }
    static Value ofBool(bool v)             { Value x; x.t = Type::Bool; x.b = v; return x; }
    static Value ofVec2(f32 a, f32 b)       { Value x; x.t = Type::Vec2; x.v2[0]=a; x.v2[1]=b; return x; }
    static Value ofVec3(f32 a, f32 b, f32 c){ Value x; x.t = Type::Vec3; x.v3[0]=a; x.v3[1]=b; x.v3[2]=c; return x; }
    static Value ofTic(std::string name)    { Value x; x.t = Type::Tic; x.tic = std::move(name); return x; }

    // componente .x/.y/.z de Vec2/Vec3 (o acesso a propriedades de vetores
    // é na própria linguagem: jogador.pos.x — ver Vm). idx 0..2.
    bool vecComponent(u32 idx, f32& out) const;
    bool setVecComponent(u32 idx, f32 v);   // retorna false se não é Vec
};

// texto "1"/"1.5"/"true"/"[1,2,3]" (para o Inspector e o View P de valores)
std::string valueText(const Value& v);

// ---------------------------------------------------------------------------
// erro com LINHA (spec §12: nunca crash; linha + mensagem legível)
// ---------------------------------------------------------------------------
struct Error {
    bool   ok = true;
    u32    line = 0;      // 1-based; 0 = sem linha (não deveria acontecer)
    std::string message;  // PT, legível, sem jargão
    // 0.9.6 (G2-7e) · O BOTÃO SUBSTITUIR: quando o erro-que-ensina tem
    // equivalente de 1 token (if→exist…), o par viaja COM o erro — o
    // editor acende o botão e troca a palavra no buffer. Vazios = ensina
    // sem substituir (case/default/elif…). O 'break' traz o equivalente
    // do CONTEXTO real da run (ciclo→resume, option→stopand).
    std::string fixFrom;  // a palavra estrangeira (ex.: "if")
    std::string fixTo;    // o equivalente V.ONI (ex.: "exist")

    static Error fine() { return Error{}; }
    static Error fail(u32 line_, const std::string& msg) {
        Error e; e.ok = false; e.line = line_; e.message = msg; return e;
    }
    static Error teach(u32 line_, const std::string& msg,
                       const std::string& from, const std::string& to) {
        Error e = fail(line_, msg);
        e.fixFrom = from;
        e.fixTo = to;
        return e;
    }
};

// ---------------------------------------------------------------------------
// Host — a engine VISTA pela V.ONI (pura; a bridge é VoniEngineHost)
// ---------------------------------------------------------------------------
class Host {
public:
    virtual ~Host() = default;

    // log (View P escreve com prefixo "voni:" — spec §9)
    virtual void log(const char* line) = 0;

    // propriedades de TIC (RTTI §9: jogador.pos / Search.alvo.propriedade)
    // `ticName` = 1º segmento; `chain` = segmentos seguintes ({"pos","x"}).
    // Devolve false + preenche `err` (legível, SEM linha — a Vm acrescenta)
    // se o TIC ou a propriedade não existirem.
    virtual bool getProp(const std::string& ticName,
                         const std::vector<std::string>& chain,
                         Value& out, std::string& err) = 0;
    virtual bool setProp(const std::string& ticName,
                         const std::vector<std::string>& chain,
                         const Value& v, std::string& err) = 0;

    // existe algum TIC ativo com este nome? (resolução de caminhos)
    virtual bool ticExists(const std::string& ticName) = 0;

    // comandos do TIC anfitrião (o dono do componente Script — a "central"
    // define-o antes de cada tick)
    virtual void moveTic(f32 dx, f32 dy, f32 dz) = 0;       // move(x,y,z) — RELATIVO 🔶
    virtual void explodeTic(bool hide) = 0;                 // Explode.TIC.et/.er
    virtual bool importAnim(const std::string& name, std::string& err) = 0;

    // 0.11-S (FASE 3): stop() — PARA a animação do TIC anfitrião (playing=
    // false, tempo a 0 — NÃO é pause: o stop() do par play()/stop() volta
    // ao início). Default "indisponível" — hosts que não animam respondem
    // com erro legível, o script não morre.
    virtual bool stopAnim(std::string& err) {
        (void)err;
        err = "stop(): animação indisponível neste hospedeiro";
        return false;
    }
    // 0.11-S (FASE 3): blend("clip", seg) — CROSSFADE do clip ativo para o
    // clip `clip` em `seg` segundos (o peso 0→1 do AnimationPlayer; ao
    // completar, o clip de destino É o ativo com o tempo contínuo).
    virtual bool blendAnim(const std::string& clip, f32 seconds,
                           std::string& err) {
        (void)clip;
        (void)seconds;
        err = "blend(): animação indisponível neste hospedeiro";
        return false;
    }

    // 0.12-U (3.9b): spawn(tipo, x, y, z) → TIC — CRIA um TIC na cena: o
    // `tipo` é da lista do hospedeiro (a engine: "esfera" e "box", os
    // nomes canónicos do .goni); o TIC nasce ACTIVE/VISIBLE com NOME
    // ÚNICO (o nome novo devolve no outName — é ele que o script usa).
    // O erro vem no `err` (a Vm acrescenta a LINHA). Default
    // "indisponível" — hospedeiros sem cena respondem com erro legível,
    // o script não morre (o padrão do stopAnim/blendAnim).
    virtual bool spawnTic(const std::string& tipo, f32 x, f32 y, f32 z,
                          std::string& outName, std::string& err) {
        (void)tipo;
        (void)x;
        (void)y;
        (void)z;
        err = "spawn(): indisponível neste hospedeiro";
        return false;
    }

    // 0.12-X: lookDelta(dx, dy) — o DELTA do arrasto de olhar (camdrag)
    // acumulado no frame pelo main: a soma de (pos-atual − pos-anterior)
    // dos dedos que a UI NÃO reclamou (controlos de toque/canvas/gizmo),
    // só em Play. O main alimenta a cada frame ANTES da V.ONI tickar (o
    // padrão do g_physics.frame.fwd: o frame alimenta, o tick seguinte
    // consome — e o consumo ZERA o acumulador, o que auto-protege tykers
    // múltiplos: quem consome 2.º recebe zeros). false = sem input no
    // hospedeiro (o camdrag ignora e o script não morre — o padrão do
    // stopAnim/spawnTic).
    virtual bool lookDelta(f32& dx, f32& dy) {
        (void)dx;
        (void)dy;
        return false;
    }

    // nomedacena.transition.for("destino") (spec §9 — NÃO se chama importar)
    // fromName tem de ser a cena ATUAL (decisão 🔶 documentada).
    virtual bool transitionTo(const std::string& fromName,
                              const std::string& toName, std::string& err) = 0;
    virtual std::string currentSceneName() = 0;

    // Search.alvo.função/propriedade — RTTI (v0: só propriedades; a forma
    // "função" devolve erro legível até existirem funções registadas 0.9.3)
    virtual bool search(const std::string& target,
                        const std::vector<std::string>& chain,
                        Value& out, std::string& err) = 0;

    // dt do frame corrente (Deltatime.Increment usa valor × dt — spec §9)
    virtual f64 frameDt() = 0;

    // ---- 1.2.5 (ADR-003 · FASE 1): NO FIM DA VTABLE, APPEND-ONLY 🔶 ------
    // A lição tc7/tc8 do 0.12-Z2-F4 (objetos velhos com headers novos = ABI
    // misturado = SEGV): virtuals novos entram SEMPRE DEPOIS dos existentes
    // — os slots antigos NUNCA se deslocam; um .o velho chamando um slot
    // antigo continua a acertar mesmo com o resto da árvore mista.
    //
    // destroy("alvo") — DESATIVA o TIC alvo (active=false + visible=false —
    // o SOFT-DESTROY da fase 1: sai do jogo — find/forEachActive/física/
    // scripts já não o veem — sem partir as iterações do tick, o sandbox do
    // Play nem o undo; o destroy REAL estrutural, que remove o TIC da cena,
    // é decisão futura que exige o snapshot de EXISTÊNCIA — ver
    // docs/adr/ADR-003-voni.md). Default "indisponível" — hospedeiros sem
    // cena respondem com erro legível, o script não morre (o padrão do
    // stopAnim/spawnTic).
    virtual bool destroyTic(const std::string& ticName, std::string& err) {
        (void)ticName;
        err = "destroy(): indisponível neste hospedeiro";
        return false;
    }
    // playSound("audio/x.gi", volume?, loop?) — toca um clip pelo caminho
    // relativo do projeto; a voz criada fica AGARRADA à run que a pediu
    // (morre com ela: stopSound(), TIC destruído, stop do editor, sair do
    // Play). Default "indisponível" (o padrão do stopAnim).
    virtual bool playSound(const std::string& clipPath, bool loop,
                           f32 volume, i32& voiceId, std::string& err) {
        (void)clipPath;
        (void)loop;
        (void)volume;
        (void)voiceId;
        err = "playSound(): áudio indisponível neste hospedeiro";
        return false;
    }
    // stopSound() — para TODAS as vozes iniciadas por ESTA run.
    // Sem vozes não é erro (nada a parar).
    virtual bool stopSounds(std::string& err) {
        (void)err;
        return true;
    }

    // ---- 1.2.6 (ADR-001 P3) — NO FIM (append-only, a lição ABI) ----------
    // hit()/entered()/exited(): os EVENTOS DE COLISÃO do TIC dono do script.
    // kind: 0 = contacto sólido (hit), 1 = entrada em trigger (entered),
    // 2 = saída de trigger (exited). `alvo` vazio = qualquer; o filtro é o
    // NOME do outro TIC. A leitura CONSOME (o evento é 1×). `out` = houve
    // evento novo que casa. Default "indisponível" (o padrão do stopAnim).
    virtual bool collisionEvent(u8 kind, const std::string& alvo, bool& out,
                                std::string& err) {
        (void)kind;
        (void)alvo;
        (void)out;
        err = "hit(): eventos de colisão indisponíveis neste hospedeiro";
        return false;
    }
    // raycast(px,py,pz, dx,dy,dz, dist, mask) — o NOME do TIC SÓLIDO mais
    // próximo ao longo do raio ("" = nada ao alcance); `err` não-vazio =
    // erro legível. O Host deriva as formas do mundo (bodies + colliders).
    virtual std::string raycast(f32 ox, f32 oy, f32 oz, f32 dx, f32 dy,
                                f32 dz, f32 dist, u8 mask, std::string& err) {
        (void)ox;
        (void)oy;
        (void)oz;
        (void)dx;
        (void)dy;
        (void)dz;
        (void)dist;
        (void)mask;
        err = "raycast(): indisponível neste hospedeiro";
        return "";
    }

    // 1.2.8 (ADR-011) — windForce(x?, y?, z?) — a FORÇA do vento (u/s, o
    // módulo do campo windAt) no ponto; hasPoint=false = a posição do TIC
    // dono do script. Sem vento na cena: 0 (o silêncio — NÃO é erro). O
    // relógio é o da FÍSICA (o MESMO vento que os corpos e as partículas
    // sentem — um vento só).
    virtual f32 windForce(f32 x, f32 y, f32 z, bool hasPoint,
                          std::string& err) {
        (void)x;
        (void)y;
        (void)z;
        (void)hasPoint;
        err = "windForce(): indisponível neste hospedeiro";
        return 0.0f;
    }

    // 1.2.9 (ADR-006) — aguaAltura(x?, z?) — a ALTURA DA SUPERFÍCIE da
    // água (a origem Y do TIC da água + a onda da MESMA fórmula do VS) no
    // ponto; hasPoint=false = a posição do TIC dono do script. Sem água
    // na cena: 0 (o silêncio — NÃO é erro, o MESMO contrato do windForce).
    // O relógio é o da FÍSICA (a onda que o corpo afundado sente é a que
    // o script lê — física e visual nunca divergem).
    virtual f32 aguaAltura(f32 x, f32 z, bool hasPoint,
                          std::string& err) {
        (void)x;
        (void)z;
        (void)hasPoint;
        err = "aguaAltura(): indisponível neste hospedeiro";
        return 0.0f;
    }

    // ---- 1.2.11 (ADR-005 · FASE 4) — NO FIM (append-only, a lição ABI) --
    // playSoundBus(clip, loop, volume, bus): o playSound com o
    // BARRAMENTO do mixer ("efeitos" | "musica" | "interface"; vazio =
    // efeitos). O default DELEGA no playSound quando o barramento é o
    // default (hosts antigos continuam a funcionar; barramento nomeado
    // num host sem mixer = o erro honesto que ENSINA os nomes).
    virtual bool playSoundBus(const std::string& clipPath, bool loop,
                              f32 volume, const std::string& bus,
                              i32& voiceId, std::string& err) {
        if (bus.empty() || bus == "efeitos") {
            return playSound(clipPath, loop, volume, voiceId, err);
        }
        (void)voiceId;
        err = "playSound(): o barramento '" + bus +
              "' não existe (efeitos | musica | interface)";
        return false;
    }
    // uiPressed(alvo?) — True se o BOTÃO de UI com o NOME `alvo` foi
    // PRESSIONADO em Play (o evento de clique do Canva/árvore de UI; a
    // leitura CONSOME, o MESMO contrato 1× do hit()). `alvo` vazio =
    // qualquer botão (o `outName` diz QUAL). Default "indisponível".
    virtual bool pressedEvent(const std::string& alvo, bool& out,
                              std::string& outName, std::string& err) {
        (void)alvo;
        (void)out;
        (void)outName;
        err = "uiPressed(): indisponível neste hospedeiro";
        return false;
    }

    // ---- 1.2.12 (ADR-008 · FASE 5) — NO FIM (append-only, a lição ABI) --
    // dialog(nome): ABRE o painel de diálogo do TIC DialogComp com esse
    // NOME (o runtime do painel vive no main — a FONTE ÚNICA; o host
    // velho dá o erro honesto que ENSINA o caminho).
    virtual bool openDialog(const std::string& ticName, std::string& err) {
        (void)ticName;
        err = "dialog(): diálogos indisponíveis neste hospedeiro";
        return false;
    }
    // dialogClose(): FECHA o diálogo aberto (se houver; sem diálogo não
    // é erro — o fecho idempotente)
    virtual bool closeDialog(std::string& err) {
        (void)err;
        return true;
    }
    // dialogoAtivo() — True se um diálogo está aberto em Play (o
    // `outName` diz QUAL — "" = nenhum; o filtro das condições de opções)
    virtual bool dialogActive(std::string& outName) {
        (void)outName;
        outName.clear();
        return false;
    }

    // ---- 1.2.25 (o adendo V.ONI · Bloco F) — NO FIM (append-only) -------
    // attach("tic", "Componente"): MONTA um componente no TIC (o MESMO
    // núcleo do op attachComponent da bridge — o registo da engine decide,
    // o attachable/requires do CompMeta; a recusa honesta ENSINA). O host
    // velho diz o caminho.
    virtual bool attachComponent(const std::string& ticName,
                                 const std::string& comp, std::string& err) {
        (void)ticName; (void)comp;
        err = "attach(): indisponível neste hospedeiro";
        return false;
    }

    // ---- 1.3.3 (a linha TPS — AUDITORIA-TPS §3) — NO FIM (append-only) --
    // camSweep(ox..dz, dist, raio): o BRAÇO da câmara — a distância SEGURA
    // ao longo do braço (o 1.º contacto da esfera de raio `raio` desde o
    // pivô na direção da câmara; `outDist` = o braço ENCurtado, ou `dist`
    // se livre). O Host deriva as formas IGUAL à física (o padrão do
    // raycast: corpos + colisores, NÃO triggers; o heightfield fica para o
    // rayPonto/rayDist da 1.3.4).
    virtual bool camSweep(f32 ox, f32 oy, f32 oz, f32 dx, f32 dy, f32 dz,
                          f32 dist, f32 raio, f32& outDist,
                          std::string& err) {
        (void)ox; (void)oy; (void)oz; (void)dx; (void)dy; (void)dz;
        (void)dist; (void)raio; (void)outDist;
        err = "camcol(): indisponível neste hospedeiro";
        return false;
    }
    // inputAction(nome): o ESTADO de uma AÇÃO de input em Play (o
    // TouchControls: "jump"/"acao2"); false = sem input no hospedeiro (o
    // tremor/mira ficam quietos — o MESMO silêncio do lookDelta).
    virtual bool inputAction(const std::string& name, bool& held) {
        (void)name; (void)held;
        return false;
    }
    // getCamFov/setCamFov: o FOV do TIC CÂMARA em graus (o mira interpola-o
    // em Play; o snapshot da Play repõe-no ao sair — a sandbox de sempre).
    virtual bool getCamFov(const std::string& ticName, f32& fov,
                           std::string& err) {
        (void)ticName; (void)fov;
        err = "mira(): câmara indisponível neste hospedeiro";
        return false;
    }
    virtual bool setCamFov(const std::string& ticName, f32 fov,
                           std::string& err) {
        (void)ticName; (void)fov;
        err = "mira(): câmara indisponível neste hospedeiro";
        return false;
    }

    // ---- 1.3.4 (a linha TPS — AUDITORIA-TPS §10) — NO FIM (append-only) --
    // rayHit(ox..dz, dist, máscara) → o 1.º SÓLIDO ao longo do raio (corpo,
    // colisor ou TERRENO): o PONTO de contacto, a NORMAL e a DISTÂNCIA (o
    // `outName` é o TIC acertado — o terreno acerta com o NOME do TIC dele).
    // O raycast() de 1.2.6 fica como está (só o nome, sem heightfield —
    // byte-compat); ESTE é o melhorado.
    virtual bool rayHit(f32 ox, f32 oy, f32 oz, f32 dx, f32 dy, f32 dz,
                        f32 dist, u8 mask, f32& outPx, f32& outPy, f32& outPz,
                        f32& outNx, f32& outNy, f32& outNz, f32& outDist,
                        std::string& outName, std::string& err) {
        (void)ox; (void)oy; (void)oz; (void)dx; (void)dy; (void)dz;
        (void)dist; (void)mask; (void)outPx; (void)outPy; (void)outPz;
        (void)outNx; (void)outNy; (void)outNz; (void)outDist; (void)outName;
        err = "rayPonto(): indisponível neste hospedeiro";
        return false;
    }
    // healthOf(tic): o HP atual e o MÁXIMO do TIC com HealthComp.
    virtual bool healthOf(const std::string& ticName, f32& hp, f32& hpMax,
                          std::string& err) {
        (void)ticName; (void)hp; (void)hpMax;
        err = "vida(): indisponível neste hospedeiro";
        return false;
    }
    // dano(tic, quantidade): aplica dano ao HealthComp (a MORTE é do
    // healthPlayStep no main — uma só dona de transições).
    virtual bool damageTic(const std::string& ticName, f32 qty,
                           std::string& err) {
        (void)ticName; (void)qty;
        err = "dano(): indisponível neste hospedeiro";
        return false;
    }
    // morreu(tic): True UMA vez quando o TIC morreu (a leitura CONSOME —
    // o MESMO contrato 1× do hit()/entered()).
    virtual bool deathEvent(const std::string& alvo, bool& out,
                            std::string& err) {
        (void)alvo; (void)out;
        err = "morreu(): indisponível neste hospedeiro";
        return false;
    }
    // o HUD de jogo — o crosshair(on) e o acertou() da V.ONI (o main
    // desenha-os no centro da vista em Play; o host instalado responde).
    virtual bool setCrosshair(bool on, std::string& err) {
        (void)on;
        err = "crosshair(): indisponível neste hospedeiro";
        return false;
    }
    virtual bool flashHitMarker(std::string& err) {
        err = "acertou(): indisponível neste hospedeiro";
        return false;
    }
};

// ---------------------------------------------------------------------------
// variável exportada (v#@+nome / v++@+nome → aparece no Inspector, spec §4)
// ---------------------------------------------------------------------------
struct ExportedVar {
    std::string name;
    Type        type = Type::None;
    Value       value;
};

// ---------------------------------------------------------------------------
// Script — uma instância compilada de um ficheiro .voni
// ---------------------------------------------------------------------------
class Script {
public:
    Script();
    ~Script();

    Script(Script&&) noexcept;
    Script& operator=(Script&&) noexcept;

    // compila `source` (a gramática ATIVA: default de VoniGrammar.cpp ou o
    // override de setGrammar — spec §1 🔶). Falha → ok=false + line+message.
    // Compilar NÃO executa nada (sandbox: validar antes de correr).
    static Script compile(const char* source, Error& err);

    // ---- ciclo de vida (a "central" = VoniSystem agenda assim) -----------
    // top-level 1× → on moment 1× (spec §3). Idempotente: chamar 2× sem
    // stop() devolve false (proteção da central contra double-start).
    bool runStart(Host& host, Error& err);

    // allmoments 1× (cada frame enquanto ativo — spec §3). Só depois de
    // runStart; sem allmoments no script é no-op que devolve true.
    bool runFrame(Host& host, f64 dt, Error& err);

    // parar (o próximo runStart recomeça do zero: vars re-declaradas)
    void stop();

    bool started() const;
    bool running() const;    // started && !parado && sem erro fatal

    // variáveis exportadas (Inspector; edição via setVar ANTES do próximo
    // restart aplica ao vivo 🔶 — documentado)
    const std::vector<ExportedVar> exported() const;
    bool setVar(const std::string& name, const Value& v, Error& err);

    // (debug/testes) nº de instruções executadas no último tick
    u64 lastTickInstructions() const;

    // budget de instruções por tick (spec §12; default 200000 — loops
    // infinitos abortam com erro legível "budget de iterações excedido")
    static constexpr u64 kDefaultTickBudget = 200000;
    static constexpr u32 kMaxCallDepth = 256;   // spec §12: profundidade 256

    struct Impl;
    Impl& impl() { return *impl_; }

private:
    Impl* impl_ = nullptr;
};

// gramática ativa (override de testes — spec §1 🔶 "mudar um literal no
// ficheiro de gramática muda comportamento sem tocar em C++")
void setGrammar(const char* grammarOverrideOrNull);
const char* activeGrammar();

// palavras reservadas (spec §5 — lista FIXA minúsculas). vive com a
// gramática (VoniGrammar.cpp) porque é definição da LINGUAGEM.
bool isReservedWord(const std::string& lower);
const char* const* reservedWords();   // terminada em nullptr (Docs/testes)
u32 reservedWordCount();

} // namespace voni
