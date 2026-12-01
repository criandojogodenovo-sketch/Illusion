# RELATORIO-1.2.4.md — o fecho da INTEGRAÇÃO 1.2.4 (os merges com o CI inteiro verde entre eles)

**Versão: 1.2.4 · versionCode 163** (app/build.gradle:39-40) · base:
`flegen-script-game-core` 4b5d19a (1.2.3/vc 160, run 46417659397
verde) · branch: `integracao-1.2.4` · mesma keystore e os mesmos 4
secrets `VV_*` (o APK sai assinado do job `APK release arm64
(assinado via secrets)`).

## §0 O pedido e as regras

O dono confirmou a ordem e as cláusulas: um merge de cada vez, o
release CI inteiro VERDE entre eles (não avançar com vermelho);
`wip/terreno-paralela` NÃO entra (duplicado provado do T1 — fica como
backup intocado); os docs F0 (`fase/anim-import`) entram; a alteração
da `c33-rendering-mobile` ao gatilho do
`.github/workflows/c33-crash-capture.yml` é REVERTIDA no merge (só o
código entra; o `ci/scope.txt` NÃO é alargado); `tests/build-c33/*.o`
são limpos com `git rm --cached` + `.gitignore` (o CI compila da fonte
— provado: o job c33-virtual corre `cmake -S tests -B build-tests` e
não referencia nenhum binário cometado; ZERO referências a
`build-c33` em tests/CMakeLists.txt, scripts/, ci/ e .github/). O
inventário completo da Fase 1 vive no `docs/INTEGRACAO-INVENTARIO.md`
(commit 1e13e8c).

## §1 O estado dos merges (atualizado a cada push)

| Passo | Conteúdo | Commit | Run de CI | Veredicto |
|---|---|---|---|---|
| base + inventário | 4b5d19a + docs/INTEGRACAO-INVENTARIO.md | 1e13e8c | [46655252432](https://github.com/criandojogodenovo-sketch/Illusion/actions/runs/46655252432) | EM CURSO |
| merge f4 | ANIM-IMPORT F2/F3/F4 (+ f1/f2/f3 contidos): GLB completo, FBX 7.x, a UI de animação (mistura/máquina de estados/faixas), a REPARAÇÃO APK | (este merge) | (a correr) | EM CURSO |
| merge terreno | T1..T4: o TIC de terreno (heightmap em chunks com LOD), a escultura (pincéis, undo/redo), o splat de 4 camadas, o heightfield na física | (a seguir) | (a seguir) | À ESPERA |
| merge rendering | luz direcional/pontual/spot + gizmo + render; o gatilho do workflow REVERTIDO | (a seguir) | (a seguir) | À ESPERA |
| docs F0 | RELATORIO-ANIM-IMPORT-F0.md (a auditoria confirmada) | (a seguir) | (a seguir) | À ESPERA |
| limpeza + fecho | tests/build-c33 fora do índice + .gitignore + STATE/CODEMAP/CHANGELOG finais | (a seguir) | (a seguir) | À ESPERA |

## §2 As resoluções dos conflitos (ambas as intenções preservadas)

- `app/build.gradle` (base 1.2.3/160 × f4 1.2.2/162): a identidade é
  definida UMA vez pela integração — **1.2.4/163** (> 162 da f4 e >
  160 do instalado no C33); o RELATORIO-1.2.4.md (este) nasce no
  MESMO commit para o gate release-identity (R-015).
- `CHANGELOG.md`: a entrada 1.2.4 abre; as entradas 1.2.3 (lado HEAD)
  e as F2/F3/F4 (lado f4) FICAM as duas — nada apagado.
- `STATE.md`: as duas linhagens fundidas num §0 único (1.2.4 EM CURSO →
  F4 → F3 → CURA CACHE → F2 → 1.2.3 → REPARAÇÃO CI → F1 → 1.2.1),
  condensado para 298 linhas (o teto do pin ctx_state_curto é <300; a
  dívida de detalhe fica nos RELATORIOS — a regra do próprio pin).
- `main.cpp`, `EditorBridge.cpp`, `SceneSerializer.cpp`,
  `tests/CMakeLists.txt`, `tests/test_sentinels.cpp`: AUTO-mergeados
  (merge-tree provado na Fase 1); os lados da base são os CURADOS
  (a32ed11) e os do terreno acrescentam o preset Terreno (o pin R-060
  13→14) — a consistência é aferrada pelo CI (os 3 testes herdados
  tinham de ficar verdes no run deste merge).

## §3 A matriz final e o que testar no C33

A FECHAR no fim da integração (a matriz funcionalidade x branch por
versão integrada + a lista «o que testar no C33» com um passo e um
resultado esperado por funcionalidade).

## §4 O que NÃO está verificado

- NENHUM teste no Realme C33 físico pelo agente de integração — o C33
  físico é do dono; o que corre é o c33_virtual (o device headless do
  CI).
- As validações do APK (`unzip -l` do `lib/arm64-v8a/libgoni_vv.so` e
  o badging) fecham com o pré-lançamento.
