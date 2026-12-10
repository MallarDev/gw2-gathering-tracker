# Gathering Tracker — Nexus addon (0.1.0 prototype)

Addon passivo para estimar o cooldown das árvores fixas de Straits of Devastation (map ID 51, 4 árvores) e Malchor's Leap (65, 5 árvores). Não envia teclas, não lê memória não documentada, não usa API key, nem automatiza o jogo.

## Build / instalação

O ZIP contém código-fonte, não DLL. O adaptador do Nexus usa a API 6 e Dear ImGui 1.80. É necessário compilar para Windows x64 (inclusive para GW2 rodando por Wine/Proton). No Windows com Visual Studio C++ e CMake:

```sh
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

O CMake baixa os headers públicos Nexus/Mumble e ImGui. Há também um workflow GitHub Actions em `.github/workflows/build.yml` para produzir a DLL como artefato. O workflow não foi executado neste ambiente. Os headers Nexus/Mumble apontam para `main`; para releases reproduzíveis, fixe commits após validar a compilação.

Copie `build/Release/gathering-tracker.dll` para `<GW2>/addons/`, abra Nexus (Ctrl+O), Addons, e carregue Gathering Tracker.

## Primeira configuração

1. Entre em cada personagem que deseja observar, pelo menos uma vez. O nome aparecerá no seletor múltiplo `Characters` (não busca a lista da conta pela Web API).
2. Marque os personagens desejados.
3. Vá às árvores fixas de cada mapa. Em `Settings / calibration`, aproxime-se de cada árvore, pare no ponto onde costuma coletá-la e clique `Record current tree position`. Faça isso uma única vez por árvore (4 em Straits e 5 em Malchor); os pontos em metros são compartilhados por todos os personagens. Se errar, desfaça a última posição. Não há coordenadas inventadas ou pré-carregadas nesta versão.
4. Configure `Quickness / fast gathering` individualmente para personagens que coletam com Quickness. `Normal gathering` começa em 2,8 s, raio em 3 m e cooldown em 60 min; são parâmetros iniciais ajustáveis, não medições exatas. Com a flag ativa, o tempo mínimo é dividido por 1,5 (~1,87 s). Ferramentas, glifos, animações e ping podem exigir ajustes. A tecla observada é F (Windows VK=70), configurável para outra tecla simples.
5. Colete normalmente. Nenhum atalho extra é necessário durante as rotas.

## Modelo de detecção

O callback WndProc observa o pressionamento, não consome a entrada. O loop de render consulta MumbleLink e NexusLink. Uma tentativa só começa em gameplay, com personagem observado, perto de um ponto calibrado, fora de combate, sem montagem, sem mapa aberto ou campo de texto. Movimento >0,45 m, afastamento do ponto, tela inválida ou intervalo de amostragem >0,5 s cancelam a tentativa. A conclusão por tempo parado é **heurística**, não confirmação de loot; NPCs, outra interação, cancelamento com outra skill e o estado real do nó podem produzir falsos positivos/negativos.

Cada personagem/mapa possui timestamps por árvore. O painel mostra o maior cooldown restante, isto é, estimativa de quando todas as árvores conhecidas estarão prontas, além de contagem de árvores conhecidas/prontas. `Unknown` indica falta de registro; `Ready` significa somente que o tempo estimado passou. `~` indica inferência pela saída do mapa/personagem. O horário persistido é Unix time, de modo que o cooldown continua offline.

- Troca de mapa/personagem: mantém os timestamps, e, se a opção de inferência estiver ativa e houver uma coleta detectada na visita, presume farm completo com base no horário da última coleta. Sem evidência de coleta, não cria cooldown novo. A inferência não consulta o estado do servidor.
- Troca apenas de instância: preserva registros; não presume respawn (mecânica ainda não validada). O instance ID faz parte do contexto volátil, não da chave de persistência.
- Loading/desconexão: cancela tentativa pendente. Suspensão acima de 30 s descarta contexto volátil, sem inferir conclusão; retorno ao mesmo contexto também limpa a evidência volátil de visita. Uma reconexão curta seguida de mudança de personagem/mapa pode ser indistinguível de uma transição normal — limitação da heurística. Descarregar addon ou fechar cliente não finaliza farm parcial; timestamps já gravados permanecem.
- Quickness: MumbleLink não tem estado de boons. Não depende de ArcDPS neste protótipo. A flag é uma aproximação por personagem, não detecção real do buff.

O arquivo `addons/gathering-tracker/state.txt` contém configurações, seleção, coordenadas e timestamps. Gravação após mudanças com arquivo temporário e substituição. A opção de limpar timers do personagem/mapa atual permite corrigir falsos positivos. Não suporta gravação concorrente de múltiplos clientes no mesmo diretório nesta versão.

## Testes

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Em Linux, compila e testa apenas o núcleo portável. Cobertura básica: coleta normal/Quickness, transições, persistência lógica dos registros, movimento interrompendo coleta, cooldown e desconexão. O DLL e integração com jogo/Nexus, persistência real em disco, calibragem e timings reais não foram testados.

Referências: https://raidcore.gg/gw2/guides/tools/nexus/addon-development/getting-started ; https://raidcore.gg/gw2/guides/tools/nexus/addon-development/shared-resources ; https://wiki.guildwars2.com/wiki/Node_farm ; https://wiki.guildwars2.com/wiki/Quickness
