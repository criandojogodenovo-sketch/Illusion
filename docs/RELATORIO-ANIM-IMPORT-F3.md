# RELATORIO-ANIM-IMPORT-F3.md — Animação separada + retargeting básico

> Campanha ANIM-IMPORT · fase F3 · versionCode 161 · a base é a
> `c33-assets-elegen-1.2.2` @ 8ae3ebd (a engine 1.2.2 do dono). A F1
> (GLB/glTF completo) e a F2 (FBX 7.x) fecharam antes; a CURA DO CACHE
> STALE (0.11-T-FIX Perna 3) entrou no mesmo ramo logo a seguir à F2.

## §0 O que a F3 entregou (a spec do dono, sem demos)

1. **O glTF/GLB SEM MALHAS DEIXA DE SER RECUSADO** — o ficheiro que só
   traz animações (ou skins) entra: o parse segue (`GltfImporter.cpp` —
   a recusa «sem meshes» fica só para o ficheiro que NADA traz, com a
   mensagem a NOMEAR o que falta: «sem meshes nem animações»), e o
   conversor escreve o `.gm` sozinho (`gltfWriteGanim` em
   `AssetConverter.cpp` — o bloco de sempre EXTRAÍDO: o dummy com
   gltfAttachSkin ANTES dos clips + writeGAnim; o MESMO helper serve o
   fim do import de sempre, o caminho só-animações E o FBX da F2 — um
   escritor, três chamadores).
2. **O RETARGETING BÁSICO POR NOME** — os tracks de JOINT do `.gm`
   aplicam-se pelo NOME do joint ao esqueleto QUE O TIC JÁ TIVER (o
   runtime de sempre: `findJoint(element)` no apply). A ordem dos joints
   do alvo pode ser OUTRA (o pin prova: o «braco» mexe no sítio certo
   com o esqueleto reordenado); o esqueleto do TIC NÃO é substituído
   (regra de sempre — retarget, não overwrite).
3. **O AVISO HONESTO (nunca silêncio)** — o `attachGAnim` conta os nomes
   DISTINCTOS dos clips que NÃO existem no esqueleto do TIC e LOGA-os
   («RETARGET incompleto … joint(s) SEM correspondência por nome (N,):
   esses tracks ficam dormentes»); o out-param devolve a CONTAGEM ao
   chamador (o toast do editor diz o número). TIC SEM esqueleto também
   avisa («os tracks de joint ficam SEM alvo — aplica um .gmesh skinado
   primeiro»). Os clips entram SEMPRE (o que mapeia, anima).
4. **A ENTRADA DO EDITOR** — o finalize do import só-animações abre o
   dialogo «APLICAR AO TIC?» para o TIC SELECIONADO (kind 'g' — qualquer
   TIC: o alvo do retarget é a escolha do dono); o «Sim» faz o attach
   com o retarget por nome + o toast com a contagem + o undo (pushUndo
   do snap). Sem TIC selecionado: o aviso honesto manda selecionar.

## §1 Os pins (tests/test_animimport.cpp — 5 novos)

| Pin | O que afirma |
| --- | --- |
| `f3_glb_sozinho_importa_clips_gm` | o caminho de PRODUÇÃO (importFile+FsStorage) importa o GLB só-animações: o .gm sai com os 3 tracks de JOINT POR NOME + o esqueleto da skin; o log honesto «SEM MALHAS» |
| `f3_glb_vazio_recusa_honesta` | o ficheiro que nada traz continua recusado — a mensagem NOMEIA o que falta |
| `f3_retarget_por_nome_ao_esqueleto` | O pin do retarget: o .gm entra num TIC com UM OUTRO esqueleto (outra ORDEM + um joint extra) — o «braco» do TIC mexe para o valor do clip, o extra NÃO mexe, zero avisos |
| `f3_retarget_joints_por_mapear_avisa` | o joint sem correspondência: o clip entra, o aviso LOGA o nome («ombro») e a contagem sai no out-param; o que mapeia CONTINUA a animar |
| `f3_gm_sem_esqueleto_avisa` | o .gm num TIC sem esqueleto: os clips entram + o aviso «SEM esqueleto» no log |

## §2 Provado vs hipótese

- **PROVADO na sandbox** (pins): tudo o §1 — o import só-animações
  end-to-end, o retarget por nome com ordem DIFERENTE, os avisos com
  nome+contagem, a recusa honesta do vazio. O bloco extraído
  (`gltfWriteGanim`) é o MESMO código de sempre (a F1/F2 e as 12 fases
  anteriores continuam verdes — bateria completa ok exceto o flake ≥7
  workers de sempre, §4).
- **HIPÓTESE (declarada)**: os ficheiros do mundo real (Mixamo/Blender
  «animation-only» .gltf) seguem a MESMA gramática dos pins; nenhum
  ficheiro de exporter comercial entrou nesta fase — o dono com um
  ficheiro real no C33 é a validação final (a regra da campanha).

## §3 Os limites que SEGUEM (declarados, nunca silêncio)

- O `.gm` NÃO entra no catálogo de meshes/texturas (o seletor do
  Inspector lista .gmesh/.gtext) — a via do retarget é o DIALOGO do
  import (kind 'g'). Reaplicar um `.gm` a outro TIC = reimportar o
  ficheiro (ou a F4 estender o catálogo — declarado lá).
- O retarget é POR NOME — joints com NOMES diferentes entre rigs não
  mapeiam (o aviso diz-os); não há remapeamento por semântica
  («hånd»→«hand») nem por posição — declarado fora do básico.
- Os clips que entram ACRESCENTAM (dedup por nome — a regra de sempre);
  reimportar o mesmo .gm não duplica.

## §4 Os gates desta fase

- pins ×5 F3 VERDES + os pins F1/F2/F0 de sempre verdes;
- `ctx_state_*` verdes (STATE.md a 299 linhas — o teto 300 respeitado);
- bateria completa: verde exceto o flake ≥7-workers de sempre
  (pré-existente, documentado no RELATORIO-0.11-T-FIX-PERNA3-CACHE §3);
- c33_virtual 1113/0; os gates de scripts VERDES (projects_ui · overlay
  · jni_parity · overlay_diag · docs_lint · check_main).

## §5 Nada de ecrã real

A regra da campanha segue: nada declarado concluído sem a screenshot do
Realme C33 do dono.
