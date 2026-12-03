# ADR-010 — Exportação e distribuição

- **Estado:** ACEITE · build+assinatura CI-ONLY IMPLEMENTADOS E FUNCIONAIS · exportação dentro da app AUSENTE · splash «Powered by Illusion» AUSENTE · pack-player PROPOSTO (P1) · build real de APK/AAB no telemóvel REJEITADO
- **Data:** 2026-12-03 · **Fontes:** auditoria bloco 12 (confirmada no código); `.github/workflows/release.yml`

## Contexto

Hoje o APK nasce do CI: o workflow `release.yml` corre em cada push (job
`core-tests` em ubuntu-24.04 com os gates scope-check/docs-lint/forbidden
patterns) e produz o artefacto ASSINADO — «O APK instalado no device é SEMPRE
o artefacto assinado do CI» (decisão §4 do STATE.md; keystore via secrets
`VV_*`, job `init-keystore`). Greps provam: NADA de exportação in-app
(`bundletool|zipalign|apksigner|keystore|.aab|Powered|splash` = 0 no código do
app); o único «export» do app é de LOGS
(`exportLogsToDownloads`/`exportBlackBoxToDownloads`,
`platform/StorageBridge.cpp:318,327`).

## Problema

O dono pediu exportar APK (e AAB) DENTRO da app, assinatura no telemóvel e
splash «Powered by Illusion». Os factos: aapt2/d8/zipalign são toolchain de
HOST (centenas de MB, minutos por build — **estimativa a medir, não
benchmark**); AAB é formato de UPLOAD da Play (não se instala direto) e a
sua geração É bundletool/gradle; a app é 200+ MB (o APK assinado do CI) —
embutir um construtor dentro dela é inviável no C33.

## Decisão

1. **Modelo pack-player (P1, PROPOSTO — o «exportar» do dono):** o próprio
   ILLUSION É o runtime. O export in-app EMPACOTA o projeto num APK-TEMPLATO:
   o `.goni` + assets do projeto entram como payload (assets embutidos), o
   pack-player arranca DIRETO no jogo (sem hub) com splash «Powered by
   Illusion» e volta ao editor ao sair. A montagem+assinatura do APK corre no
   CI (o mesmo workflow, job novo `pack-player`) a partir do pacote que a app
   exportou (`.zip` do projeto via SAF — o caminho de export de ficheiros JÁ
   existe). Assim: (a) assinatura NUNCA no telemóvel (as chaves ficam nos
   secrets — decisão §4); (b) zero toolchain no dispositivo; (c) o dono
   instala o jogo do artefacto do CI, como hoje.
2. **AAB: FORA do export in-app** — não faz sentido sem bundletool (a AAB é
   INPUT da Play, não instalável); quando o dono publicar na Play, a AAB sai
   do CI (gradle `bundle` no job release — peça a acrescentar ao workflow,
   não à app).
3. **Splash «Powered by Illusion» (entra na P1):** ecrã de arranque do
   pack-player — desenhado no `EyeBackground`/hub (o estilo existe), ~1,5 s,
   dispensável por toque; NUNCA no editor (o editor é a ferramenta do dono).

## Alternativas

- **Build real do APK no telemóvel (d8/aapt2 portados):** REJEITADO — peso,
  bateria, minutos de espera e manutenção de toolchain dupla; nada disto é
  medível como viável no C33.
- **Exportar só o projeto (zip) sem pack-player:** é o que JÁ existe (SAF) —
  não responde ao pedido «o meu jogo vira APK».

## Consequências

- **Positivas:** o pedido do dono fica servido por um caminho que a
  arquitetura já suporta (assets embutidos + arranque por payload); a
  assinatura mantém-se auditável (CI); a AAB fica no sítio certo (CI).
- **Negativas:** o jogo exportado não é um APK «standalone instalável» sem
  passar pelo CI — limitação DECLARADA (o APK final nasce sempre do workflow);
  sem computador, o dono partilha o projeto (zip), não o binário.

## Dependências

- P1: assets embutidos no APK (o app/src/main/assets já existe); leitura de
  payload no arranque (`ProjectStorage` já carrega de pasta — apontar à
  pasta de assets); workflow `release.yml` (job novo); o zip do projeto via
  SAF (existe).

## Compatibilidade

Zero mudanças nos formatos; o APK normal do editor mantém-se (o pack-player é
outro produto do mesmo código — flavor/buildType, decisão de build).

## Riscos

- Tamanho do APK-templato com assets pesados (perfis de textura 0..2 do
  0.10-M mitigam; medir no CI com o projeto-referência).
- Confusão editor↔jogo no pack-player (mitigação: splash + saída explícita).

## Critérios de aceitação

- **P1:** um projeto-referência exportado (zip) entra no job `pack-player` e
  o APK resultante arranca DIRETO no jogo com splash «Powered by Illusion»
  (screenshot do CI/emulador + passo a passo no relatório); o mesmo zip
  carregado no editor reproduz o jogo (pin e2e no `c33_virtual` com payload
  de assets); sem payload, o pack-player recusa com ecrã honesto (não
  crasha); CI verde nos jobs todos.
- **AAB (se o dono publicar):** job release produz `.aab` e o
  `bundletool validate` passa no CI.
