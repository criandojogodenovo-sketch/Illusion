# Fase 1 — luz directa no editor

No catálogo **Criar TIC → Iluminação**, escolhe **Luz direcional**, **Luz pontual**
ou **Luz spot**. A secção Luz do Inspector edita o tipo, activação, RGB linear e
intensidade; Ponto e Spot também têm alcance em unidades de mundo, e o Spot
tem os ângulos interno e externo (medidos a partir do eixo). Move e roda o TIC
com as ferramentas normais. O eixo de emissão é o −Z da transformação mundial;
escalar o TIC não altera o alcance. Guardar a cena grava a luz no `.goni`.

O gizmo safira identifica a luz seleccionada: setas, esfera ou cone. É um
preview compacto do alcance, recortado à viewport; não é uma segunda
geometria da cena, não intercepta o toque e não aparece em Play nem em modo UI.
O alcance real pode ser maior do que o representado pelo gizmo.

**Definições → Qualidade** permite ligar/desligar as luzes autorais para
comparação. É um interruptor de sessão. O renderer GLES submete até quatro
luzes por passe, pela ordem dos slots activos da cena; luzes desactivadas,
ocultas, inválidas ou sem contribuição não entram nesse limite. Um projecto antigo sem TICs de
luz conserva a iluminação directa anterior. Com TICs de luz activos na cena,
desactivar a última luz não faz reaparecer o sol: conserva apenas o ambiente,
até remover os TICs de luz ou desligar o modo autoral em Qualidade. O céu e a
névoa continuam independentes.

O valor em ms é tempo de CPU para recolher e submeter os parâmetros do passe,
não tempo de GPU nem custo de sombrear cada pixel. Sombras geométricas, GI por
sondas, AO em ecrã e geometria virtualizada com oclusão estão fora desta fase.

## Verificação física pendente

1. No C33, em paisagem (1600×720 / 800×360 dp), abrir um projecto existente
   com uma malha opaca; não é necessário importar uma cena de demonstração.
2. Criar cada tipo pelo catálogo. Seleccionar e mover/rodar; no Inspector,
   confirmar que os campos relevantes cabem ou são acessíveis por scroll.
3. Confirmar efeito real na malha: inverter a direcção, atravessar o alcance,
   cruzar a borda do cone e desactivar/activar a luz no Inspector.
4. Guardar e reabrir o `.goni`; conferir valores. Entrar em Play e verificar
   que a iluminação permanece sem gizmo. Voltar e comparar com o interruptor
   de Qualidade; registar o número de luzes e o tempo CPU mostrado.
5. Anexar capturas reais do Inspector com gizmo, Play sem gizmo e Qualidade.
   Só então julgar layout, legibilidade e desempenho no C33. Não inferir
   desempenho GPU a partir do valor de CPU ou dos testes em desktop.
