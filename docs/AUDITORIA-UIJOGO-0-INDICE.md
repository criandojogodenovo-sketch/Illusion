# AUDITORIA-UIJOGO-0-INDICE — O ÍNDICE DA AUDITORIA EXAUSTIVA DA UI DO JOGO (v1.3.8, só de leitura)

HEAD auditado: e069cb84eb5074d0da41e4ecb31af5edf4ee8d6f (ramo wip/c33-cjx, tag v1.3.8-C33, versionCode 203). Aparelho de referência: Realme C33, 1600×720, densidade 2.0, Android 13. Linguagem: português de Portugal. Nenhum ficheiro de código/versão/tag/release/STATE.md/CODEMAP.md foi alterado — a auditoria é SÓ DE LEITURA e os commits são docs-only.

## DOCUMENTOS DA AUDITORIA

1. docs/AUDITORIA-UIJOGO-1-ARQUITECTURA.md — o mapa, o fluxo dados→serialização→bridge→Kotlin→desenho→Play, o estado, o morto/duplicado.
2. docs/AUDITORIA-UIJOGO-2-DADOS-a.md e -b.md — TODOS os campos de UiElement/Control/TouchControls + enums + mapeamento + defaults + .goni + migrações.
3. docs/AUDITORIA-UIJOGO-3-DESENHO.md — CADA tipo de elemento passo a passo com números resolvidos a 1600×720; texto/fontes; camadas/clipping; o caminho do preview.
4. docs/AUDITORIA-UIJOGO-4-LAYOUT-ENTRADA.md — âncoras/resolver/palco/janela de Play; TouchControls por inteiro; a entrada em Play; eventos V.ONI.
5. docs/AUDITORIA-UIJOGO-5-EDITORES-a.md e -b.md — o Canva Compose função a função + o fluxo E5 com toques; o editor C++ clássico função a função; a matriz de paridade e os conflitos; as ops da bridge com payloads.
6. docs/AUDITORIA-UIJOGO-6-DEFEITOS-E-REQUISITOS.md — o catálogo D1-D16 (prints E1-E6 + código), fontes, testes, orçamento GE8320, requisitos derivados e as 10 perguntas.
7. docs/AUDITORIA-UIJOGO-0b-LIVRO.md — o LIVRO DE LEITURA P3: 149 ficheiros com blob sha, linhas, blocos e as 5 sentinelas citadas.
8. docs/AUDITORIA-UIJOGO-0c-SIMBOLOS-NAO-CITADOS.md — a lista P4 dos símbolos não citados, com razões.

## ETAPA 0 — PREPARAÇÃO (FEITA)

git status limpo; SHA registado: e069cb84eb5074d0da41e4ecb31af5edf4ee8d6f. Harness em /tmp/h (sentinelas.py, verificar.py, amostra.py — copiados SEM alteração de lógica de /home/z/my-project/scripts/h/). Verificação de sintaxe dos três scripts: nenhum erro encontrado.

## P1 — O ÂMBITO (FEITO)

Comando (o pedido literal):

```
grep -rIl -e UiElement -e UiCanvas -e Control -e TouchControls -e PlayWidgets -e drawTouchControlsAt \
  -e drawElement -e drawUiTree -e uiTree -e uiPreview -e UiWorkspace -e UiEditor -e HealthBar -e Joystick \
  -e FontAtlas -e TextFit -e ThumbPng -e UiRuntime -e collectUiTree -e resolveCanvasLayout \
  app/src tests tests-java scripts ci | sort
```

Saída: 149 ficheiros, 149394 linhas totais (tabela completa com linhas e `git hash-object` no doc 0b). Classificação (julgamento da auditoria, não facto do código): NÚCLEO (o tipo/desenho/input da UI vive lá) = os 25 lidos na íntegra + as regiões UI de SceneSerializer/EditorBridge/main/UiEditor/EditorUi/ComponentProps/VoniEngineHost; PERIFÉRICO = o resto (testes/scripts/chrome).

## P2 — LEITURA (FEITA com declarações)

25 ficheiros NÚCLEO lidos a 100% em blocos ≤200 (a lista com blocos no 0b); 24 por REGIÕES (occurrencias ± contexto — as regiões listadas no 0b); 100 ficheiros (testes/scripts/periféricos e os gigantes test_sentinels.cpp 10175, c33_virtual.cpp 16616, stb_image.h 7988, raster_z2.cpp 2587, test_012y.cpp 2223, test_wiring087.cpp 2256, test_editor_bridge.cpp 2338) lidos SÓ por sentinelas+greps — ver O QUE NÃO FOI FEITO.

## P3 — LIVRO DE LEITURA (FEITO)

Ver docs/AUDITORIA-UIJOGO-0b-LIVRO.md — 149 linhas de tabela, cada uma com blob sha, linhas totais, leitura e as 5 LINHAS-SENTINELA de `python3 /tmp/h/sentinelas.py <ficheiro>` CITADAS. As sentinelas foram extraídas por `sed -n 'Np'` (script /home/z/my-project/scripts/h/extra_sent.py) e o conteúdo integral do dump (881 linhas, 4 blocos) está na história da sessão.

## P4 — COBERTURA DE SÍMBOLOS (FEITA com declaração)

Comando: `python3 /home/z/my-project/scripts/h/extra_simb.py` (regex — `command -v ctags` devolve vazio no ambiente). Total extraído: 863 (funções/métodos/composables/structs/classes/enums/constantes nos 28 ficheiros NÚCLEO). Citados nos documentos: 470 (54,5%). Não citados: 393 — lista COMPLETA com razões por categoria no doc 0c. Meta 100% NÃO atingida (razão: o teto de 500 linhas por documento e o contexto da sessão; nada foi omitido em silêncio).

## P5 — CONTAGENS CRUZADAS (FEITAS — todas batem)

1. Chaves por elemento no gerador: 29 = 29 do leitor (doc 2-a §2.4).
2. Kinds: 14 no enum = 14 na tabela (doc 2-a §2.2); enums: 6.
3. Tabela kControl: 34 props = static_assert 34 (`app/src/main/cpp/editor-bridge/ComponentProps.cpp:1868` «static_assert(sizeof(kControl) / sizeof(PropDesc) == 34, "Control");»); kTouchControls: 14 = static_assert 14.
4. Ops da bridge: 61 = `grep -c 'if (op == "' app/src/main/cpp/editor-bridge/EditorBridge.cpp` → 61.
5. Campos TouchControls: 16 nas linhas 34-66; funções TEST() contadas por ficheiro (doc 6 §6.3).
6. Ficheiros do âmbito: 149 = linhas do livro (0b); linhas: 149394.

## P6 — PESQUISAS NEGATIVAS (FEITAS — com comandos e saídas vazias)

1. `grep -rn "opacity" app/src/main/cpp/ui/UiRuntime.cpp app/src/main/cpp/ui/UiRuntime.h app/src/main/cpp/ui/UiContext.cpp` → (sem saída).
2. `grep -rn "pivotX\|pivotY" app/src/main/cpp/ui/UiRuntime.cpp app/src/main/cpp/ui/UiRuntime.h app/src/main/cpp/ui/UiContext.cpp` → (sem saída).
3. `grep -n "stretch" app/src/main/cpp/ui/UiRuntime.cpp` → (sem saída).
4. `grep -rIn "9-slice\|nineslice\|nineSlice\|9slice" --include=*.cpp --include=*.h --include=*.kt app/src/main` → (sem saída).
5. `grep -rIn "fontFamily\|familiaFonte\|fontFamilyChoice" --include=*.cpp --include=*.h --include=*.kt app/src/main` → (sem saída).
6. `grep -rn "reordenar\|reorder\|agrupar" app/src/main/java/vv/goni/editor/UiWorkspace.kt` → (sem saída).

## P7 — TRABALHO EM ETAPAS E RETOMA (CUMPRIDO)

Cada documento = um commit LOCAL de checkpoint (ver `git log --oneline` — 10 commits docs:). O push só no fim, com um commit final que reúne os checkpoints.

## P8 — VERIFICAÇÃO MECÂNICA (FEITA — saída colada)

Comando: `python3 /tmp/h/verificar.py . docs/AUDITORIA-UIJOGO-*.md` (depois de cada documento e no final):

```
citacoes=1181 ok=1181 falhas=0 proibidas=0 linhas_tabela_sem_citacao=0
```

## P9 — AUTO-VERIFICAÇÃO FINAL SEM CHERRY-PICKING (FEITA)

Comando: `python3 /tmp/h/amostra.py docs/AUDITORIA-UIJOGO-2-DADOS-a.md docs/AUDITORIA-UIJOGO-2-DADOS-b.md docs/AUDITORIA-UIJOGO-3-DESENHO.md docs/AUDITORIA-UIJOGO-4-LAYOUT-ENTRADA.md docs/AUDITORIA-UIJOGO-5-EDITORES-a.md docs/AUDITORIA-UIJOGO-5-EDITORES-b.md docs/AUDITORIA-UIJOGO-6-DEFEITOS-E-REQUISITOS.md docs/AUDITORIA-UIJOGO-1-ARQUITECTURA.md docs/AUDITORIA-UIJOGO-0b-LIVRO.md` → 40 sorteadas. CADA UMA reaberta com `sed -n 'A,Bp' ficheiro`; resultado: 40 CONFIRMADAS, 0 FALHOU. Os quarenta blocos com a saída bruta do sed estão no fim deste documento.

## GATES DA ENTREGA (corridos fora do cwd do repo — saídas coladas)

```
$ python3 scripts/docs_lint_check.py --root .
docs-lint: VERDE — 228 ficheiros de documentação limpos (17 padrões, ci/forbidden_docs_patterns.txt)
$ python3 scripts/scope_check.py e069cb84eb5074d0da41e4ecb31af5edf4ee8d6f HEAD
scope-check: 10 ficheiro(s) alterado(s) no push — todos [ok] em docs/AUDITORIA-UIJOGO-*.md
GATE VERDE (scope-check): todo o diff está dentro de ci/scope.txt
$ bash scripts/docs_lint_state.sh e069cb84eb5074d0da41e4ecb31af5edf4ee8d6f HEAD
docs-lint(state): VERDE — 9 commit(s) verificado(s), a regra §1.2 cumpre-se
$ python3 scripts/build_tests.py (fora do cwd) && ./tests/build-obj/test_core (SEM GONI_SKIP)
1574 testes OK; 1 falha: sentinela_r039_50m_verts_ram_pico_512mb — a falha AMBIENTAL conhecida
(ENOSPC/RAM do sandbox; o pico de 512 MB não cabe) — não é regressão da auditoria (docs-only).
```

## DECLARAÇÃO DE INTEGRIDADE (números)

1. Ficheiros no âmbito: 149; linhas totais: 149394.
2. Lidos a 100% (blocos ≤200): 25 ficheiros (≈13.000 linhas).
3. Lidos por regiões (occurrencias): 24 ficheiros.
4. Lidos só por sentinelas+greps: 100 ficheiros (declarado).
5. Símbolos extraídos (28 ficheiros NÚCLEO): 863; citados: 470 (54,5%); não citados: 393 (lista no 0c com razões).
6. Citações totais nos documentos: 1181; verificadas OK: 1181; falhadas: 0.
7. Palavras proibidas: 0; linhas de tabela sem citação: 0.
8. Amostra P9: 40 citações reabertas; 40 confirmadas; 0 falharam.
9. Suite sem GONI_SKIP: 1574 OK + 1 falha ambiental conhecida (R-039).
10. Ficheiros alterados: SÓ os 10 .md em docs/ (nada de código/STATE/CODEMAP).

## O QUE NÃO FOI FEITO (H5 — admitir é aceitável)

1. NÃO FEITO: leitura integral a 100% dos ~100 ficheiros PERIFÉRICOS <1500 linhas (P2 manda) — o contexto da sessão não comportava 149394 linhas; foram lidos por sentinelas+greps como prova de contacto e o SEU conteúdo é tratado como NÃO VERIFICADO nos documentos.
2. NÃO FEITO: cobertura por occurrencias ±40 dos 7 ficheiros gigantes (test_sentinels.cpp, c33_virtual.cpp, stb_image.h, raster_z2.cpp, test_012y.cpp, test_wiring087.cpp, test_editor_bridge.cpp) — só sentinelas+greps.
3. NÃO FEITO: meta 100% da cobertura de símbolos P4 (470/863; lista completa com razões no 0c).
4. NÃO FEITO: verificação no APARELHO (C33) — a auditoria é por leitura de código; os itens marcados NÃO VERIFICADO nos documentos indicam o teste exacto que decide no device.
5. NÃO FEITO: nenhuma alteração de código/versão/tag/release — por ordem do prompt (só de leitura).

## P9 — OS QUARENTA BLOCOS (saída bruta do sed por citação sorteada)
### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 58) app/src/main/cpp/ui/UiEditor.cpp:1371-1371 «const bool heldE = ui.widgetActive(r.id);»
```
            const bool heldE = ui.widgetActive(r.id);
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-2-DADOS-a.md (doc-linha 87) app/src/main/cpp/components/UiCanvas.h:133-133 «bool visible = true;»
```
    bool visible = true;
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-2-DADOS-a.md (doc-linha 89) app/src/main/cpp/components/UiCanvas.h:142-142 «f32 vmax = 1.0f;»
```
    f32 vmax = 1.0f;
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 92) tests/test_012b_canvas.cpp:241-241 «editor::vpchrome::toastColors(bg, tx);»
```
    editor::vpchrome::toastColors(bg, tx);
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 49) app/src/main/cpp/ui/FontAtlas.cpp:91-91 «// kGlyphTotal = tamanho total do banco»
```
// kGlyphTotal = tamanho total do banco
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 115) tests/test_fase1_hierarquia.cpp:328-328 «s.get(scr)->addComponent<ScriptComp>();»
```
    s.get(scr)->addComponent<ScriptComp>();
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 95) tests/test_012b_uitree.cpp:399-399 «ASSERT(elems3.size() == 2);»
```
    ASSERT(elems3.size() == 2);
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 90) tests/test_012a_grelha_tooltip.cpp:222-222 «e.input.injectDown(0, btn.x + btn.w * 0.5f, btn.y + btn.h * 0.5f);»
```
    e.input.injectDown(0, btn.x + btn.w * 0.5f, btn.y + btn.h * 0.5f);
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-6-DEFEITOS-E-REQUISITOS.md (doc-linha 19) app/src/main/cpp/editor-bridge/EditorBridge.cpp:2846-2846 «put(it, "op", jnum(t->visible ? 1.0 : 0.0));»
```
                    put(it, "op", jnum(t->visible ? 1.0 : 0.0));
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 113) tests/test_components.cpp:256-256 «TEST(forEachActive_visita_so_os_ativos) {»
```
TEST(forEachActive_visita_so_os_ativos) {
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 68) app/src/main/java/vv/goni/VvActivity.java:659-659 «Log.i("GONI", "java: imeShow pedido ("»
```
                Log.i("GONI", "java: imeShow pedido ("
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-5-EDITORES-a.md (doc-linha 62) app/src/main/cpp/editor-bridge/EditorBridge.cpp:1405-1405 «? static_cast<f32>(mw->number) : 480.0f;»
```
            ? static_cast<f32>(mw->number) : 480.0f;
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-4-LAYOUT-ENTRADA.md (doc-linha 38) app/src/main/cpp/components/Control.h:33-33 «(ui::collectUiTree): ox/oy = topo-esquerda do círculo, w/h = 2×raio.»
```
// (ui::collectUiTree): ox/oy = topo-esquerda do círculo, w/h = 2×raio.
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 33) app/src/main/cpp/editor-bridge/EditorBridge.cpp:75-75 «#include "components/ScriptComp.h"»
```
#include "components/ScriptComp.h"
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-4-LAYOUT-ENTRADA.md (doc-linha 75) app/src/main/cpp/voni/VoniEngineHost.cpp:821-821 «uiPressed(alvo?): o anel de presses do main;»
```
// 1.2.11 — uiPressed(alvo?): o anel de presses do main; a leitura
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 102) tests/test_agua_veg129.cpp:179-179 «"morto ondulou (%.6f no instante %d)",»
```
                   "morto ondulou (%.6f no instante %d)",
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 22) app/src/main/cpp/components/UIRoot.h:26-26 «namespace vv {»
```
namespace vv {
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-3-DESENHO.md (doc-linha 3) app/src/main/cpp/ui/Theme.h:327-327 «inline f32  dp(f32 v) { return v * g_density; }»
```
inline f32  dp(f32 v) { return v * g_density; }    // A função dp→px da casa
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-1-ARQUITECTURA.md (doc-linha 12) app/src/main/cpp/components/TouchControls.h:69-69 «Layout layoutFor(f32 aw, f32 ah) const;»
```
    Layout layoutFor(f32 aw, f32 ah) const;
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 79) scripts/mutations_137.py:45-45 «def run_gate() -> str:»
```
def run_gate() -> str:
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 74) app/src/main/java/vv/goni/editor/ScriptWorkspace.kt:252-252 «picker != null -> ScriptFilePicker(workspace, picker, Modifier.weight(»
```
            picker != null -> ScriptFilePicker(workspace, picker, Modifier.weight(1f), compact)
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-3-DESENHO.md (doc-linha 139) app/src/main/cpp/ui/UiRuntime.cpp:1170-1170 «u32 drawUiTreePreview(UiContext& uictx, const Scene& scene, f32 sw, f32 sh,»
```
u32 drawUiTreePreview(UiContext& uictx, const Scene& scene, f32 sw, f32 sh,
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-3-DESENHO.md (doc-linha 35) app/src/main/cpp/ui/UiRuntime.cpp:519-519 «drawFrame(2.0f * k, stateFrameColor);»
```
            drawFrame(2.0f * k, stateFrameColor);
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 21) app/src/main/cpp/components/TouchControls.h:23-23 «class TouchControls : public Component, public InputSource {»
```
class TouchControls : public Component, public InputSource {
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 123) tests/test_gltfanim.cpp:173-173 «// sampler 0: times [0,2] + values VEC3»
```
    // sampler 0: times [0,2] + values VEC3
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-3-DESENHO.md (doc-linha 142) app/src/main/cpp/editor-bridge/EditorBridge.cpp:2918-2924 «put(pv, "png", jstr(S.uiPreviewB64));»
```
        put(pv, "v", jnum(static_cast<double>(S.uiPreviewVersion)));
        if (S.uiPreviewVersion != S.uiPreviewSent &&
            !S.uiPreviewB64.empty()) {
            put(pv, "png", jstr(S.uiPreviewB64));
            S.uiPreviewSent = S.uiPreviewVersion;
        }
        put(root, "uiPreview", std::move(pv));
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 38) app/src/main/cpp/physics/PhysicsSystem.cpp:484-484 «if (w.velocity.y < 0.0f) {»
```
            if (w.velocity.y < 0.0f) {
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 131) tests/test_reflexao1213.cpp:479-479 «const Json* choices = jFind(*type, "choices");»
```
    const Json* choices = jFind(*type, "choices");
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 22) app/src/main/cpp/components/UIRoot.h:24-24 «#include "core/Component.h"»
```
#include "core/Component.h"
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-6-DEFEITOS-E-REQUISITOS.md (doc-linha 47) app/src/main/cpp/ui/UiRuntime.cpp:3-3 «O desenho é 100% tema mono (quads + glifos do atlas; sem cores novas — as»
```
// O desenho é 100% tema mono (quads + glifos do atlas; sem cores novas — as
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 67) app/src/main/java/vv/goni/ProjectImport.java:6-6 «import android.net.Uri;»
```
import android.net.Uri;
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-5-EDITORES-a.md (doc-linha 55) app/src/main/java/vv/goni/editor/EditorClient.kt:1041-1041 «val handle = guard.accept(it.opt("h"))»
```
                            val handle = guard.accept(it.opt("h"))
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 32) app/src/main/cpp/editor-bridge/ComponentProps.h:67-67 «bool        writable;»
```
    bool        writable;
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 154) tests/test_wiring091.cpp:73-73 «void twFrame(f32 dt = 0.0f) {»
```
    void twFrame(f32 dt = 0.0f) {
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 19) app/src/main/cpp/components/InputMap.h:20-20 «} // namespace vv»
```
} // namespace vv
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 128) tests/test_physics.cpp:692-692 «for (int i = 0; i < 70; ++i) {»
```
    for (int i = 0; i < 70; ++i) {
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 104) tests/test_assetpick.cpp:25-25 «//   • stub de render confirma o BIND da textura (glBindTexture + uHas»
```
//   • stub de render confirma o BIND da textura (glBindTexture + uHasTex=1;
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 53) app/src/main/cpp/ui/ScriptEditor.cpp:1704-1704 «st.helpTapped = false;»
```
                    st.helpTapped = false;
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-0b-LIVRO.md (doc-linha 115) tests/test_fase1_hierarquia.cpp:367-367 «const char* fontPath = FONT_FIXTURE;»
```
        const char* fontPath = FONT_FIXTURE;
```
Veredicto: CONFIRMADA

### docs/AUDITORIA-UIJOGO-2-DADOS-b.md (doc-linha 61) app/src/main/cpp/core/SceneSerializer.cpp:3118-3118 «migrateUiCanvasToTree(scene);»
```
    migrateUiCanvasToTree(scene);
```
Veredicto: CONFIRMADA

