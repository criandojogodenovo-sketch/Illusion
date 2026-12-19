# app/src/main/cpp/CMakeLists.txt — G.One VV (F1→F4)
# Core C++17 + NativeActivity (native_app_glue do NDK).
cmake_minimum_required(VERSION 3.22.1)
project(goni_vv LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 0.9.3 (REG-002/R-006, hotfix) — OBOE, o backend PRIMÁRIO do áudio:
# google/oboe (LICENÇA Apache-2.0 — ver docs/RELATORIO-0.9.3.md), versão
# PINADA 1.9.3 (>=1.8.0 exigido; tag do upstream, GIT_SHALLOW p/ rapidez).
# PORQUE FetchContent (e não prefab/Maven): a fonte de verdade fica NO
# CMake (uma só pinagem), funciona com o NDK+CMake do SDK já usados pela
# build, e a suíte do host testa o MESMO TU (OboeBackend.cpp) contra o
# stub tests/stub/oboe/Oboe.h — o padrão StorageBridge/jni.h da casa.
# SÓ na build Android: a suíte do host NÃO configura este ficheiro (os
# alvos de teste compilam as fontes diretamente com o stub primeiro).
if(ANDROID)
    include(FetchContent)
    FetchContent_Declare(
        oboe
        GIT_REPOSITORY https://github.com/google/oboe.git
        GIT_TAG        1.9.3
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(oboe)
endif()

# Fontes do goni_vv (F3: componentes + registry/store; presets/serializer/ui entram nos próximos passos).
add_library(goni_vv SHARED
        voni/VoniGrammar.cpp   # 0.9.2: V.ONI (spec §§1-12)
        voni/VoniCompile.cpp
        voni/VoniVm.cpp
        voni/VoniHighlight.cpp
        voni/VoniDocs.cpp
        voni/VoniEngineHost.cpp
        voni/VoniRegistry.cpp
        voni/VoniTykers.cpp
        core/VoniSystem.cpp
        core/Bench.cpp
        ui/ScriptEditor.cpp   # 0.9.2: editor de script (portrait+IME)
        ui/DocsScreen.cpp     # 0.9.2: Settings → Docs
        core/Types.h
        core/Handle.h
        core/Tic.h
        core/Component.h
        core/ComponentStorage.h
        core/ComponentRegistry.h
        core/ComponentRegistry.cpp
        core/ComponentStore.h
        core/ComponentStore.cpp
        core/Presets.h
        core/Presets.cpp
        core/Json.h
        core/ProjectStorage.h
        core/ProjectStorage.cpp
        core/AssetPersist.h
        core/AssetPersist.cpp
        core/FsStorage.h
        core/FsStorage.cpp
        # F5.4: projeto sobre a pasta SAF escolhida no Gestor de Projetos
        platform/SafIo.h
        platform/ProjectSlot.h
        core/SafStorage.h
        core/SafStorage.cpp
        core/SceneBounds.h   # 0.8.9: AABB da cena → far dinâmico editor+Play
        core/AudioEngine.h
        core/AudioEngine.cpp   # 0.8.11: misturador de clipes .gi (puro)
        assets/Assets.h
        assets/ObjImporter.h
        assets/ObjImporter.cpp
        # 0.8.10: formatos próprios (.gmesh/.gtext/.gm) + conversor streaming
        assets/GOwnFormats.cpp
        assets/AssetConverter.cpp
        # 0.10-M (PASSO 3): o conversor STREAMING glTF/GLB → .gmesh v3
        assets/GmeshV3Stream.cpp
        # 0.8.10: archives — parser ZIP próprio + inflate zlib
        assets/ZipExtract.cpp
        # 0.8.11: ÁUDIO — contentor .gi + IMA-ADPCM + WAV + decoders vendors
        # (minimp3/stb_vorbis implementam-se AQUI num ÚNICO TU)
        assets/GiFormat.cpp
        assets/AudioCodecs.cpp
        assets/ObjExporter.h
        assets/ObjExporter.cpp
        assets/ResourceManager.h
        assets/ResourceManager.cpp
        assets/GltfImporter.h
        assets/GltfImporter.cpp
        assets/GltfTextures.h
        assets/GltfTextures.cpp
        assets/GltfInstantiate.h
        assets/GltfInstantiate.cpp
        assets/GltfAnim.h
        assets/GltfAnim.cpp
        # ANIM-IMPORT F2: o FBX 7.x — o decoder zlib/DEFLATE PURO + o parser
        # binário/ASCII (faltavam AQUI: o link do APK perdia o parseFbxAny
        # desde a F2 — a suíte do host compila pelo CMake dos tests, o APK
        # por ESTE; a REPARAÇÃO devolve o release às mãos do dono)
        assets/FbxInflate.h
        assets/FbxInflate.cpp
        assets/FbxImporter.h
        assets/FbxImporter.cpp
        assets/PngLoader.h
        assets/PngLoader.cpp
        assets/TextureCompressor.h
        assets/TextureCompressor.cpp
        assets/MipGen.h
        assets/MipGen.cpp
        assets/TextureCache.h
        assets/TextureCache.cpp
        assets/TexturePipeline.h
        assets/TexturePipeline.cpp
        assets/TexturePolicy.cpp   # 0.10-M (PASSO 5A): os 3 perfis do projeto
        assets/ThumbRender.cpp     # 0.10-M (PASSO 5C): o render software das thumbs
        assets/ThumbIndex.cpp      # 0.10-M (PASSO 5C): o índice (render sob demanda)
        assets/ImpostorIndex.cpp   # 0.11-W (3.75b): o índice do impostor (o pico é UM bloco)
        assets/Etc2Compressor.cpp
        assets/AstcCompressor.cpp
        assets/stb/stb_image.h
        # F5.1-A: vendors de compressão (licenças preservadas nas pastas)
        vendor/etcpak/ProcessRGB.cpp
        vendor/etcpak/Tables.cpp
        vendor/etcpak/Dither.cpp
        vendor/astc-encoder/astcenc_averages_and_directions.cpp
        vendor/astc-encoder/astcenc_block_sizes.cpp
        vendor/astc-encoder/astcenc_color_quantize.cpp
        vendor/astc-encoder/astcenc_color_unquantize.cpp
        vendor/astc-encoder/astcenc_compress_symbolic.cpp
        vendor/astc-encoder/astcenc_compute_variance.cpp
        vendor/astc-encoder/astcenc_decompress_symbolic.cpp
        vendor/astc-encoder/astcenc_diagnostic_trace.cpp
        vendor/astc-encoder/astcenc_entry.cpp
        vendor/astc-encoder/astcenc_find_best_partitioning.cpp
        vendor/astc-encoder/astcenc_ideal_endpoints_and_weights.cpp
        vendor/astc-encoder/astcenc_image.cpp
        vendor/astc-encoder/astcenc_integer_sequence.cpp
        vendor/astc-encoder/astcenc_mathlib.cpp
        vendor/astc-encoder/astcenc_mathlib_softfloat.cpp
        vendor/astc-encoder/astcenc_partition_tables.cpp
        vendor/astc-encoder/astcenc_percentile_tables.cpp
        vendor/astc-encoder/astcenc_pick_best_endpoint_format.cpp
        vendor/astc-encoder/astcenc_quantization.cpp
        vendor/astc-encoder/astcenc_symbolic_physical.cpp
        vendor/astc-encoder/astcenc_weight_align.cpp
        vendor/astc-encoder/astcenc_weight_quant_xfer_tables.cpp
        render/Texture.h
        render/Texture.cpp
        render/ThumbPng.cpp   # 0.9.0: miniatura do projeto (thumb.png)
        core/UndoStack.cpp   # 0.9.0: undo/redo por snapshot + snapTic/pasteAsNew (faltou no APK: ld.lld undefined symbol no CI)
        render/GpuAssets.h
        render/GpuAssets.cpp
        render/BlockMesh.cpp   # 0.10-M (PASSO 4): render por blocos
        core/Project.h
        core/Project.cpp
        core/SceneSerializer.h
        core/SceneSerializer.cpp
        core/Tick.h
        core/TransformSystem.h
        core/TransformSystem.cpp
        # ILLUSION 1.0.0 (STAGE 1): a ponte editor↔engine (o JNI
        # StorageBridge.cpp chama; os DOIS CMakeLists têm-na)
        editor-bridge/EditorBridge.cpp
        editor-bridge/ComponentProps.cpp
        editor-bridge/VoniReflect.cpp   # 1.2.25: a reflexão V.ONI
        render/DrawDiag.cpp
        editor-bridge/ScriptBridge.cpp
        editor-bridge/AnimationBridge.cpp

        core/AnimationSystem.h
        core/AnimationSystem.cpp
        core/Scene.h
        core/Scene.cpp
        core/Time.h
        core/Time.cpp
        components/Transform3D.h
        components/MeshRenderer.h
        components/BodyComp.h
        components/InputMap.h
        components/TouchControls.h
        components/TouchControls.cpp
        # 0.7.7: câmara de cena (componente + invariante de ativa)
        components/CameraComp.h
        core/CameraUtil.h
        core/CameraUtil.cpp
        # 0.7.0: UI criável (UiCanvas — elementos + ações declarativas)
        components/UiCanvas.h
        components/UiCanvas.cpp
        components/AnimationPlayer.h
        components/AnimationPlayer.cpp
        components/SkeletonComp.h
        components/SkeletonComp.cpp
        physics/Shapes.h
        physics/Shapes.cpp
        physics/InputSource.h
        physics/PhysicsSystem.h
        physics/PhysicsSystem.cpp
        math/Math.h
        render/Vertex.h
        render/Mesh.h
        render/Mesh.cpp
        render/Material.h
        render/Material.cpp
        render/Cube.h
        render/Cube.cpp
        render/Primitives.h
        render/Primitives.cpp
        render/Grid.h
        render/Grid.cpp
        render/SkyRenderer.h   # 0.12-Y (3.Y-D): o céu procedural (gradiente +
        render/SkyRenderer.cpp #   sol + nuvens FBM 2D animadas — o padrão Pbr.h)
        render/ParticleShader.h  # 0.12-Y-F1: as puras fx:: + os shaders GLSL
        render/ParticleRenderer.h  # 0.12-Y-F1: as partículas GPU (o VS anima;
        render/ParticleRenderer.cpp#   UM draw call instanciado por emissor)
        render/RopeRender.h    # 1.2.8 (ADR-011): a corda por LINHA (o verlet
        render/RopeRender.cpp  #  é do PhysicsSystem; 1 draw GL_LINES por corda)
        render/WaterShader.h   # 1.2.9 (ADR-006): os shaders da água (a réplica
        render/WaterRender.h  #  da onda + o Fresnel de 2 termos céu/sol)
        render/WaterRender.cpp # 1 draw GL_TRIANGLES BLEND por TIC de água
        render/VegetationShader.h # 1.2.9 (ADR-006): os shaders da vegetação
        render/VegetationRender.h # (o billboard + o vento do perfil)
        render/VegetationRender.cpp # 1 draw instanciado por TIC de vegetação
        render/Camera.h
        render/Camera.cpp
        render/DrawStats.h
        render/QuadBatch.h
        render/Renderer.h
        render/Renderer.cpp
        ui/FontAtlas.h
        ui/FontAtlas.cpp
        # 0.8.11: o workspace modo ÁUDIO (clips/gravar/waveform/atribuir)
        ui/AudioWorkspace.h
        ui/AudioWorkspace.cpp
        ui/UiContext.h
        ui/UiContext.cpp
        ui/LayoutDump.cpp   # 0.9.6.5 (GRUPO B): layout exportado + validador
        ui/EditorUi.h
        ui/EditorUi.cpp
        # 0.7.6: barra final de 5 grupos (G1..G5) + 8 ícones vetoriais
        ui/Toolbar.cpp
        ui/ViewportChrome.cpp   # 0.9.0: chrome do viewport (stack/toolbar/triad)
        ui/BottomPanel.cpp   # 0.9.0: painel de baixo (spec E/K)
        ui/SettingsPage.cpp   # 0.9.0: página de Settings (spec I)
        ui/TextWindow.h   # 0.9.1: janela de texto pesado (portrait + IME)
        ui/TextWindow.cpp
        ui/Timeline.h
        ui/Timeline.cpp
        ui/Icons.cpp
        ui/Brand.h   # 0.9.6.18 (D6): a marca numa função com LOD
        ui/Brand.cpp
        ui/Strings.h   # 0.9.6.18 (D4): a tabela localizada do Settings
        ui/Strings.cpp
        # 0.7.7: gizmo da câmara (frustum wireframe + handles + game view)
        ui/CamGizmo.cpp
        ui/TerrainSculpt.cpp   # fase/terreno T2: a escultura
        # 0.7.0: UI criável — runtime (layout ancorado/draw/hit-test/ações)
        # e editor dedicado (viewport 2D WYSIWYG, teclado in-app, diálogos)
        ui/UiRuntime.h
        ui/UiRuntime.cpp
        ui/UiEditor.h
        ui/UiEditor.cpp
        # 1.2.7 (ADR-005 P1/P2): o input dos widgets de jogo em Play (o foco/
        # escrita do InputText + o drag do ScrollVert) — SEM ele o LINK do
        # goni_vv falhava (o main.cpp referencia os 4 símbolos; o CI apanhou
        # no passo assembleRelease da run 47256287544)
        ui/PlayWidgets.h
        ui/PlayWidgets.cpp
        # 1.2.12 (ADR-008 · FASE 5): o painel de DIÁLOGO em Play (a máquina
        # + o feed do dedo + o draw — o molde PlayWidgets) e o PASSO do NPC
        # (o .cpp existe porque o tick precisa da Scene completa)
        ui/DialogRuntime.h
        ui/DialogRuntime.cpp
        components/DialogComp.h
        components/NpcComp.h
        components/NpcComp.cpp
        # 0.7.1: transições de cena (fade/slide)
        ui/SceneFx.h
        ui/SceneFx.cpp
        # 0.6.9: gizmos de transformação (Mover/Rodar/Escalar — hit-test
        # 3D + drag com âncoras + desenho projetado em linhas de ecrã)
        ui/Gizmo.cpp
        ui/stb/stb_truetype.h
        platform/Log.h
        platform/EngineLog.h
        platform/EngineLog.cpp
        # 1.2.28 (R-086): o traço passivo do boot (boot-trace.txt)
        platform/BootTrace.h
        platform/BootTrace.cpp
        platform/CrashHandler.h
        platform/CrashHandler.cpp
        platform/BuildInfo.cpp
        # F5.2: File API direta (POSIX; compilado também na suíte do core)
        platform/FileApi.h
        platform/FileApi.cpp
        platform/EglContext.h
        platform/EglContext.cpp
        platform/InputState.h
        platform/InputState.cpp
        # F5.2: ponte All Files Access (device-only — a suíte core compila
        # sem este TU; FileApi.h é compilado no core)
        platform/StorageBridge.cpp
        # 1.2.10 (FASE 3.1): o worker de I/O SAF — TODO o content:// (o
        # bridgeOpenFd incluído) corre na thread "goni-io" com espera
        # limitada ~3 s; a thread do tick nunca mais chama o provider
        platform/SafDispatch.h
        platform/SafDispatch.cpp
        # 0.9.1: IME do sistema — fila Java→engine + política de orientação
        platform/ImeQueue.h
        platform/ImeQueue.cpp
        # 0.8.11: ÁUDIO — backend de saída. AudioOut.cpp é COMUM (probe
        # harness + fábricas stub no host); AudioOutDevice.cpp é ANDROID
        # APENAS (AAudio via dlopen — o minSdk 24 não liga a API 26 — e o
        # AudioTrack JNI; o CI assembleRelease compila-verifica este TU)
        platform/AudioOut.cpp
        # 0.9.3 (REG-002): OboeBackend.cpp é TU COMUM — no APK compila contra
        # o oboe REAL (FetchContent acima); no host da suíte/link_parity
        # contra o stub tests/stub/oboe/Oboe.h (tests/stub vem primeiro no
        # include path) — o MESMO código de produção vigiado pelo CI
        platform/OboeBackend.cpp
        platform/main.cpp
        # ILLUSION UI 2.0 — ETAPA 1 da INTEGRAÇÃO 1.2.29 (2026-12-20): o
        # transplante VERBATIM das fontes ui2/ da ponta UI2 bc2ae6f (a
        # «zona limpa» da auditoria §4.4 — a engine nunca tocou o dir).
        # NESTA ETAPA o main.cpp da 1.2.29 AINDA NÃO referencia o ui2/ (a
        # ETAPA 2 aplica os ganchos g_ui2); os comentários das FASES abaixo
        # são os ORIGINAIS da linha UI2.
        # ILLUSION UI 2.0 (FASE 1 — UI Core): o novo núcleo de UI — UID +
        # documento + hierarquia; C++17 puro, sem GL/Android/JNI/Compose.
        # A engine AINDA não o referencia (nenhum include novo fora do ui2/)
        # — as fases seguintes ligam-no ao vivo (layout/transform/render).
        ui2/UID.cpp
        ui2/UIComponent.cpp
        ui2/UIHierarchy.cpp
        ui2/UIDocument.cpp
        # ILLUSION UI 2.0 (FASE 2 — Layout Engine): o resolvedor de viewport
        # (Expand 1280×720 + safe area) e o motor Measure/Arrange (âncoras,
        # Fixed/Stretch/Hug/Fill, Column/Row, invalidação). Também C++17
        # puro — a engine continua NÃO o referenciando (o renderer e o
        # editor Compose ligam-no nas fases seguintes, quando existirem).
        ui2/UIViewport.cpp
        ui2/UILayoutEngine.cpp
        # ILLUSION UI 2.0 (FASE 3 — Transform System): o motor de
        # transformações visuais (matrizes 2D locais/globais por UID, cache
        # com invalidação de descendentes, conversões local/global). C++17
        # puro — LÊ o UILayoutEngine (geometria-base) e NUNCA o altera; a
        # engine continua NÃO o referenciando (gizmos/render/editor Compose
        # ligam-no nas fases seguintes, quando existirem).
        ui2/UITransformEngine.cpp
        # ILLUSION UI 2.0 (FASE 4 — Renderer): o emissor visual + a camada de
        # assets. CONSOME os rects do UILayoutEngine e as matrizes do
        # UITransformEngine (SÓ LÊ) e emite nos QuadBatch/Renderer EXISTENTES
        # (o GL continua TODO no render/ — nenhum shader novo, nenhuma
        # segunda gestão de texturas, o renderer antigo segue intocado).
        ui2/UIAsset.cpp
        ui2/UIRenderer.cpp
        # ILLUSION UI 2.0 (FASE 5 — Componentes visuais): os 17 componentes
        # sobre as FASES 1-4 (a tabela lateral por UID — NAO uma segunda
        # arvore; os defaults auditados; a pele por tipo pelas primitivas
        # PUBLICAS do UIRenderer — o walk liga-a por set_component_styles).
        ui2/UIComponents.cpp
        # ILLUSION UI 2.0 (FASE 6 — Integração na aplicação): o HOSPEDEIRO no
        # ciclo real (INIT/feed/draw/TERM) — o ÚNICO TU do ui2/ que toca a
        # camada da APP (platform/InputState + ImeQueue + render/GpuAssets);
        # o platform/main.cpp liga-o ao frame (o ponto do g_ui.endFrame).
        ui2/UIApp.cpp
        # ILLUSION UI 2.0 (FASE 7-complemento — o INSPECTOR): o modelo de
        # inspecção/edição pelas tabelas REAIS (F1 árvore/F2 layout/F3
        # transform/F4 pintura/F5 componentes — puro C++17, zero GL).
        ui2/UIInspector.cpp
        # ILLUSION UI 2.0 (FASE 8 — HIERARQUIA e BIBLIOTECA): a vista
        # achatada da árvore REAL (expandir/recolher por UID, a revelação
        # da selecção) + as operações de organização da F1 com a limpeza
        # das tabelas + o modelo puro da biblioteca de recursos (o catálogo
        # chega pelo main; a validação pela resolução da F4).
        ui2/UIHierarchyView.cpp
        ui2/UILibrary.cpp)

if(ANDROID)
        target_sources(goni_vv PRIVATE
                platform/AudioOut.h
                platform/AudioStartGate.h
                platform/AudioOutDevice.cpp)
endif()

# 0.9.3: o oboe REAL liga à lib (FetchContent) — SÓ na build Android
if(ANDROID)
        target_link_libraries(goni_vv oboe)
endif()

target_include_directories(goni_vv PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/vendor/etcpak
        ${CMAKE_CURRENT_SOURCE_DIR}/vendor/astc-encoder)

# F5.1-A: flags por TU dos vendors.
#  • etcpak: usa SSE4.1 quando disponível (x86_64 — hospedeiro/CI; no
#    Android arm64 o caminho NEON liga sozinho via __ARM_NEON).
#  • astc-encoder: SIMD auto-detectado pelos headers (NEON no arm64);
#    -fsigned-char estabiliza a matemática de char em ARM.
if(NOT ANDROID)
        set_source_files_properties(
                vendor/etcpak/ProcessRGB.cpp
                vendor/etcpak/Tables.cpp
                vendor/etcpak/Dither.cpp
                PROPERTIES COMPILE_OPTIONS "-msse4.1;-w")
endif()
set_source_files_properties(
        vendor/astc-encoder/astcenc_averages_and_directions.cpp
        vendor/astc-encoder/astcenc_block_sizes.cpp
        vendor/astc-encoder/astcenc_color_quantize.cpp
        vendor/astc-encoder/astcenc_color_unquantize.cpp
        vendor/astc-encoder/astcenc_compress_symbolic.cpp
        vendor/astc-encoder/astcenc_compute_variance.cpp
        vendor/astc-encoder/astcenc_decompress_symbolic.cpp
        vendor/astc-encoder/astcenc_diagnostic_trace.cpp
        vendor/astc-encoder/astcenc_entry.cpp
        vendor/astc-encoder/astcenc_find_best_partitioning.cpp
        vendor/astc-encoder/astcenc_ideal_endpoints_and_weights.cpp
        vendor/astc-encoder/astcenc_image.cpp
        vendor/astc-encoder/astcenc_integer_sequence.cpp
        vendor/astc-encoder/astcenc_mathlib.cpp
        vendor/astc-encoder/astcenc_mathlib_softfloat.cpp
        vendor/astc-encoder/astcenc_partition_tables.cpp
        vendor/astc-encoder/astcenc_percentile_tables.cpp
        vendor/astc-encoder/astcenc_pick_best_endpoint_format.cpp
        vendor/astc-encoder/astcenc_quantization.cpp
        vendor/astc-encoder/astcenc_symbolic_physical.cpp
        vendor/astc-encoder/astcenc_weight_align.cpp
        vendor/astc-encoder/astcenc_weight_quant_xfer_tables.cpp
        PROPERTIES COMPILE_OPTIONS "-w;-fsigned-char")

# Shim do sistema para NativeActivity (fonte oficial do NDK).
# FIX UnsatisfiedLinkError: o glue tem de ser compilado DENTRO de goni_vv.
# Antes era uma static library ligada por nome — como nenhum objeto de goni_vv
# referencia ANativeActivity_onCreate, o linker não extraía
# android_native_app_glue.o do .a e o símbolo de entrada nunca chegava ao
# libgoni_vv.so → UnsatisfiedLinkError no arranque do NativeActivity.
if(ANDROID)
        set(VV_GLUE_DIR ${ANDROID_NDK}/sources/android/native_app_glue)
        target_sources(goni_vv PRIVATE ${VV_GLUE_DIR}/android_native_app_glue.c)
        target_include_directories(goni_vv PRIVATE ${VV_GLUE_DIR})
        # Preserva os símbolos de entrada na ligação (defensivo: o -u força o
        # linker a resolver os símbolos, extraindo os objetos que os definem,
        # mesmo que o glue um dia volte a ser static library). Forma
        # -Wl,-u,SYMBOL: um token por símbolo (o CMake deduplica flags -u
        # repetidos, o que deixaria o segundo símbolo órfão).
        target_link_options(goni_vv PRIVATE
                -Wl,-u,ANativeActivity_onCreate
                -Wl,-u,android_main)
endif()

target_link_libraries(goni_vv
        android
        EGL
        GLESv3
        log
        z    # 0.8.10: inflate do ZIP (libz do NDK)
        dl)  # 0.8.11: dlopen/dlsym do AAudio (minSdk 24 + API 26+ no mesmo binário)
