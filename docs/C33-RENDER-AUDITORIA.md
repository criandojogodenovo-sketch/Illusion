# Fase 0 — auditoria de luz e geometria móvel

Base auditada: `8ae3ebd`, ILLUSION 1.2.2 (`versionCode 158`). As referências
abaixo distinguem código já ligado ao motor de interface ou trabalho futuro.
Não houve alteração de produto nem ensaio físico. **A implementação aguarda aprovação.**

Os caminhos da tabela são relativos a `app/src/main/`, salvo indicação em contrário.

| Área | Estado | Evidência no código |
|---|---|---|
| Luz direccional do ambiente | **Existe** | O motor fornece um par direcção/cor do céu procedural ou a luz fixa padrão; o material usa uma única luz direccional e um termo ambiente. `cpp/platform/main.cpp:6735–6753`, `cpp/render/Material.cpp:109–155`. |
| TICs de luz direccional, ponto e spot | **Não existe** | O registo de componentes e o catálogo do Inspector não têm esses tipos. `WorldEnvironment` é editável e persistido, mas não é um TIC de luz. O gizmo de câmara é referência para separar editor/jogo, não um gizmo de luz. `cpp/core/ComponentStore.cpp:23–76`, `cpp/editor-bridge/EditorBridge.cpp:418–439,581–638`, `cpp/core/SceneSerializer.cpp:1253–1394`, `cpp/platform/main.cpp:8752–8758`. |
| Sombras de objectos | **Não existe** | O shader de iluminação não tem amostragem de sombra nem foi localizado um passe de shadow map. A modulação das nuvens é do céu, não projecção de sombras de geometria. `cpp/render/Material.cpp:103–165`, `cpp/render/SkyRenderer.cpp:217–228`, `java/vv/goni/settings/SettingsPage.kt:167–180`. |
| Base de ambiente para GI | **Parcial** | O HDRI pode ajustar um multiplicador ambiente pela média de luminância. Não há GI por sondas, captação local, bounces nem sondas de reflexão no caminho auditado. `cpp/platform/main.cpp:4950–4975`, `cpp/components/Environment.h:211–242`, `cpp/render/Material.cpp:149–155`. |
| AO em ecrã | **Não existe** | A leitura de `occlusionTexture` no importador não é AO em ecrã. O FBO actual de escala tem profundidade em renderbuffer e apresenta a cor via blit; não expõe profundidade amostrável para AO. `cpp/assets/GltfImporter.cpp:829–838`, `cpp/render/ViewportFbo.h:52–89`. |
| Geometria em blocos e streaming | **Existe** | `.gmesh` v3 tem tabela plana; `BlockMesh` lê por faixas e partilha a cache LRU entre geometria normal e LOD. Não é uma hierarquia de clusters. `cpp/assets/GOwnFormats.h:98–127,409–428`, `cpp/render/BlockMesh.cpp:511–515,685–706`. |
| LOD automático por clusters | **Parcial** | GLOD oferece uma variante reduzida por bloco. O Inspector ajusta `lodDistance` por TIC, desligado por defeito; a escolha é por distância ao centro do bloco. Não há hierarquia multinível nem escolha por erro projectado. Malhas no caminho directo podem ficar fora de GLOD. `cpp/components/MeshRenderer.h:59–66`, `cpp/editor-bridge/EditorBridge.cpp:325–334`, `cpp/render/BlockMesh.cpp:644–662,926–938`, `cpp/render/GpuAssets.cpp:93–124`. |
| Culling por frustum | **Existe** no caminho em blocos; cobertura **parcial** | Seis planos e AABB por bloco antes da submissão; existe também descarte na animação de TICs skinados. Não abrange todos os draws estáticos directos. `cpp/render/BlockMesh.cpp:601–641,909–938`, `cpp/core/AnimationSystem.cpp:69–81`, `cpp/platform/main.cpp:7018–7036`. |
| Culling por oclusão da geometria | **Não existe** | A classificação de blocos não consulta visibilidade por profundidade; o depth test do raster não evita a submissão. Não foi localizado Hi-Z nem queries de oclusão nesse caminho. `cpp/render/BlockMesh.cpp:926–944`, `cpp/render/Renderer.cpp:469–483`. |
| Qualidade que deve ser reutilizada | **Parcial** | Escala da viewport funcional, com preferência, confirmação do motor, dimensões reais e FPS; há ainda perfis de textura. Baixa/Média/Alta e sombras aparecem desactivados na secção Qualidade. Não criar uma segunda secção nem presumir que esses presets já comandam o motor. `java/vv/goni/settings/AppSettings.kt:9–37`, `java/vv/goni/settings/SettingsPage.kt:117–180`, `cpp/editor-bridge/EditorBridge.cpp:1234–1238`, `cpp/assets/TexturePolicy.cpp:19–35`. |
| Interruptores e custo por técnica | **Parcial** | Há controlo de LOD por TIC, FPS, contadores, tempo total do frame e tempos de operações de blocos. Não há um interruptor e custo em ms para cada técnica pedida; os tempos CPU de operações de blocos não são tempos GPU do passe. `cpp/render/BlockMesh.cpp:692–706,746–775`, `cpp/platform/main.cpp:8393–8416,8510–8518`. |
| UI e protecções | **Parcial** | O Hub já tem vidro/sapphire e a raiz Compose aplica insets. O capturador está ligado. Há `runCatching` no diagnóstico e chaves de TIC únicas; o polling protege a decodificação e conserva o último snapshot publicado, mas uma entrada malformada de ficheiro ainda pode rejeitar o snapshot inteiro. `java/vv/goni/hub/HubPortal.kt:155–161`, `java/vv/goni/editor/EditorOverlay.kt:240–257`, `AndroidManifest.xml:47`, `java/vv/goni/editor/OverlayDiagnostics.kt:59–63`, `java/vv/goni/editor/HierarchyPanel.kt:145`, `java/vv/goni/editor/EditorClient.kt:285–324,655–679`. |

**Provado:** a distinção entre ambiente e iluminação por TIC, e entre GLOD por
bloco/frustum e geometria hierárquica com oclusão, é verificável no código.
As bases existentes não constituem «Lumen» nem «Nanite».

**Hipóteses de implementação:** introduzir primeiro os TICs de luz reais com
Inspector, gizmo de editor e persistência `.goni`; depois avaliar GI móvel
por sondas e AO, e evoluir GLOD/streaming para clusters hierárquicos. Ligar
interruptores e medições à secção existente; apresentar o indisponível como
«em breve», sem números inventados. Sem cenas de demonstração.

**Pendente no C33:** não há dispositivo ADB ligado nem captura física.
Desempenho, orçamento GPU, legibilidade e ausência de cortes a 800×360 dp
não estão verificados. Em cada fase futura, separar medições CPU/GPU,
manter captura de falhas, formatar floats sem `%d`, validar os novos campos
do snapshot e usar chaves estáveis. Não declarar validação só por build.
