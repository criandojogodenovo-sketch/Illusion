# SCRIPT-NOME-INVENTARIO.md — os nomes da linguagem de script (Tarefa 1, só proposta)

> Pedidos pelo dono: a tabela dos nomes actuais com os ficheiros onde
> aparecem, uma proposta de nome único e de extensão, e NADA de código
> mexido antes da confirmação. Este documento cumpre as três partes;
> nenhuma renomeação foi feita.
>
> Base verificada: branch `flegen-script-game-core` criada a partir de
> `origin/fase/anim-import-1.2.2-f1` (commit `1a887b9`, ILLUSION 1.2.2,
> versionCode 159). Methodology: `git grep -rE` sobre a árvore inteira
> do commit, com padrões escapados (o ponto de «V.ONI» escapado, senão
> casa «VONI»). Referências remotas conferidas por `git ls-remote`
> (40 refs) e `git log --all`.

## §0 O estado real do remoto (prova antes de tabela)

O briefing falava numa branch `flegen-script-game-core` com a Fase A
(último commit `3428780`, base `7645312`) e em dois docs
(`docs/FLEGEN-SCRIPT-AUDITORIA.md`, `docs/FLEGEN-SCRIPT-FASE-A.md`).
Verificado a 2026-11-30 no `criandojogodenovo-sketch/Illusion`:

- a branch `flegen-script-game-core` NÃO existe no remoto (40 refs
  listadas por `git ls-remote`; nenhuma casa);
- os commits `3428780` e `7645312` NÃO existem em nenhuma branch
  (`git log --all` sem qualquer casa; `git rev-parse` falha);
- os dois docs FLEGEN NÃO existem em nenhuma branch;
- a palavra «Flegen» tem ZERO ocorrências na árvore inteira — o nome
  vive só no briefing do dono (e agora no NOME da branch de trabalho
  criada por mim, sem uma linha de código);
- o que existe: a integração «Assets e Elegen Script» sobre a 1.2.2
  (commit `8ae3ebd`) e a linha ANIM-IMPORT F1 (`1a887b9`) — é desta
  ponta que o inventário abaixo sai.

> **A DECISÃO FINAL (2026-12-07 · 1.2.25)**: a palavra «Elegen» SAIU do
> produto inteiro pela ordem do dono (o banimento) — o título do
> workspace, as labels do Inspector/Assets, o eco da bridge e os docs
> VIVOS dizem V.ONI; os RELATORIOs FECHADOS citam a era deles SEM
> reescrita (a história não se falsifica).

## §1 A tabela dos nomes (contagem por ficheiro, commit 1a887b9)

| Nome | O que designa hoje | Ficheiros | Onde aparece (exemplos com linha) |
|---|---|---|---|
| **Flegen Script / Flegen** | nada no remoto — só o briefing do dono e o nome da branch de trabalho criada nesta sessão (sem código) | **0** | — (prova: `git log --all` + grep vazio) |
| **Elegen Script** | o TÍTULO do editor de script na UI Compose | 14 | `app/src/main/java/vv/goni/editor/ScriptWorkspace.kt:229` (o título), `ScriptWorkspaceState.kt:224` (label do `listProject`), `AssetsPanel.kt:210` (contentDescription do ícone), `AssetsPanel.kt:552` (label do tipo «script (Elegen Script)»), `app/src/main/cpp/editor-bridge/EditorBridge.h:20` (comentário «Assets/Elegen Script»), `tests/test_editor_bridge.cpp:597` (payload do teste); docs: `README.md`, `docs/RELATORIO-1.0.0.md`, `docs/RELATORIO-1.1.0.md`, `docs/RELATORIO-1.2.2.md`, `docs/RELATORIO-ANIM-IMPORT-F1.md`, `docs/C33-ASSETS.md`, `docs/ROADMAP-ILUSION.md`, `MIGRATION.md`; branches `c33-assets-elegen`, `c33-assets-elegen-1.2.2` |
| **V.ONI** (com ponto) | a LINGUAGEM nos documentos e nos textos que ensinam (o nome canónico dos docs) | 105 (37 em código) | `VONI_referencia.md:1` («V.ONI — Referência da linguagem», GERADA do registo e aferrada byte a byte pelo gate R-013), `ARCHITECTURE.md` (a camada voni), `app/src/main/cpp/ui/DocsScreen.cpp` (as Docs que o editor mostra), strings do registo `app/src/main/cpp/voni/VoniRegistry.cpp` (erros-que-ensinam «'if' não existe na V.ONI») |
| **VONI / voni** (sem ponto) | o CÓDIGO da linguagem: namespace/classes/ficheiros da VM e da compilação | 84 (49 em código) | o diretório `app/src/main/cpp/voni/` (Voni.h, VoniAst.h, VoniGrammar.cpp, VoniCompile.cpp, VoniVm.cpp, VoniTykers.cpp, VoniRegistry.cpp, VoniDocs.cpp, VoniHighlight.cpp, VoniEngineHost.cpp…), `app/src/main/cpp/core/VoniSystem.{h,cpp}`, `tests/test_voni.cpp`, `tests/voni_refgen.cpp` |
| **.voni** (extensão) | o FICHEIRO de script gravado no projeto (SAF) | 23 | `app/src/main/java/vv/goni/editor/ScriptWorkspace.kt` (criar/listar no projeto), `app/src/main/cpp/editor-bridge/ScriptBridge.cpp`, `app/src/main/cpp/components/ScriptComp.h`, `app/src/main/cpp/core/SceneSerializer.cpp` (o .goni transporta o script), `app/src/main/cpp/ui/ScriptEditor.{h,cpp}`, testes (`test_storage.cpp`, `test_saf_project.cpp`, `test_sentinels.cpp`…) |

Nota de leitura: as contagens são POR FICHEIRO e os conjuntos cruzam-se
(um ficheiro pode ter «V.ONI» e «VONI»); o número que importa para a
decisão é o mapa da §2, não a soma.

## §2 O mapa actual (quatro nomes para uma coisa)

```
a LINGUAGEM      →  V.ONI     (docs gerados + erros que ensinam)
o CÓDIGO/VM      →  VONI      (namespace, classes Voni*, cpp/voni/)
o EDITOR (título)→  Elegen Script  (ScriptWorkspace.kt:229 + 3 ficheiros Kotlin)
o FICHEIRO       →  .voni     (extensão gravada e transportada pelo .goni)
o BRIEFING       →  Flegen Script   (não existe no remoto)
```

Consequência prática confirmada no código: quem entra pelo editor lê
«Elegen Script», abre a ajuda e lê «V.ONI», grava «.voni» e o log da
engine escreve `voni:`. Quatro palavras, uma só coisa.

## §3 A proposta (aguarda confirmação — nada mexido)

**Proposta: um só nome público — «V.ONI»; extensão mantida «.voni».**

Justificação:

1. **O nome que já é canónico nos docs é V.ONI.** A referência pública
   gerada (`VONI_referencia.md`) abre com «V.ONI — Referência da
   linguagem»; os erros-que-ensinam do registo dizem «não existe na
   V.ONI». A linguagem já se chama V.ONI onde ENSINA.
2. **A extensão `.voni` não se muda — regra da casa.** Os scripts
   existentes têm de continuar a abrir (compat byte a byte dos
   formatos, §4 do STATE.md). Mudar a extensão quebraria projetos
   vivos no device; mantém-se.
3. **A VM (prefixo `Voni` no C++) pode manter-se** — o nome interno do
   código não é superfície pública; se o dono quiser, é uma segunda
   etapa separada (esforço maior, risco de merge nas 20+ classes).
4. **A mudança real é pequena e localizada**: o título
   `ScriptWorkspace.kt:229` («Elegen Script» → «V.ONI»), o label do
   `ScriptWorkspaceState.kt:224`, os dois sites do `AssetsPanel.kt`
   (210 e 552), o comentário do `EditorBridge.h:20`, o payload do
   teste `test_editor_bridge.cpp:597` e os docs que citam o título.
   Esforço S, um commit, sem risco de compat — NÃO toca na gramática,
   na VM nem nos ficheiros gravados.

Alternativa considerada e a razão de não ser a proposta: adotar
«Elegen» como nome único (título já está no editor) obrigaria a
regerar a referência pública e a reescrever os erros-que-ensinam do
registo (o gate R-013 afere `VONI_referencia.md` byte a byte) — mais
churn para chegar ao mesmo sítio; e o briefing do dono usa Flegen,
não Elegen, como marca da campanha — ou seja, um terceiro nome no
lugar de consolidar o que os docs já dizem.

**O que fica aguardando o dono:** (a) confirmar «V.ONI» + `.voni` ou
escolher outro nome da tabela; (b) se o escolhido for outro (Flegen
incluído), o plano da §3.4 aplica-se com o mesmo esforço S mais a
regeneração da referência (R-013) no caso de o nome público mudar nos
textos do registo. Nenhuma linha de código foi alterada nesta sessão.

## §4 Água (registo da outra tarefa)

A auditoria de água pedida pelo dono vive em `docs/AGUA-AUDITORIA.md`;
a comparação da Fase B em `docs/SCRIPT-COMPARACAO-FASE-B.md`;
  os exemplos
para o C33 em `docs/SCRIPT-EXEMPLOS-C33.md`.
