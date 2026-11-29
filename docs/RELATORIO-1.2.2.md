# ILLUSION 1.2.2 RC1 — diagnóstico do primeiro layout

`versionCode 143`. O capturador no Realme C33 registou
`IllegalFormatConversionException: d != java.lang.Float` em
`OverlayDiag.viewportOrigin`, chamado por `ViewportHole.onGloballyPositioned`.
A expressão tinha duas strings ligadas por `+`; `.format(...)` ligava-se
apenas à segunda, começando por `%d` com um `Float` na primeira posição.

O log agora interpola valores tipados e arredonda coordenadas Float apenas
para a mensagem, sem alterar a geometria enviada à engine. Todas as funções
do `OverlayDiag` isolam a recolha, a conversão e a emissão. O
`OverlayHost` protege também a recolha exclusiva de diagnóstico e os posts.
Na comparação `7c15a7e..2307b43`, esta foi a única chamada adicionada a um
formatador posicional no código Java/Kotlin. O outro formato novo, no log
nativo `viewport USADO`, usa seis `double` e uma string para seis `%.0f`
e um `%s`; ficou protegido contra exceções C++.

O gate rejeita formatadores posicionais no `OverlayDiag`. O teste JVM
compila o ficheiro real e chama os oito pontos de entrada com valores
típicos e com falhas injetadas. O capturador e a cópia local da stack no
Hub continuam disponíveis. A confirmação da abertura do editor no C33
não foi realizada nesta build.
