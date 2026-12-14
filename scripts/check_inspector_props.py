#!/usr/bin/env python3
"""R-078 (docs/REGRESSOES.md) — o campo editável que não grava nunca mais falha em silêncio.

A auditoria do dono (1.2.4.3): «campo que não grava deve avisar, nunca
falhar em silêncio». O caminho de um campo do Inspector era TRIPLO e cada
troço vivia num sítio diferente — quebrar UM era perder a edição sem
aviso:

  publish  editor-bridge/EditorBridge.cpp  componentsJson: prop(...,true)
  whitelist editor-bridge/EditorBridge.cpp setComponentPropValue: prop ==
  save+load core/SceneSerializer.cpp       appendComponentJson/fillX

1.2.13 (a fase de paridade do dono): a publicação E a escrita nascem da
MESMA TABELA DE REFLEXÃO — editor-bridge/ComponentProps.cpp (o pedido:
«publica todas as props do componente pela mesma tabela que o motor
usa»). O caminho passa a ser:

  tabela   editor-bridge/ComponentProps.cpp  as entradas num()/boolean()/
           choice()/vec()/asset() com ESCRITOR (nullptr = só leitura)
  wiring   editor-bridge/EditorBridge.cpp    publishComp(list, "Comp") +
           compDescOf (a bridge PERCORRE a tabela)
  save+load core/SceneSerializer.cpp         appendComponentJson/fillX

ESTE GATE afere os TROÇOS por (componente, prop) contra a TABELA abaixo
— A TABELA É A AUDITORIA E O CONTRATO: (comp → {propId: chaveDoSave}).
As chaves divergem dos ids (lod→lodDist, max→maxP, skyColor→sky…); o
valor RUNTIME = não grava POR DESENHO (exige o selo «runtime» no
InspectorPanel — o aviso honesto na legenda, nunca silêncio). Um campo
novo editável SEM entrada na tabela = VERMELHO (o autor liga os três
troços OU declara RUNTIME com selo); uma entrada sem troço = VERMELHO.

Âmbito: os *Dialog.kt têm o R-077; as props SÓ LEITURA (ro/sem escritor)
não passam por aqui (não há edição a perder).
"""
import os
import re
import sys

ROOT = sys.argv[1] if len(sys.argv) > 1 else '.'
PROPS = os.path.join(ROOT, 'app/src/main/cpp/editor-bridge/ComponentProps.cpp')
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
                               'windp': 'windp',
                               # 1.3.1 (a linha TPS · §2 da AUDITORIA-TPS):
                               # os 11 PARÂMETROS POR CORPO do CharacterBody
                               # (as chaves do serializer — gravados SÓ
                               # quando != default, o .goni de sempre fica
                               # byte a byte)
                               'spd': 'spd', 'jmp': 'jmp', 'grav': 'grav',
                               'acc': 'acc', 'fri': 'fri', 'airc': 'airc',
                               'step': 'step', 'coy': 'coy', 'jcut': 'jcut',
                               'slope': 'slope', 'facem': 'facem'}),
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
    # props editáveis no Inspector (a contagem é SÓ LEITURA — fora
    # do âmbito por desenho)
    'NpcComp': ('NpcComp', {'spd': 'spd', 'loop': 'loop'}),
    # 1.3.4 (a linha TPS · §10 da AUDITORIA-TPS): a VIDA — o «hp agora» é
    # RUNTIME (o selo honesto da UI, como o playing da Animação; a
    # gravação é hpmax/resp/respawnbirth — só quando != default)
    'HealthComp': ('HealthComp', {
        'hp': RUNTIME,
        'hpmax': 'hpmax', 'resp': 'resp', 'respawnbirth': 'respawnbirth',
    }),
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
        # 1.2.13: as camadas 2..4 são ENTRADAS LITERAIS da tabela (o
        # snprintf "tex%u" do serializer escrece EXATAMENTE estas chaves)
        'tex2': 'tex2', 'tex3': 'tex3', 'tex4': 'tex4',
        'active': 'active',
    }),
    'TouchControls': ('TouchControls', {
        'relX': 'pos', 'relY': 'pos', 'size': 'size', 'sens': 'sens',
        'dead': 'dead',
        # 1.2.6 (B.8): o 2.º botão (acao2) — pos/tamanho (a cor fica no
        # editor clássico, como a do 1.º)
        'btn2x': 'btn2pos', 'btn2y': 'btn2pos', 'btn2size': 'btn2size',
        # 1.3.3 (a linha TPS · §3 da AUDITORIA-TPS): o CONTROLO DE OLHAR —
        # modo/zona/stick/sens (as chaves do serializer lookm/lookpos/
        # lookw/lookh/looksens — gravadas SÓ quando != default)
        'lookm': 'lookm', 'lookx': 'lookpos', 'looky': 'lookpos',
        'lookw': 'lookw', 'lookh': 'lookh', 'looks': 'looksens',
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
        # 1.2.22 (Bloco C): o payload dos widgets de valor (slider/toggle/
        # healthbar — vmin/vmax/valor; as chaves do appendUiElementJson)
        'vmin': 'vmin', 'vmax': 'vmax', 'valor': 'valor',
        # 1.3.7 (AUDITORIA-UI §4-C3) — os ESTILOS REAIS: raio/sombra/inset
        # (as chaves do appendUiElementJson de sempre; o contorno vive no
        # 'tstyle' — o uiTextStyleName ganhou o nome)
        'raio': 'raio', 'sombra': 'sombra', 'inset': 'inset',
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


def parse_reflection_table(src):
    """{(comp): [(propId, writable)]} da TABELA DE REFLEXÃO.

    As entradas nascem dos construtores (num/numMax/boolean/text/choice/
    asset/vec/ro); o BLOCO de cada componente é o array `const PropDesc
    kX[] = { … };` e o nome do componente vem do registo kAllComps
    ({"Nome", rótulo, kTabela, N, …}).
    """
    # 1) o registo: nome → identificador da tabela
    reg = {}
    for m in re.finditer(
            r'\{"([A-Za-z0-9]+)", "[^"]*", (k\w+), \d+', src):
        reg[m.group(2)] = m.group(1)
    # 2) os blocos: const PropDesc kX[] = { … };
    blocks = {}
    for m in re.finditer(
            r'const PropDesc (k\w+)\[\] = \{(.*?)\n\};', src, re.S):
        blocks[m.group(1)] = m.group(2)
    # 3) as entradas de cada bloco: o construtor + o id na 1.ª linha; a
    # entrada é EDITÁVEL quando tem ESCRITOR (o 4.º arg != nullptr — o
    # texto da entrada não contém `nullptr` na posição do escritor; as
    # entradas ro() são SÓ LEITURA por construção)
    out = {}
    for ident, body in blocks.items():
        comp = reg.get(ident)
        if comp is None:
            continue
        entries = []
        starts = [(m.start(), m.group(1), m.group(2))
                  for m in re.finditer(
                      r'\n    (ro|num|numMax|boolean|text|choice|asset|vec)\('
                      r'"([^"]+)"', body)]
        for i, (spos, ctor, prop_id) in enumerate(starts):
            span_end = starts[i + 1][0] if i + 1 < len(starts) else len(body)
            span = body[spos:span_end]
            writable = ctor != 'ro' and 'nullptr' not in span
            entries.append((prop_id, writable))
        out[comp] = entries
    return out


def main():
    if not (os.path.isfile(PROPS) and os.path.isfile(BRIDGE)
            and os.path.isfile(SER)):
        print('inspector-props: VERMELHO — ficheiros da tabela/bridge/'
              'serializer ausentes')
        return 1
    props_src = read(PROPS)
    bridge = read(BRIDGE)
    ser = read(SER)
    ui = read(UI) if os.path.isfile(UI) else ''
    refl = parse_reflection_table(props_src)
    violations = []

    # 1) os troços de CADA entrada da tabela da auditoria
    for comp, (_, props) in TABLE.items():
        entries = dict(refl.get(comp, []))
        if not entries:
            violations.append(
                f'{comp}: SEM bloco na tabela de reflexão '
                '(ComponentProps.cpp) — a auditoria aponta para nada')
            continue
        for prop_id, save_key in props.items():
            # tabela: a entrada existe e é EDITÁVEL (o ro/sem-escritador
            # não tem edição a perder)
            if prop_id not in entries:
                violations.append(
                    f'{comp}.{prop_id}: SEM entrada na tabela de reflexão '
                    '(ComponentProps.cpp) — o id não existe mais')
            elif not entries[prop_id] and save_key != RUNTIME:
                violations.append(
                    f'{comp}.{prop_id}: a entrada da tabela está SÓ LEITURA '
                    '(ro/sem escritor) mas a auditoria exige edição')
            # wiring: a bridge PERCORRE a tabela (publishComp por nome)
            if f'publishComp(list, "{comp}"' not in bridge:
                violations.append(
                    f'{comp}: a bridge NÃO publica pelo publishComp — o '
                    'wiring da tabela perdeu-se (componentsJson)')
            # save + load no serializer (o bloco da função do componente).
            if save_key == RUNTIME:
                # o selo honesto na UI (a legenda «runtime (não grava)»)
                if prop_id not in ui or 'runtime' not in ui:
                    violations.append(
                        f'{comp}.{prop_id}: RUNTIME sem o selo no '
                        'InspectorPanel (a legenda «runtime (não grava)»)')
                continue
            # 1.2.13: as camadas do terreno gravam/lêem pelo snprintf
            # "tex%u" (a chave tex2/3/4 nasce do ciclo do serializer — o
            # padrão da casa, agora com entradas LITERAIS na tabela)
            if comp == 'TerrenoComp' and prop_id in ('tex2', 'tex3', 'tex4'):
                sblock = function_block(
                    ser, 'void appendComponentJson(Json& arr, const %s*'
                    % TABLE[comp][0])
                fblock = function_block(
                    ser, 'void fill%s(' % fill_name(comp))
                ok = (sblock is not None and '"tex%u"' in sblock and
                      fblock is not None and '"tex%u"' in fblock)
                if not ok:
                    violations.append(
                        f'{comp}.{prop_id}: o ciclo dinâmico "tex%u" perdeu '
                        'um troço (save/load do serializer)')
                continue
            sblock = function_block(
                ser, 'void appendComponentJson(Json& arr, const %s*'
                % TABLE[comp][0])
            fblock = function_block(ser, 'void fill%s(' % fill_name(comp))
            if comp == 'Control':
                sblock = (sblock or '') + (
                    function_block(ser, 'void appendUiElementJson(') or '')
                fblock = (fblock or '') + (
                    function_block(ser, 'void fillUiElementJson(') or '')
            if sblock is None or ('"%s"' % save_key) not in sblock:
                violations.append(
                    f'{comp}.{prop_id}: SEM gravação (addMember "{save_key}" '
                    'no serializer) — a edição morre ao guardar')
            if fblock is None or ('"%s"' % save_key) not in fblock:
                violations.append(
                    f'{comp}.{prop_id}: SEM leitura (find("{save_key}") no '
                    'loader) — a edição morre ao recarregar')

    # 2) o INVERSO: nada EDITÁVEL na tabela de reflexão FORA da auditoria
    for comp, entries in refl.items():
        for prop_id, writable in entries:
            if writable and prop_id not in TABLE.get(comp, (None, {}))[1]:
                violations.append(
                    f'{comp}.{prop_id}: EDITÁVEL na tabela de reflexão SEM '
                    'entrada na auditoria do R-078 — liga os três troços '
                    '(tabela+wiring+save/load) ou declara RUNTIME com selo')

    if violations:
        print('inspector-props: VERMELHO — há campos editáveis com o caminho '
              'de gravação partido:')
        for v in violations:
            print('  - ' + v)
        return 1
    n = sum(len(p) for _, p in TABLE.values())
    n_refl = sum(1 for es in refl.values() for _, w in es if w)
    print(f'inspector-props: VERDE — {n} campos editáveis na auditoria · '
          f'{n_refl} escritores na tabela de reflexão · o wiring '
          'publishComp e o save/load afervelados (runtime com selo)')
    return 0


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
