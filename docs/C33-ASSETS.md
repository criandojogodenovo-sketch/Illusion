# Assets e scripts V.ONI — validação no Realme C33

> (O título original citava a palavra proibida — renomeado na 1.2.25;
> os passos citados no corpo descrevem a UI da ERA deles, sem reescrita.)

## Provado no código anterior (não é uma captura do C33)

1. O painel Assets enviava `fsList` com `dir=""` para listar a pasta do projeto.
2. A bridge aceitava o valor e chamava `ProjectStorage::listDir("")`.
3. Tanto `FsStorage` como `SafStorage` rejeitavam o valor pela validação
   de caminhos relativos, antes da listagem em disco ou no fornecedor SAF.
4. A bridge imprimia `/` como rótulo do caminho relativo vazio. A mensagem
   não prova que a raiz do sistema foi consultada.

Uma URI convertida indevidamente em caminho ou uma autorização perdida são
outros modos de falha. Nenhum deles está demonstrado no C33. A listagem SAF
usa a URI de árvore e o `ContentResolver`, não `File(uri.path)`.

## Prova no aparelho — pendente para o APK 1.2.2

Usar um projeto de teste já aberto (idealmente a mesma árvore SAF que
apresentava o erro), com `scenes`, `meshes` e `textures`. Usar um PNG pequeno
guardado fora do projeto, por exemplo em Downloads, para o fluxo de importação.
Ficheiros de modelo com dependências externas não são bons para este teste:
o seletor SAF de importação seleciona um ficheiro; GLB autocontido também serve.
Para testar por cima de uma instalação existente, usar um APK assinado
com a mesma chave; não desinstalar a app para forçar um APK de debug,
pois perderia os dados locais e as autorizações SAF que se querem testar.

Num computador com ADB, confirmar o aparelho antes de recolher os dados:

```sh
adb devices -l
adb shell getprop ro.product.model
adb logcat -v threadtime -s IllusionStorage ILLUSION/FILES GONI ILLUSION/OVERLAY > c33-assets.log
```

Com a recolha a correr:

| Passo no C33 | Esperado | Captura real |
|---|---|---|
| Abrir Assets, entrar em `textures` e voltar a `Projeto` | Lista visível. Não há navegação acima de `Projeto`. | `c33-01-assets.png` |
| Importar o PNG pelo seletor do Android | A seleção autoriza a leitura de um ficheiro; confirmar o resultado em `textures` depois de o trabalho terminar. A aceitação do comando não é prova da importação concluída. | `c33-02-importacao.png` |
| Em Assets, abrir **Elegen Script**, escolher **Novo** e usar um nome novo | O seletor parte da pasta atual do projeto e **Criar e abrir** abre o mesmo editor RC15 com o nome escolhido. | `c33-03-script.png` |
| Guardar uma edição, fechar e reabrir o script | O texto guardado reaparece. | `c33-04-script-reaberto.png` |
| Num TIC de teste com Script, escolher o ficheiro de Assets | O ficheiro fica associado ao TIC e abre no mesmo editor; **Verificar** usa o compilador. Guarde a cena e confirme a associação ao reabri-la. | `c33-07-script-tic.png` |
| Abrir `…` e uma janela de edição em paisagem | Ações secundárias no menu; janela centrada sem tapar o título da barra. | `c33-05-menu.png` e `c33-06-dialogo.png` |

Capturar cada estado visível com `adb exec-out screencap -p > nome.png`.
Separar os logs dos resultados visuais: `received=<empty>` significa pedido
da raiz relativa; cruzar `openedProject`, a raiz montada que o nativo usa
e `exists`/`canRead`/`listFiles`. Para SAF, os equivalentes de `File` são
sondas do `ContentResolver`. `listFiles=0` diferencia pasta vazia de falha.
O pedido nativo deve registar `dir=<root>` no mesmo caso. Nenhuma dessas sondas
determina a pasta que a interface lista; o resultado vem do `ProjectStorage`.
Os logs contêm caminhos/URIs do projeto; retirar nomes pessoais antes de partilhar.
