#!/usr/bin/env python3
"""R-078 (docs/REGRESSOES.md) — o campo editável que não grava nunca mais falha em silêncio.

A auditoria do dono (1.2.4.3): «campo que não grava deve avisar, nunca
falhar em silêncio». O caminho de um campo do Inspector é TRIPLO e cada
troço vive num sítio diferente — quebrar UM é perder a edição sem aviso:

  publish  editor-bridge/EditorBridge.cpp  componentsJson: prop(...,true)
  whitelist editor-bridge/EditorBridge.cpp setComponentPropValue: prop ==
  save+load core/SceneSerializer.cpp       appendComponentJson/fillX

ESTE GATE afere os TROÇOS por (componente, prop) contra a TABELA abaixo —
A TABELA É A AUDITORIA E O CONTRATO: (comp → {propId: chaveDoSave}). As
chaves divergem dos ids (lod→lodDist, max→maxP, skyColor→sky…); o valor
RUNTIME = não grava POR DESENHO (exige o selo «runtime» no InspectorPanel
— o aviso honesto na legenda, nunca silêncio). Um campo novo editável
SEM entrada na tabela = VERMELHO (o autor liga os três troços OU declara
RUNTIME com selo); uma entrada sem troço = VERMELHO.

Âmbito: os *Dialog.kt têm o R-077; as props SÓ LEITURA (w=0) não passam
por aqui (não há edição a perder).
"""
import os
import re
import sys

ROOT = sys.argv[1] if len(sys.argv) > 1 else '.'
BRIDGE = os.path.join(ROOT, 'app/src/main/cpp/editor-bridge/EditorBridge.cpp')
SER = os.path.join(ROOT, 'app/src/main/cpp/core/SceneSerializer.cpp')
UI = os.path.join(ROOT, 'app/src/main/java/vv/goni/editor/InspectorPanel.kt')

RUNTIME = 'RUNTIME'

# comp → (C++ type do serializer, {propId: chaveDoSave}) — A TABELA DA AUDITORIA
TABLE = {
    'MeshRenderer': ('MeshRenderer', {
        'tint': 'tint', 'lod': 'lodDist', 'instancing': 'instancing',
        'streaming': 'streaming', 'tex': 'texPath', 'texNormal': 'texNormal',
        'texMetalRough': 'texMetalRough', 'texEmissive': 'texEmissive',
        'texOcclusion': 'texOcclusion',
        # 1.2.6 (A.6): os factores de material POR TIC (todos no "matf")
        'metal': 'matf', 'rough': 'matf', 'emissive': 'matf',
        'matfOn': 'matf',
    }),
    'Light': ('Light', {
        'kind': 'kind', 'enabled': 'enabled', 'color': 'color',
        'intensity': 'intensity', 'range': 'range',
        'innerAngleDeg': 'innerAngleDeg', 'outerAngleDeg': 'outerAngleDeg',
    }),
    'Camera': ('CameraComp', {
        'fov': 'fov', 'near': 'near', 'far': 'far', 'projection': 'proj',
        'orthoSize': 'orthoSize', 'showFrustum': 'frustum',
    }),
    'BodyComp': ('BodyComp', {'type': 'body', 'shape': 'shape',
                               'rest': 'rest',
                               # 1.2.8 (ADR-011): o perfil de vento
                               'windp': 'windp'}),
    # 1.2.8 (ADR-011): a corda — elos/comprimento/raio (as chaves do
    # serializer segs/len/r; a edição re-nasce a corda no próximo tick)
    'RopeComp': ('RopeComp', {'segs': 'segs', 'len': 'len', 'r': 'r'}),
    # 1.2.9 (ADR-006): a água — cor/transparência/altura de onda (as
    # chaves do serializer wave/alpha/cor; a pegada é a escala do TIC)
    'AguaComp': ('WaterComp', {'cor': 'cor', 'alpha': 'alpha',
                               'wave': 'wave', 'active': 'active'}),
    # 1.2.9 (ADR-006): a vegetação — tipo/raio/densidade/semente (as
    # chaves do serializer tipo/raio/dens/seed; o plantio re-nasce por frame)
    'VegetationComp': ('VegetationComp', {'tipo': 'tipo', 'raio': 'raio',
                                          'densidade': 'dens',
                                          'semente': 'seed',
                                          'active': 'active'}),
    # 1.2.12 (ADR-008 · FASE 5): o NPC — velocidade/loop no Inspector (as
    # chaves do serializer spd/loop; os WAYPOINTS e o diálogo ligado são
    # da ABA Diálogos — o comando npcSetWaypoints, o MESMO domínio do
    # Canva: não há prop de Inspector a perder). O DialogComp não tem
    # props editáveis no Inspector (a contagem é SÓ LEITURA w=0 — fora
    # do âmbito por desenho)
    'NpcComp': ('NpcComp', {'spd': 'spd', 'loop': 'loop'}),
    # 1.2.6 (ADR-001): os colisores — a edição é da 1.ª forma (cx/cy/cz → o
    # "center" do serializer; he/r/hh → as chaves da forma; trigger/mask)
    'Collider': ('ColliderComp', {
        'form': 'form', 'cx': 'center', 'cy': 'center', 'cz': 'center',
        'he': 'he', 'r': 'r', 'hh': 'hh', 'trigger': 'trigger',
        'mask': 'mask',
    }),
    'AnimationPlayer': ('AnimationPlayer', {'playing': RUNTIME}),
    'Script': ('ScriptComp', {'autoPlay': 'auto'}),
    'AudioPlayer': ('AudioPlayer', {
        'clip': 'clip', 'volume': 'volume', 'pitch': 'pitch',
        'loop': 'loop', 'autoplay': 'autoplay',
        # 1.2.11 (FASE 4 · a aba Áudio): o 3D (posicional + os raios
        # mín/máx — gravados só quando posicional) e o BARRAMENTO do
        # misturador (só quando != Efeitos — o default omitido)
        'posicional': 'posicional', 'rint': 'rint', 'rext': 'rext',
        'bus': 'bus',
    }),
    'ParticleEmitter': ('ParticleEmitter', {
        'max': 'maxP', 'lifetime': 'life', 'spawnR': 'rad',
        'size0': 'szA', 'size1': 'szB', 'vel': 'vel', 'grav': 'grav',
        'col0': 'colA', 'col1': 'colB', 'active': 'active',
    }),
    'Environment': ('Environment', {
        'skyType': 'skyType', 'skyColor': 'sky', 'horizon': 'skyHor',
        'zenith': 'skyZen', 'sun': 'sunCol', 'sunDir': 'sunDir',
        'coverage': 'cloudCov', 'speed': 'cloudSpd', 'tod': 'tod',
        'autoCycle': 'cycOn', 'cycle': 'cycSpd', 'height': 'cloudH',
        'starDensity': 'starD', 'starBright': 'starB',
        'moonPhase': 'moonP', 'moonBright': 'moonB',
        'fogDensity': 'fogDensity', 'fogColor': 'fog',
        'ambient': 'ambient', 'active': 'active',
    }),
    'WindTIC': ('WindTIC', {'dir': 'dir', 'strength': 'strength',
                            'active': 'active'}),
    'AmbientEnvironment': ('AmbientEnvironment', {
        'weather': 'weather', 'intensity': 'intensity',
        'target': 'target', 'active': 'active',
    }),
    'TerrenoComp': ('TerrainComp', {
        'chunksX': 'cx', 'chunksZ': 'cz', 'chunkWorld': 'cw',
        'lod1': 'lod1', 'lod2': 'lod2', 'tint': 'tint', 'tex': 'tex',
        'tex2': 'LOOP:tex%u', 'tex3': 'LOOP:tex%u', 'tex4': 'LOOP:tex%u',
        'active': 'active',
    }),
    'TouchControls': ('TouchControls', {
        'relX': 'pos', 'relY': 'pos', 'size': 'size', 'sens': 'sens',
        'dead': 'dead',
        # 1.2.6 (B.8): o 2.º botão (acao2) — pos/tamanho (a cor fica no
        # editor clássico, como a do 1.º)
        'btn2x': 'btn2pos', 'btn2y': 'btn2pos', 'btn2size': 'btn2size',
    }),
    # 1.2.11 (FASE 4 · o Canva): o CONTROL editável pela bridge — o
    # espelho do uiInspectorPlanControl do editor C++. As chaves do
    # serializer: as do appendUiElementJson PARTILHADO (o bloco próprio
    # chama-o) + as próprias do Control (esticar/margens/pivô/opacidade).
    # O save/load afere-se nos DOIS blocos (o caso especial do main).
    'Control': ('Control', {
        'x': 'x', 'y': 'y', 'w': 'w', 'h': 'h',
        'ah': 'ah', 'av': 'av', 'cor': 'color', 'texto': 'text',
        'tex': 'image', 'visivel': 'visible', 'spacing': 'spacing',
        'pad': 'pad', 'align': 'align', 'rot': 'rot', 'letra': 'fscale',
        'estilo': 'tstyle', 'scroll': 'scroll', 'acao': 'act',
        'alvo': 'target', 'param': 'param', 'stretch': 'stretch',
        'ml': 'ml', 'mt': 'mt', 'mr': 'mr', 'mb': 'mb',
        'px': 'px', 'py': 'py', 'op': 'op',
    }),
}


def read(path):
    with open(path, encoding='utf-8') as fh:
        return fh.read()


def function_block(src, signature):
    """O texto de UMA função: da assinatura à próxima função do ficheiro."""
    start = src.find(signature)
    if start < 0:
        return None
    nxt = src.find('\nvoid ', start + 1)
    nxt2 = src.find('\nbool ', start + 1)
    ends = [e for e in (nxt, nxt2) if e > 0]
    end = min(ends) if ends else len(src)
    return src[start:end]


def published_editables(bridge):
    """[(comp, propId)] — o que o componentsJson publica COM w=true.

    A janela é A LINHA do prop(...) — o valor pode trazer um ternário com
    parênteses, mas o w=true vive SEMPRE na própria linha da chamada.
    """
    heads = list(re.finditer(r'compHead\(list, "([^"]+)"', bridge))
    out = []
    for i, m in enumerate(heads):
        block = bridge[m.end():heads[i + 1].start()
                       if i + 1 < len(heads) else len(bridge)]
        for p in re.finditer(r'(?:propNum|propBool|propVec|prop)\(\s*p,\s*"([^"]+)"',
                             block):
            line = block[p.start():block.find('\n', p.start())]
            if re.search(r',\s*true\b', line):
                out.append((m.group(1), p.group(1)))
    return out


def main():
    if not (os.path.isfile(BRIDGE) and os.path.isfile(SER)):
        print('inspector-props: VERMELHO — ficheiros da bridge/serializer ausentes')
        return 1
    bridge = read(BRIDGE)
    ser = read(SER)
    ui = read(UI) if os.path.isfile(UI) else ''
    violations = []

    # 1) os troços de CADA entrada da tabela
    for comp, (_, props) in TABLE.items():
        for prop_id, save_key in props.items():
            # publish: o bloco do componente em componentsJson
            hm = re.search(r'compHead\(list, "%s"' % re.escape(comp), bridge)
            if not hm:
                violations.append(
                    f'{comp}.{prop_id}: SEM secção no Inspector da bridge '
                    '(compHead) — a tabela aponta para nada')
                continue
            nxt = re.search(r'\n    if \(const \w+\* \w+ = cs\.', bridge[hm.end():])
            block = bridge[hm.end():hm.end() + nxt.start()] if nxt else bridge[hm.end():hm.end() + 4000]
            # a prop DINÂMICA (LOOP) afere-se INTEIRA no ramo próprio abaixo
            # (o padrão do ciclo no publish/save/load) — o id literal não existe
            if not save_key.startswith('LOOP:') and \
                    not re.search(r'(?:propNum|propBool|propVec|prop)\(\s*p,\s*"%s"'
                                  % re.escape(prop_id), block):
                # o Light.kind nasce pelo helper das ESCOLHAS (lightKindProp)
                # 1.2.9: o VegetationComp.tipo idem (vegKindProp — as
                # ESCOLHAS nascem pelo helper do molde do Light)
                # 1.2.11: o CONTROL (o Canva) — as ESCOLHAS pelas strings
                # canónicas nascem pelos helpers controlAnchorProp (as
                # âncoras ah/av), controlAlignProp, controlTextStyleProp e
                # controlActionProp; o AudioPlayer.bus idem (controlChoiceProp)
                helper = (
                    (comp == 'Light' and prop_id == 'kind' and
                     'lightKindProp(p,' in block) or
                    (comp == 'VegetationComp' and prop_id == 'tipo' and
                     'vegKindProp(p,' in block) or
                    (comp == 'Control' and prop_id in ('ah', 'av') and
                     'controlAnchorProp(p,' in block) or
                    (comp == 'Control' and prop_id == 'align' and
                     'controlAlignProp(p,' in block) or
                    (comp == 'Control' and prop_id == 'estilo' and
                     'controlTextStyleProp(p,' in block) or
                    (comp == 'Control' and prop_id == 'acao' and
                     'controlActionProp(p,' in block) or
                    (comp == 'AudioPlayer' and prop_id == 'bus' and
                     'controlChoiceProp(p,' in block))
                if not helper:
                    violations.append(
                        f'{comp}.{prop_id}: SEM publicação editável (prop '
                        f'"{prop_id}" no bloco de {comp})')
            # whitelist: a lista branca do setComponentPropValue
            wl = (function_block(bridge, 'bool setLightProp(')
                  if comp == 'Light' else
                  whitelist_block(bridge, comp))
            if wl is None or ('prop == "%s"' % prop_id) not in wl:
                violations.append(
                    f'{comp}.{prop_id}: SEM ramo na lista branca '
                    '(setComponentPropValue) — a engine recusa às escondidas')
            # save + load no serializer (o bloco da função do componente).
            # 1.2.11: o CONTROL grava/lê pelo HELPER partilhado do elemento
            # (appendUiElementJson/fillUiElementJson — chamados pelo bloco
            # próprio do Control); a afereção cobre OS DOIS blocos.
            sblock = function_block(
                ser, 'void appendComponentJson(Json& arr, const %s*'
                % TABLE[comp][0])
            fblock = function_block(ser, 'void fill%s(' % fill_name(comp))
            if comp == 'Control':
                sblock = (sblock or '') + (
                    function_block(ser, 'void appendUiElementJson(') or '')
                fblock = (fblock or '') + (
                    function_block(ser, 'void fillUiElementJson(') or '')
            if save_key == RUNTIME:
                # o selo honesto na UI (a legenda «runtime (não grava)»)
                if prop_id not in ui or 'runtime' not in ui:
                    violations.append(
                        f'{comp}.{prop_id}: RUNTIME sem o selo no '
                        'InspectorPanel (a legenda «runtime (não grava)»)')
                continue
            if save_key.startswith('LOOP:'):
                # a prop DINÂMICA (o ciclo das camadas tex2..4 do Terreno: a
                # chave nasce por snprintf «tex%u» nos DOIS lados) — afere
                # o PADRÃO do ciclo no publish, no save e no load
                pat = save_key[5:]
                ok = (re.search(r'"%s"' % re.escape(pat), block) and
                      sblock is not None and
                      re.search(r'"%s"' % re.escape(pat), sblock) and
                      fblock is not None and
                      re.search(r'"%s"' % re.escape(pat), fblock))
                if not ok:
                    violations.append(
                        f'{comp}.{prop_id}: o ciclo dinâmico "{pat}" perdeu '
                        'um troço (publish/save/load)')
                continue
            if sblock is None or ('"%s"' % save_key) not in sblock:
                violations.append(
                    f'{comp}.{prop_id}: SEM gravação (addMember "{save_key}" '
                    'no serializer) — a edição morre ao guardar')
            if fblock is None or ('"%s"' % save_key) not in fblock:
                violations.append(
                    f'{comp}.{prop_id}: SEM leitura (find("{save_key}") no '
                    'loader) — a edição morre ao recarregar')

    # 2) o INVERSO: nada publicado editável FORA da tabela
    for comp, prop_id in published_editables(bridge):
        if prop_id not in TABLE.get(comp, (None, {}))[1]:
            violations.append(
                f'{comp}.{prop_id}: publicado editável SEM entrada na tabela '
                'do R-078 — liga os três troços (publish+whitelist+save/'
                'load) ou declara RUNTIME com selo')

    if violations:
        print('inspector-props: VERMELHO — há campos editáveis com o caminho '
              'de gravação partido:')
        for v in violations:
            print('  - ' + v)
        return 1
    n = sum(len(p) for _, p in TABLE.values())
    print(f'inspector-props: VERDE — {n} campos editáveis com o caminho '
          'completo (publish + whitelist + save/load; runtime com selo)')
    return 0


def whitelist_block(bridge, comp):
    """O ramo `if (comp == "X")` do setComponentPropValue."""
    start = bridge.find('if (comp == "%s")' % comp)
    if start < 0:
        return None
    nxt = re.search(r'\n    if \(comp == "', bridge[start + 10:])
    return bridge[start:start + 10 + nxt.start()] if nxt else bridge[start:]


def fill_name(comp):
    ctype = TABLE[comp][0]
    return {'MeshRenderer': 'MeshRenderer', 'Light': 'Light',
            'Camera': 'CameraComp', 'BodyComp': 'BodyComp',
            'AnimationPlayer': 'AnimationPlayer', 'Script': 'ScriptComp',
            'AudioPlayer': 'AudioPlayer',
            'ParticleEmitter': 'ParticleEmitter',
            'Environment': 'Environment', 'WindTIC': 'WindTIC',
            'AmbientEnvironment': 'AmbientEnvironment',
            'TerrenoComp': 'Terreno', 'TouchControls': 'TouchControls',
            }.get(comp, ctype)


if __name__ == '__main__':
    sys.exit(main())
