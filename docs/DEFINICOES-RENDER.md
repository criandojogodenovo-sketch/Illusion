# Definições de render do editor

A página do Hub e a do editor usam a mesma preferência da aplicação, não do
projeto. `100%` é o padrão: a cena desenha diretamente na superfície. `50%`,
`75%`, `125%`, `150%` e `200%` usam o tamanho do recorte real da viewport 3D
Compose; `1K` e `2K` pedem alturas de **1080** e **1440 px**. A largura segue
a proporção do recorte. Play, UI clássica, interface Compose, gizmos e
coordenadas de interação não mudam de resolução.

## Limites e recuperação

- A escala diferente de `100%` desenha para um único FBO GLES 3, sem MSAA,
  com renderbuffers RGBA8 e profundidade de 24 bits. O motor copia apenas a
  cor, com filtro linear, para o recorte original antes do passe de UI.
- Os renderbuffers são limitados pelas dimensões GL de renderbuffer e
  viewport e por **8 294 400 píxeis** (cerca de **63 MiB** para cor e
  profundidade, se armazenada em 32 bits; não inclui overhead do driver ou
  a superfície EGL). O limite reduz largura e altura em conjunto, salvo o
  arredondamento a píxeis inteiros.
- O caminho escalado exige uma superfície EGL de cor linear, normalizada
  sem sinal e sem MSAA. O teste de compatibilidade é feito uma vez por
  contexto; não há `glGetError` extra por frame. Se a superfície for
  incompatível ou a alocação falhar, o motor desenha diretamente e a página
  indica que o FBO não foi usado. A mesma alocação rejeitada não é pedida a
  cada frame; uma mudança de dimensões ou do contexto permite outra
  tentativa. O gestor de recursos GL invalida o alvo na perda do contexto
  ou da janela, e o alvo volta a ser alocado apenas quando necessário.

## Ler a página

No Hub não existe uma viewport ativa: o Hub guarda a escolha e não estima
dimensões ou FPS. Dentro do editor as dimensões são do último frame apresentado
no modo selecionado; o FPS é a cadência observada de `eglSwapBuffers` com
sucesso (amostras de pelo menos meio segundo, não tempo de GPU). Uma medição a
100% da mesma viewport pode servir de referência por até 30 s; não corrige
mudanças na cena, carga ou limite de atualização do ecrã. A página avisa
quando o Android reporta pouca RAM, a RAM total é até 3 GiB, ou o FPS observado
é inferior a 30.

As predefinições de qualidade ficam desativadas. Sombras da cena, anti-aliasing
selecionável e uma distância global de desenho não têm controlos de qualidade
no motor; o alcance de câmara atual é ajustado à cena. A preferência de
animação reduzida e a informação/permissão de armazenamento do Hub foram
mantidas.

Teste de raster isolado em Linux Mesa, sem implicar desempenho ou verificação
em Android/Realme C33:

```sh
c++ -std=c++17 -Iapp/src/main/cpp tests/viewport_fbo_gles.cpp -lEGL -lGLESv2 -o /tmp/viewport_fbo
EGL_PLATFORM=surfaceless /tmp/viewport_fbo
```
