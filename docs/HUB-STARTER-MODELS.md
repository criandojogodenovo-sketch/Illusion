# Modelos de projeto do Hub

Na criação, o Hub chama `VvProjects.launchEditor(activity, entry, model)`.
`VvActivity` encaminha o modelo no pedido SAF para o motor. O motor usa o
`SceneSerializer` normal para escrever `scenes/main.goni` antes de escrever
`project.goni`; não há um segundo formato nem um modelo guardado no manifesto.

| Modelo | Cena inicial |
| --- | --- |
| Vazio | Sem TICs, igual ao projeto vazio anterior. |
| Básico | Cubo procedural, câmara ativa e ambiente com iluminação ajustável. |
| Plataforma | Início, plataforma, jogador, moeda e porta editáveis, com câmara e ambiente. Em Play, o jogador avança automaticamente numa demonstração V.ONI inspirada no exercício da 0.12-U. |

As malhas usam as primitivas da engine; não dependem de ficheiros externos.
Em Plataforma, o Script está no TIC `Jogador`; usa os nomes `Jogador`, `Moeda`
e `Porta`. Se mudares esses nomes, atualiza as referências no Script.

O modelo só é usado na primeira criação: um manifesto existente tem
prioridade. O motor recusa gravar um modelo sobre uma cena inicial sem
manifesto, e não tenta criá-lo quando a presença do manifesto ou da cena
inicial é incerta. O fallback para o armazenamento privado nunca recebe o
modelo selecionado. A abertura/importação normal continua a usar a chamada
de dois argumentos.
