# Auditoria de componentes do editor — Realme C33

## Referência auditada

Base: `b2bf24f` (Hub aprovado). «Adiciona» refere-se ao comando de adição
manual do Inspector, não à possibilidade de a engine construir o componente
por importação, preset ou migração. A prova de host do catálogo exercitou as
17 entradas: 13 adições em TICs adequados e quatro recusas previstas. Não é
prova de toque, renderização ou legibilidade no aparelho.

Inspector: **Sim** = secção com edição dos parâmetros principais expostos;
**Parcial** = leitura apenas ou edição que deixa de fora uma parte central
do componente; **Não** = sem secção. «Editor dedicado» refere-se ao workspace
Compose; a Consola e o browser de Assets, por si só, não são editores de
componentes. A UI clássica não entra nesta coluna.

| Componente | Adiciona no motor | Inspector | Editor dedicado |
|---|---|---|---|
| Transform3D | Sim, se ausente | Sim — posição, rotação, escala | Não |
| MeshRenderer | Sim | Parcial — cor, LOD, instancing/streaming; caminhos de malha e textura em leitura | Não |
| InputMap | Sim | Parcial — fonte em leitura | Não |
| BodyComp | Sim | Sim — tipo e forma; velocidade e chão em leitura | Não |
| TouchControls | Sim, com InputMap no mesmo TIC | Sim — posição, tamanho, sensibilidade e zona morta | Não |
| UiCanvas | Não — legado migrado | Não | Não |
| Camera | Sim, sujeita à regra de câmara da cena | Sim — projeção, FOV, limites, ortográfica e frustum | Não |
| AnimationPlayer | Sim | Parcial — reproduzir/parar; tempo e contagem em leitura | Não — painel informativo apenas |
| Skeleton | Não — criado pelo import glTF | Parcial — contagem de juntas em leitura | Não |
| AudioPlayer | Sim | Sim — clip, volume, pitch, loop e autoplay | Não |
| Script | Sim | Parcial — autoPlay editável, linhas em leitura; sem ficheiro/exportáveis na base | Não |
| Environment | Sim | Parcial — céu/névoa/ambiente editáveis; HDRI em leitura | Não |
| Control | Não — criado no fluxo da árvore de UI | Parcial — dimensões em leitura | Não |
| UIRoot | Não — criado no fluxo da árvore de UI | Parcial — papel em leitura | Não |
| ParticleEmitter | Sim | Parcial — parâmetros de emissão editáveis; caminho da textura em leitura | Não |
| WindTIC | Sim | Sim — direção, força e ativo | Não |
| AmbientEnvironment | Sim | Sim — clima, intensidade, alvo e ativo | Não |

Fontes: `EditorBridge.cpp` (`kCompMeta`, `componentsJson`, `inspectorJson`,
`setComponentPropValue`, `attachComponentError`), `InspectorPanel.kt`,
`ConsolePanel.kt` e `WorkspaceFloatingWindow.kt`. O C++ clássico conserva
um editor de script (`ui/ScriptEditor.cpp`) e uma timeline (`ui/Timeline.cpp`),
chamados em `platform/main.cpp`; isto não demonstra acesso por Compose.
