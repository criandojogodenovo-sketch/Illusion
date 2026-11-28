# SIGNING.md — a identidade de assinatura do ILLUSION (1.0.0, 2026-11-28)

> A keystore de release é o ATIVO DE LONGO PRAZO do projeto: TODAS as
> atualizações futuras têm de ser assinadas com a MESMA chave — perdê-la
> significa que os utilizadores têm de desinstalar e reinstalar em cada
> troca. Este documento é o registo da identidade ATIVA e o procedimento
> de backup. NUNCA committa a keystore nem passwords ao Git; NUNCA as
> imprima em logs, relatórios ou chats.

## §1 A identidade ATIVA (desde 1.0.0 / 2026-11-28)

| Campo | Valor |
|---|---|
| Alias | `illusion` |
| Algoritmo | RSA 4096, SHA256withRSA, PKCS12 |
| Validade | 10950 dias (30 anos) |
| DName | `CN=ILLUSION, OU=ILLUSION, O=criandojogodenovo-sketch, L=Luanda, ST=Luanda, C=AO` |
| Onde vive | Os 4 secrets do repo `Illusion` (ABAIXO) + a cópia OFFLINE do dono |
| Fingerprints | (ver §3 — extrair do APK assinado com `apksigner verify --print-certs`) |

Os secrets (os NOMES seguem o pipeline de sempre — o `release.yml` e o
`app/build.gradle` NÃO mudaram de contrato):

| Secret | Conteúdo |
|---|---|
| `VV_KEYSTORE` | a keystore `.jks` em base64 (`base64 -w0 illusion-release.jks`) |
| `VV_STORE_PW` | a password da keystore (== a da chave: PKCS12 exige iguais) |
| `VV_KEY_ALIAS` | `illusion` |
| `VV_KEY_PW` | a password da chave (== a da keystore) |

Configurados em 2026-11-28 pela API autorizada (PUT
`/repos/criandojogodenovo-sketch/Illusion/actions/secrets/<nome>` com a
caixa selada do PyNaCl sobre a public key do repo) — a listagem da API
confirma 4/4 presentes. Os VALORES não são legíveis de volta (write-only
por desenho do GitHub) — o dono precisa da CÓPIA OFFLINE de §2.

## §2 O BACKUP SEGURO (o dono faz UMA vez, HOJE)

1. **Guarde a keystore e as passwords OFFLINE** (pen USB + um cofre
   digital à escolha — gestor de passwords impresso em papel dentro de
   casa). Os ficheiros da sessão de entrega contêm:
   - `illusion-release.jks` — a keystore;
   - `CREDENCIAIS-ASSINATURA.txt` — as passwords (marcado CONFIDENCIAL).
   Guarde-os AGORA e apague as cópias de trabalho quando estiverem
   guardadas. **Sem a keystore E as passwords não há atualizações com a
   mesma assinatura — nunca.**
2. **Teste a cópia** (qualquer PC com JDK):
   `keytool -list -keystore illusion-release.jks -storetype PKCS12`
   (pede a password da keystore; deve listar o alias `illusion`).
3. **NUNCA**: committar ao Git (o `.gitignore` cobre `*.jks`), publicar
   como artifact público, enviar as passwords em texto plano, embutir
   no APK, ou guardá-las apenas nos secrets (write-only — nem o dono as
   lê de volta).

## §3 Verificar o APK (a prova de sempre)

```bash
# no CI: o job verify-entry-symbols corre ESTE passo e é VERMELHO sem ele
$ANDROID_HOME/build-tools/34.0.0/apksigner verify --print-certs app-release.apk
```

O certificado listado tem de ser o da §1 (o `CN=ILLUSION`). O
`apksigner` também confirma os esquemas (v2/v3 — o minSdk 24 dispensa o
v1; é por isto que o APK NÃO tem `META-INF/MANIFEST.MF`: não é erro, é
o default do AGP com minSdk 24 — a ETAPA 0 foi vermelha no apksigner
porque o APK estava UNSIGNED, não pela ausência do MANIFEST.MF).

## §4 A identidade ANTERIOR (G.One VV — o registo forense)

- A keystore de 2026-09-27 (cert SHA-256
  `44f39bedec9e010bd7bb0b04d62a20a959530c7469a844ca635f5c49825a7f3d`,
  `CN=G.One VV`, gerada 22:00:59 no dispatch 36353774507 do repo
  `g.oni.vv`) assinou TODOS os APKs até à ETAPA 0.
- As passwords vivem SÓ nos secrets do repo antigo (write-only) e na
  memória do dono — **não são recuperáveis por nenhum mecanismo
  autorizado** (a evidência completa no RELATORIO-1.0.0.md §4).
- Se o dono RECORDAR as passwords antigas e preferir RETOMAR essa
  identidade: o artifact `vv-release-keystore` (id 10942983459, run
  36353774507 do repo antigo) continua descarregável — basta
  reconfigurar os 4 secrets com a keystore antiga + as passwords
  (o pipeline não muda) e a assinatura volta a ser a 44f39bed….
  Os APKs 1.0.0+ atuais (chave `illusion`) NÃO atualizam por cima de
  instalações da chave antiga — desinstalar primeiro (única vez).

## §5 A rotina de release (não muda)

1. push ao `main` → o `release.yml` corre: core-tests + c33-virtual +
   build-release (decodifica `VV_KEYSTORE`, assina) +
   verify-entry-symbols (apksigner verify + símbolos + manifest);
2. o artifact `goni-vv-<versão>-release-signed` fica nos Actions
   (90 dias) — para preservar, anexar a um GitHub Release;
3. o gate release-identity (R-015) afere artifact == versionName ==
   RELATORIO — o tripé da rastreabilidade.
