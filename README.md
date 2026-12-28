# Gathering Tracker — Nexus addon (0.4.1 beta)

Addon passivo para estimar o cooldown das árvores fixas de Straits of Devastation (map ID 51, 4 árvores) e Malchor's Leap (65, 5 árvores). Não envia teclas, não lê memória não documentada, não usa API key, nem automatiza o jogo.

## Elder Wood Log e Glyph of Reaping (0.4 beta)

A captura de tela foi removida. Não é necessário Pie UI, OCR, Shift nem ensinar ícones ou números. Calibre as posições para acompanhar árvores individuais. Atualize a DLL em todos os clientes. Os timers, opções de Quickness, seleção e opção de Reaping são mantidos. O arquivo elder-wood.txt antigo é ignorado.

### Ativar a leitura dos drops

1. Instale e configure o [DRF no Nexus](https://raidcore.gg/gw2/addons/drf). O DRF acessa memória do jogo e usa um serviço externo. Antes de ativar, considere que os dados de farm passam pelo serviço. Entre em [drf.rs](https://drf.rs/) e obtenha seu token do DRF.
2. Defina a variável de ambiente `GW2_GT_DRF_TOKEN` para o processo do jogo, usando apenas o token DRF, sem prefixo Bearer. No Lutris use Configurar → Opções do sistema → Variáveis de ambiente. Não use uma chave da ArenaNet. Não compartilhe o token nem o inclua em capturas ou configurações públicas. A variável fica acessível ao launcher e ao processo. Use o token correspondente em cada cliente.
3. Reinicie o jogo e abra Gathering Tracker. Uma conexão aberta mostra "DRF: connected, waiting for data". Isso por si só não confirma a autenticação. Ao receber uma entrada positiva de Elder Wood o status muda para "DRF: received Elder Wood". O resultado da interação aceita aparece em separado. O addon não grava tokens nem mensagens em state.txt.
4. Para estimar o glifo pela quantidade, deixe **Assume Glyph of Reaping on axe** desligado. Ative se usa o glifo sempre e quer incluir todas as árvores disponíveis no raio estimado de 900 unidades (22,86 m) após um ganho de madeira.

Com DRF, o ganho de Elder Wood Log (19722) inicia a contagem diretamente, sem exigir F, Quickness, foco da janela ou tempo parado. O personagem ativo deve estar monitorado no mapa correto. A janela de agrupamento usa a chegada local, com até 3 s entre lotes, 6 s no total e deslocamento de até 5 m. O timer é atualizado a cada lote aceito. O painel mostra a quantidade, a estimativa e o motivo de descartes.

Com posições calibradas, o tracker prioriza árvores próximas e estima uma árvore por três toras, arredondando quando há pelo menos seis toras. Com calibração incompleta, a opção de estimar a rota inteira (~) é automática para 11 a 15 toras em Straits e 14 a 18 em Malchor, desde que todos os pontos cadastrados estejam no alcance. Sem pontos, esse critério usa só o mapa e a quantidade. Receber madeira de outra origem pode gerar falso positivo. O botão Clear current character/map timers corrige o registro. A quantidade sugere Reaping sem confirmar o glifo equipado. A saída do mapa não completa árvores distantes no modo DRF.

Com token configurado, uma tentativa sem ganho detectado não cria cooldown, inclusive se o serviço estiver offline. Há reconexão automática. Sem a variável, o painel mostra "Timer only" e continua disponível a heurística local por tempo e posição, sem identificação de itens. A leitura real em GW2, incluindo WinHTTP WebSocket no Wine/Proton, requer validação em jogo.

## Build / instalação

O artefato gathering-tracker do GitHub Actions contém a DLL. Para compilar o código-fonte, siga as instruções abaixo. O adaptador do Nexus usa a API 6 e Dear ImGui 1.80. É necessário compilar para Windows x64 (inclusive para GW2 rodando por Wine/Proton). No Windows com Visual Studio C++ e CMake:

```sh
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

O CMake baixa os headers públicos Nexus/Mumble, ImGui e nlohmann/json 3.12.0. Há também um workflow GitHub Actions em `.github/workflows/build.yml` para produzir a DLL como artefato. Os headers Nexus/Mumble apontam para `main`; para releases reproduzíveis, fixe commits após validar a compilação.

Copie `build/Release/gathering-tracker.dll` para `<GW2>/addons/`, abra Nexus (Ctrl+O), Addons, e carregue Gathering Tracker.

## Primeira configuração

1. Entre em cada personagem que deseja observar, pelo menos uma vez. O nome aparecerá no seletor múltiplo `Characters` (não busca a lista da conta pela Web API).
2. Marque os personagens desejados.
3. Vá às árvores fixas de cada mapa. Em `Settings / calibration`, aproxime-se de cada árvore, pare no ponto onde costuma coletá-la e clique `Record current tree position`. Faça isso uma única vez por árvore (4 em Straits e 5 em Malchor); os pontos em metros são compartilhados por todos os personagens. Se errar, desfaça a última posição. Não há coordenadas inventadas ou pré-carregadas nesta versão.
4. Configure `Quickness / fast gathering` individualmente para personagens que coletam com Quickness. `Normal gathering` começa em 2,8 s, raio em 3 m e cooldown em 60 min; são parâmetros iniciais ajustáveis, não medições exatas. Com a flag ativa, o tempo mínimo é dividido por 1,5 (~1,87 s). Ferramentas, glifos, animações e ping podem exigir ajustes. A tecla observada é F (Windows VK=70), configurável para outra tecla simples.
5. Colete normalmente. Nenhum atalho extra é necessário durante as rotas.

## Modelo de detecção

No modo sem DRF, o callback WndProc observa o pressionamento, não consome a entrada. O loop de render consulta MumbleLink e NexusLink. Uma tentativa só começa em gameplay, com personagem observado, perto de um ponto calibrado, fora de combate, sem montagem, sem mapa aberto ou campo de texto. Movimento >0,45 m, afastamento do ponto, tela inválida ou intervalo de amostragem >0,5 s cancelam a tentativa. Sem DRF, a conclusão por tempo parado é **heurística**, não confirmação de loot; NPCs, outra interação, cancelamento com outra skill e o estado real do nó podem produzir falsos positivos/negativos.

Cada personagem/mapa possui timestamps por árvore. O painel mostra o maior cooldown restante, isto é, estimativa de quando todas as árvores conhecidas estarão prontas, além de contagem de árvores conhecidas/prontas. `Unknown` indica falta de registro; `Ready` significa somente que o tempo estimado passou. `~` indica inferência pela saída do mapa/personagem. O horário persistido é Unix time, de modo que o cooldown continua offline.

- Troca de mapa/personagem: mantém os timestamps, e, se a opção de inferência estiver ativa e houver uma coleta detectada na visita, presume farm completo com base no horário da última coleta. Sem evidência de coleta, não cria cooldown novo. A inferência não consulta o estado do servidor.
- Troca apenas de instância: preserva registros; não presume respawn (mecânica ainda não validada). O instance ID faz parte do contexto volátil, não da chave de persistência.
- Loading/desconexão: cancela tentativa pendente. Suspensão acima de 30 s descarta contexto volátil, sem inferir conclusão; retorno ao mesmo contexto também limpa a evidência volátil de visita. Uma reconexão curta seguida de mudança de personagem/mapa pode ser indistinguível de uma transição normal — limitação da heurística. Descarregar addon ou fechar cliente não finaliza farm parcial; timestamps já gravados permanecem.
- Quickness: MumbleLink não tem estado de boons. Não depende de ArcDPS neste protótipo. A flag é uma aproximação por personagem, não detecção real do buff.

O arquivo `addons/gathering-tracker/state.txt` contém configurações, seleção, coordenadas e timestamps. Gravação após mudanças com arquivo temporário e substituição. A opção de limpar timers do personagem/mapa atual permite corrigir falsos positivos. A versão 0.2 sincroniza clientes concorrentes que usam o mesmo diretório, por lock de arquivo, merge de alterações locais e substituição atômica. Não execute a versão 0.1 simultaneamente com a 0.2, pois a antiga sobrescreve o estado completo.

## Testes

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Em Linux, compila e testa apenas o núcleo portável. Cobertura básica: coleta normal/Quickness, transições, persistência lógica dos registros, movimento interrompendo coleta, cooldown e desconexão. O DLL e integração com jogo/Nexus, persistência real em disco, calibragem e timings reais não foram testados.

Referências: https://raidcore.gg/gw2/guides/tools/nexus/addon-development/getting-started ; https://raidcore.gg/gw2/guides/tools/nexus/addon-development/shared-resources ; https://wiki.guildwars2.com/wiki/Node_farm ; https://wiki.guildwars2.com/wiki/Quickness


## Quick Access, alertas e multi-account (0.2)

- O ícone de árvore na barra Quick Access abre/fecha a janela; ela começa fechada. Também é possível configurar uma tecla no Nexus. Esc fecha a janela quando habilitado no Nexus.
- O tracker continua observando coletas e sincronizando os timers com a janela fechada. As rotas ficam prontas quando todos os nós têm registro e o cooldown estimado terminou; Unknown nunca é tratado como Ready.
- O badge nativo do Nexus avisa quando há rota pronta, inclusive ao iniciar com timers vencidos. O Nexus controla o reconhecimento do badge; ele pode permanecer até o clique. O painel mostra o estado atual exato da estimativa. Uma chime curta, embutida na DLL, toca ao surgir uma nova geração pronta; desative em Settings / calibration > Sound notification. Não repete a cada frame. A marca de notificação é persistida, inclusive entre sessões e clientes que compartilham o estado. Rotas antigas vencidas ainda não notificadas podem gerar um alerta na primeira abertura da 0.2.
- Todas as contas podem aparecer no mesmo seletor: a identificação é pelo nome único do personagem, não pelo Display Name da conta, pois MumbleLink não fornece esse último. Renomear/apagar e recriar um personagem exige ajuste manual dos registros. Não há envio de teclas nem necessidade de API key.
- **Instâncias simultâneas:** configure nomes MumbleLink diferentes (por exemplo, argumentos de jogo `-mumble GT_Main` e `-mumble GT_Alt`). O Nexus fornece o link correspondente à instância. Se os clientes usam a mesma pasta de addon, compartilham o estado automaticamente.
- **Instalações/prefixos Wine separados:** configure a variável de ambiente `GW2_GATHERING_TRACKER_DIR` em todos os launchers apontando para o mesmo diretório físico, acessível ao processo Windows (por exemplo, `Z:\home\usuario\gw2-gathering-tracker`). Antes de iniciar, copie o `state.txt` existente para esse diretório, se quiser preservar os registros antigos. Faça backup antes de migrar. Não use uma pasta de rede que não suporte locks de arquivo; o suporte a locks entre prefixos Wine precisa de validação prática. Não altere/apague `state.lock` enquanto os clientes estiverem abertos.
- O código não identifica automaticamente a conta nem sincroniza entre computadores; o escopo é o mesmo armazenamento local. Não foi validado dentro do jogo.

