# FreeBirdWall HA

Português (pt-PT) · [English](README.md)

> **Este repositório (`freebirdwall-ha`) é um fork do [FreeBirdWall](https://github.com/MrSco/freebirdwall), de [MrSco](https://github.com/MrSco)** — firmware gratuito para o painel LED FlightWall mini. Todo o mérito pelo firmware original, pelo instalador, pelo painel de controlo, pelos jogos, pela meteorologia, pelas estatísticas e pelo mecanismo de OTA assinado vai para o MrSco e para os contribuidores do FreeBirdWall; este fork acrescenta, por cima, a camada Home Assistant / YouTube, uma rotação de céu calmo configurável, uma consola de jogos retro completa, trabalho de interface da parede e de memória, e o seu próprio instalador e identidade de atualização. A implementação das alterações do fork é partilhada por Carlos Correia, Neo e Jarvis. O projeto original está em <https://github.com/MrSco/freebirdwall> (site: <https://mrsco.github.io/freebirdwall/>) e continua sob licença MIT, tal como este fork (ver `LICENSE`).

## O que este fork acrescenta

- **Quadros do Home Assistant** no painel — **Energia**, **Jardim** e **Máquinas** (12 posições de entidades cada), alimentados por consultas periódicas ao Home Assistant, a alternar entre voos, com relógio no topo, data em mês e dia e custos como `0.00 €`. Ver [`runtime/firmware/HA.md`](runtime/firmware/HA.md).
- **Um quadro com o contador de subscritores do YouTube**, a partir da YouTube Data API.
- **O painel como dispositivo do Home Assistant** — descoberta MQTT (desligada até ser configurado um broker no painel de controlo): brilho, tempo de permanência, caixas de verificação/mensagem de céu calmo, interruptores dos quadros incluindo o **interruptor do Rickroll** e atualização automática a partir do HA, além de sensores de ecrã/voo mais próximo/jogo/firmware. Os conteúdos dos quadros ficam no painel de controlo do painel. Ver [`runtime/firmware/HA.md`](runtime/firmware/HA.md).
- **Separadores dedicados ao Home Assistant e ao YouTube** no menu do painel de controlo HTTP (ao lado de Ecrã, Relógio, Voos, …) para configurar o URL/token do HA, as entidades dos quadros e o canal/chave do YouTube.
- **Rotação «quando o céu está calmo» configurável** — quadros HA, YouTube, chuva Matrix, relógio, meteorologia, mensagem editável, pontos e Rickroll, cada grupo ligável a partir do painel de controlo e do Home Assistant, sem nenhum grupo forçado.
- **Uma consola de jogos retro completa** sobre os jogos originais: Pac-Man, Space Invaders, Frogger, Asteroids, Bomberman, Sokoban, 2048, Centipede, Minesweeper, Boulder Dash, Missile Command e Galaga, mais revisões a Tetris, Snake, Pong e Prince of Persia — 18 jogos no total com os originais Breakout e Lode Runner — com controlos no telemóvel por cima do jogo.
- **Interface da parede** — 12 posições de entidades por quadro HA, atualização Wi-Fi a partir da própria parede e build-id visível, para a versão instalada nunca ser um palpite.
- **Otimizações de memória e correções MQTT/Estatísticas**, sobre as correções de auditoria abaixo, para a consola, os quadros HA e as estatísticas caberem no heap do painel.
- **O seu próprio instalador** em <https://mafarricos.github.io/freebirdwall-ha/install/> — instala o firmware **deste fork** (atualmente `2026.12.29-1449·a274971`), não o original. A mesma página está em `docs/freebirdwall-installer.html` neste repositório, para guardar e usar sem ligação.
- **As suas próprias atualizações OTA assinadas**, servidas a partir de <https://mafarricos.github.io/freebirdwall-ha/firmware/latest.json> (GitHub Pages, `main`/`docs`), assinadas com a chave deste fork — **não** recebe atualizações do projeto original e `auto_update` está desligado por predefinição. Ver [`runtime/firmware/UPDATES.md`](runtime/firmware/UPDATES.md) («OTA próprio deste fork»).
- **Correções de auditoria (2026-12-26):** tamanhos de resposta do HA/YouTube limitados em vez de um buffer fixo de 16 KiB, proteção de profundidade JSON antes da análise, higienização da configuração em NVS, prazos totais de pedido com espera progressiva, deteção de dados desatualizados por quadro e formatação de números que trata `nan`/`inf` como indisponível.
- **CI no GitHub Actions** (`.github/workflows/ci.yml`): o teste no anfitrião do formato HA, verificações de compilação Python e sintaxe JS do painel de controlo, mais uma compilação completa do firmware *keepable* com ESP-IDF v4.4.7 em cada pull request e em cada push para `main`.

Estado: validado num painel real — instalado pela primeira vez a 2026-12-26 e atualizado pelo OTA assinado deste fork (com a atualização automática ligada nesse painel) para `2026.12.29-1449·a274971` a 2026-12-29. Os valores predefinidos das entidades em `main/ha_config.cpp` são os de uma casa, não uma predefinição de produto; configure os seus quadros no painel de controlo. Instale com o instalador deste fork acima; a partir daí, o OTA assinado assume o processo.

A documentação abaixo começou como a documentação original do FreeBirdWall e mantém-se onde ainda se aplica; as ligações de instalação e atualização apontam para este fork, e as ligações ao projeto original ficam só para crédito e referência.

---

<img src="docs/images/wall.jpg" alt="Um FlightWall mini a mostrar um voo da JetBlue de Fort Lauderdale para Raleigh-Durham" width="640">

[Site](https://mafarricos.github.io/freebirdwall-ha/) · [Instalar](#instalar) · [Painel de controlo](#utilizar-o-painel-de-controlo) · [Meteorologia e o seu cartão de voo](#meteorologia-e-o-seu-cartão-de-voo) · [Estatísticas](#análises-e-estatísticas) · [Jogos](#jogar-no-painel) · [Cópia de segurança das estatísticas](#fazer-cópia-de-segurança-das-suas-estatísticas-opcional) · [Voltar atrás](#voltar-atrás) · [Resolução de problemas](#se-algo-correr-mal)

**FreeBirdWall** é firmware gratuito para o **FlightWall mini**, o painel LED que mostra os aviões que voam por cima da sua casa. Mantém tudo o que o painel já faz, não precisa de subscrição e acrescenta:

- **Um painel de controlo no seu telemóvel.** Altere todas as definições a partir de qualquer telemóvel ou computador na sua rede Wi-Fi, com uma **pré-visualização em direto** do painel à medida que avança, e as áreas que ele vigia **num mapa**.
- **Barras de progresso.** Cada voo pode mostrar o quão avançado está entre os seus aeroportos, ao longo da parte inferior do painel.
- **Jogos no painel.** Jogue [Pong, Breakout, Tetris, Snake, Prince of Persia e Lode Runner](#jogar-no-painel) nos LED, com o telemóvel como comando. Dois telemóveis podem jogar Pong um contra o outro.
- **Dados de voo gratuitos.** Escolha os serviços da comunidade ([adsb.fi](https://adsb.fi) e [adsbdb](https://www.adsbdb.com)) em vez do serviço FlightWall, se preferir.
- **As suas viagens no painel (Sincronização).** Adicione os seus voos ou importe um ficheiro de calendário, e o painel mostra a viagem e acompanha o avião enquanto ele estiver no ar.
- **Voos acompanhados**, com horas reais quando adiciona uma chave do FlightAware.
- **Análises e Estatísticas** dos aviões que o seu painel viu, calculadas no próprio painel — um mapa de calor das rotas de voo em todas as suas áreas de vigilância, principais aeroportos de partida e de chegada, tipos de aeronave mais comuns, repartição por companhias aéreas, distintivos de aeronaves raras, um mapa em direto para **Explorar qualquer lugar**, **Cartões para partilhar** que nunca mostram onde vive e cópias de segurança automáticas opcionais para um computador ou NAS na sua rede Wi-Fi — além de **relógios extra** e dos **seus próprios nomes de aeroportos**.
- **Nomes que cabem.** Os nomes longos de companhias aéreas e de aeroportos são abreviados e, se ainda forem demasiado longos, deslocam-se.
- **Meteorologia no painel.** [Meteorologia](#meteorologia-e-o-seu-cartão-de-voo) METAR em direto quando não há aviões por cima (Simples, Resumo ou METAR em bruto), da estação mais próxima de si ou de uma que escolha, nas suas unidades, também com os dados de voo gratuitos. Também pode ter a sua vez **entre voos**, tal como o relógio.
- **Um cartão de voo à sua medida.** Toque numa linha da pré-visualização em direto e [escolha o que ela mostra](#meteorologia-e-o-seu-cartão-de-voo); níveis de voo, números curtos, o número do voo em vez do indicativo, até 30 segundos em cada voo.
- **Silhuetas de aeronaves e logótipos atuais.** Um desenho da aeronave quando não há logótipo da companhia aérea (pelo tipo exato, quando o painel tem as imagens), e o painel mantém os logótipos e os ícones do fabricante atualizados a partir das suas próprias atualizações assinadas.

Pode voltar ao firmware original a qualquer momento: ele fica no painel, ao lado do FreeBirdWall.

---

## O que precisa

- Um FlightWall mini **já configurado com a aplicação FlightWall** (para conhecer a sua rede Wi-Fi).
- Um computador com **Google Chrome** ou **Microsoft Edge** (Windows, Mac, Linux ou ChromeOS).
- Um **cabo de dados USB-C**. Alguns cabos só carregam; se o computador não conseguir ver o painel, experimente outro cabo.
- Uma pequena chave de fendas para abrir a parte de trás do painel.
- Cerca de 15 minutos.

## Instalar

### 1. Abrir o instalador

Abra **[https://mafarricos.github.io/freebirdwall-ha/install/](https://mafarricos.github.io/freebirdwall-ha/install/)** — o instalador deste fork, atualmente com o firmware `2026.12.29-1449·a274971` no Chrome ou no Edge, num computador. Não é preciso instalar nada e nada é enviado para lado nenhum: o instalador corre na página e fala com o painel através do cabo USB. (Sem ligação? Guarde essa página, ou `docs/freebirdwall-installer.html` deste repositório, e abra antes o ficheiro.)

### 2. Ligar o painel ao computador

Deixe o painel ligado à corrente. Abra a tampa traseira: a pequena placa controladora azul está onde começa o cabo plano. Ligue o cabo USB-C à sua porta USB-C e depois ao computador.

<img src="docs/images/usb-port.jpg" alt="A placa controladora dentro do painel, com a porta USB-C e o botão BOOT assinalados" width="520">

### 3. Executar o instalador

Siga os passos do instalador.

1. **Ligar.** Clique em **Ligar** e escolha o painel na lista. No Windows chama-se *USB Serial Device (COM…)*; noutros sistemas pode ser *USB JTAG/serial debug unit*. O painel apaga-se enquanto o instalador trabalha; é normal.
2. **Verificar a placa.** O instalador lê o chip, a sua memória e as suas definições e só continua se for exatamente a placa para a qual este firmware foi feito. Se algo for diferente, para antes de alterar o que quer que seja, para que o firmware nunca chegue a hardware que pudesse danificar.

   <img src="docs/images/installer-check.jpg" alt="Todas as verificações da placa aprovadas" width="520">

3. **Guardar uma cópia de segurança.** Uma cópia completa do painel (8 MB) é guardada no seu computador e verificada; demora alguns minutos. Guarde-a num local seguro. É a cópia deste painel em concreto, incluindo a palavra-passe do Wi-Fi, por isso não a partilhe. Quando atualizar mais tarde e ainda tiver esta cópia de segurança, **Ignorar a cópia de segurança** poupa a espera (pergunta duas vezes).
4. **Instalar.** O novo firmware é escrito *ao lado* do original, relido para garantir que está correto e só depois definido para arrancar. O seu Wi-Fi e as suas definições mantêm-se.
5. **Primeiro arranque.** O painel reinicia com o novo firmware. O instalador observa-o a verificar a placa, a juntar-se à sua rede Wi-Fi e a comunicar o seu endereço.

   <img src="docs/images/installer-done.jpg" alt="Instalado, com o endereço do painel de controlo" width="520">

   No painel, o FreeBirdWall cumprimenta enquanto se junta à sua rede Wi-Fi:

   <img src="docs/images/wall-starting.png" alt="O painel a arrancar: o pássaro e o nome FreeBirdWall, e A ligar..." width="420">

Desligue o cabo USB e feche a parte de trás. Não voltará a precisar do cabo no uso do dia a dia.

### 4. Abrir o seu painel de controlo

Durante o primeiro minuto no Wi-Fi, o painel mostra um código QR com o seu endereço. Leia-o com a câmara do telemóvel ou escreva o endereço num navegador na mesma rede Wi-Fi.

<img src="docs/images/wall-dashboard-address.png" alt="O painel a mostrar um código QR e o seu endereço" width="420">

Prima **Mostrar um código no painel** e depois escreva os seis dígitos que o painel mostra. Esse telemóvel ou computador fica com a sessão iniciada. Pode iniciar sessão desta forma em até quatro navegadores.

<img src="docs/images/dashboard-sign-in.jpg" alt="O cartão de início de sessão do painel de controlo" width="260"> <img src="docs/images/wall-sign-in-code.png" alt="O painel a mostrar um código de seis dígitos" width="420">

**Dica:** marque o painel de controlo como favorito ou adicione-o ao ecrã principal.

---

## Utilizar o painel de controlo

| | |
|---|---|
| <img src="docs/images/dashboard-display.jpg" alt="Definições do ecrã, com a pré-visualização em direto do painel" width="260"> | **Ecrã:** uma pré-visualização em direto do painel, o que cada voo mostra, brilho e horas de suspensão, e a velocidade a que os nomes longos se deslocam. **Relógio:** fusos horários, 12 ou 24 horas e até duas cidades extra. **Aeroportos:** mude o nome dos aeroportos para a forma como os diz («Kennedy» em vez de «John F Kennedy Intl»). |
| <img src="docs/images/dashboard-flights.jpg" alt="As áreas que o painel vigia, num mapa" width="260"> | **Voos:** de onde vêm os dados de voo (o serviço FlightWall ou os serviços gratuitos da comunidade), as áreas que o painel vigia (num mapa), que aeronaves mostrar e **voos acompanhados**: voos seguidos onde quer que estejam. |
| <img src="docs/images/dashboard-sync.jpg" alt="Sincronização" width="260"> | **Sincronização:** as suas próprias viagens. Adicione um voo ou importe um ficheiro de calendário (`.ics`) de uma aplicação de tripulação ou de calendário. O painel faz a contagem decrescente para a partida, acompanha o avião no ar, mostra o que se segue e pode mostrar uma mensagem para casa. |
| <img src="docs/images/dashboard-stats.jpg" alt="Estatísticas" width="260"> | **Estatísticas:** mapa de calor das rotas de voo nas suas áreas de vigilância, vistas Hoje / Esta semana / Últimos 30 dias, principais aeroportos, tipos de aeronave, companhias aéreas, distintivos de aeronaves raras, explorador em direto do espaço aéreo mundial e [cópia de segurança opcional](#fazer-cópia-de-segurança-das-suas-estatísticas-opcional). **Jogos:** ver [abaixo](#jogar-no-painel). **Dispositivo:** se o painel segue as alterações que faz na aplicação FlightWall e as suas mensagens de estado recentes. |

**Veja antes de guardar.** Ecrã, Relógio e Aeroportos abrem com uma imagem em direto do painel, desenhada pelo próprio código do painel: altere a disposição, o título, as unidades ou o nome de um aeroporto e a imagem muda de imediato, com os voos do seu painel (ou voos de exemplo, quando não há nenhum por perto).

**Barras de progresso.** Ative **Barra de progresso** em Ecrã e cada voo mostra o quão avançado está entre os seus aeroportos, tal como fazem os voos acompanhados.

<img src="docs/images/wall-progress.jpg" alt="Um voo da Delta de Atlanta para Kennedy com uma barra de progresso cheia a cerca de dois terços ao longo da parte inferior" width="480">

**Áreas num mapa.** As suas áreas aparecem como círculos num mapa. Pesquise um lugar ou toque no mapa para colocar aí uma área, arraste o seu marcador para a mover e defina o seu tamanho com o cursor deslizante. Acabou-se escrever coordenadas (ainda pode, em **Coordenadas**).

As alterações acumulam-se numa barra na parte inferior; prima **Guardar** e chegam ao painel num segundo.

**A aplicação FlightWall continua a funcionar.** As definições que altera na aplicação também chegam ao painel, uma definição de cada vez, por isso tudo o que tiver alterado apenas no painel de controlo mantém-se. Pode desligar isto em **Dispositivo**.

---

## Meteorologia e o seu cartão de voo

### Meteorologia quando o céu está calmo

Em **Ecrã › Quando o céu está calmo**, escolha **Meteorologia**. O painel mostra então a meteorologia aeroportuária em direto sempre que não houver voos por perto, numa de três disposições:

| Simples | Resumo | METAR em bruto |
| :---: | :---: | :---: |
| <img src="docs/images/wall-weather-simple.jpg" alt="Meteorologia simples: uma nuvem, a hora, 46°F, Nova Iorque JFK, MVFR" width="280"> | <img src="docs/images/wall-weather-summary.jpg" alt="Meteorologia resumida: vento de 310° a 12 kt, visibilidade de 6 SM, teto de 1 800 ft, 46°F" width="280"> | <img src="docs/images/wall-weather-metar.jpg" alt="O METAR em bruto de KJFK" width="280"> |
| Uma temperatura grande e uma imagem do céu | Vento, visibilidade, teto e temperatura | O relatório tal como os pilotos o leem, uma página a cada 4 segundos |

<img src="docs/images/dashboard-weather.jpg" alt="O cartão Meteorologia: disposição, estação e unidades" width="260">

- **Estação.** O painel encontra o aeroporto que emite relatórios mais próximo da sua primeira área. Para usar outro, escreva o seu código ICAO (por exemplo, `KBOS`).
- **Unidades.** Temperatura em °C ou °F, vento em nós, mph, km/h ou m/s, visibilidade em milhas ou quilómetros, teto em pés ou metros.
- **A categoria de voo** (VFR, MVFR, IFR, LIFR) aparece na sua cor habitual. Um relatório com mais de 90 minutos mostra a sua idade.
- **Entre voos.** Ative **Meteorologia entre voos** (e **Relógio entre voos**) e eles têm a sua vez depois de cada passagem pelos voos, pelo menos a cada 20 segundos, para que um céu movimentado também os mostre.
- **De onde vem.** O serviço FlightWall envia a meteorologia quando o utiliza. Com os dados de voo gratuitos, o painel lê-a de [aviationweather.gov](https://aviationweather.gov) a cada 10 minutos. Não serve para navegação nem para planeamento de voo.

### Escolher o que cada linha mostra

<img src="docs/images/dashboard-lines.jpg" alt="A pré-visualização com a terceira linha contornada e as opções para ela listadas abaixo" width="260"> <img src="docs/images/wall-lines.jpg" alt="Um cartão Técnico para o voo NZ7 da Air NZ: o destino na terceira linha, FL350 e o número do voo abaixo" width="420">

Toque numa linha da pré-visualização em direto e escolha o que lá fica: companhia aérea, indicativo, matrícula, tipo de aeronave, origem, destino, rota, altitude, velocidade, rumo, ritmo de subida ou nada. A pré-visualização muda de imediato. As mesmas opções estão em **Personalizar linhas**, para cada uma das três disposições (**Logótipo**, **Sem logótipo** e **Técnico**).

Em **Cartão de voo** e **Unidades** também pode mostrar o **número do voo** em vez do indicativo (`NZ7`, não `ANZ7`, quando os dados de voo o têm), altitudes como **níveis de voo** (`FL350`), estilos de números mais curtos, o rumo como ponto cardeal ou em graus, e manter cada voo visível até 30 segundos.

---

## Análises e Estatísticas

Abra o separador **Estatísticas** para ver tudo o que o seu painel vigiou — completamente gratuito, calculado no próprio painel, sem conta na nuvem nem subscrição.

| Mapa de calor das rotas de voo | Tráfego e aeronaves raras | Principais aeroportos, aeronaves e companhias aéreas |
| :---: | :---: | :---: |
| <img src="docs/images/dashboard-stats.jpg" alt="Visão geral das Estatísticas a mostrar um mapa de calor brilhante das rotas de voo sobre JFK e LaGuardia" width="240"> | <img src="docs/images/dashboard-stats-rare.jpg" alt="Indicadores de tráfego, distintivos de aeronaves raras incluindo Beluga, A380 e 747-8, e gráfico das últimas 48 horas" width="240"> | <img src="docs/images/dashboard-stats-airports.jpg" alt="Principais aeroportos de chegada com distâncias e barras de quota" width="240"> |

- **Mapa de calor das rotas de voo.** Cada posição de aeronave em direto pinta corredores brilhantes em todas as suas áreas de vigilância, num mapa escuro (alterne entre **Todas as áreas** ou amplie qualquer área individual).
- **Hoje, Esta semana e Últimos 30 dias.** Alterne períodos com um toque em **Visão geral**, **Aeroportos** (partidas e chegadas), **Aeronaves** (tipos mais comuns) e **Companhias aéreas**.
- **Distintivos de aeronaves raras.** Deteta automaticamente aeronaves **Únicas**, **Muito raras** e **Notáveis**, comparando com uma tabela incorporada de raridade da frota mundial.
- **Explorar qualquer lugar do mundo.** Toque em **Alterar** na barra de áreas para pesquisar qualquer cidade ou aeroporto no mundo e ver o tráfego em direto e os rastos dos voos em qualquer ponto da Terra. **Adicionar ao painel** torna o lugar uma das suas áreas de vigilância.
- **Alterar as suas áreas sem sair das Estatísticas.** O mesmo botão **Alterar** alterna entre as suas áreas e redimensiona-as.
- **Comparado com antes.** Hoje mostra o quão movimentado está em relação a ontem, e Esta semana em relação à semana anterior. A comparação só aparece quando o painel vigiou tempo suficiente em ambos os períodos para ser justa.
- **Cartões para partilhar.** Cada cartão tem um botão **Partilhar** que cria uma imagem para enviar ou guardar. As imagens nunca imprimem o nome da sua área nem um mapa dela: o mapa de calor é desenhado numa grelha simples.

| Explorar qualquer lugar | Cartões para partilhar |
| :---: | :---: |
| <img src="docs/images/dashboard-explore.jpg" alt="Estatísticas a explorar o Aeroporto de Heathrow: seis aeronaves em direto e os seus rastos, com um botão Adicionar ao painel" width="240"> | <img src="docs/images/stats-share-map.jpg" alt="Um cartão para partilhar Rotas de voo: corredores brilhantes numa grelha simples, sem nomes de lugares" width="280"><br><img src="docs/images/stats-share-traffic.jpg" alt="Um cartão para partilhar Resumo de tráfego: 94 voos, 10% menos do que ontem" width="280"> |

---

## Jogar no painel

<a href="https://mafarricos.github.io/freebirdwall-ha/videos/freebirdwall-demo.mp4"><img src="docs/images/games-breakout.gif" alt="Breakout no painel, jogado arrastando um dedo num telemóvel" width="480"></a>

*[Veja a demonstração completa (38 s)](https://mafarricos.github.io/freebirdwall-ha/videos/freebirdwall-demo.mp4): um voo, depois Breakout e Pong.*

O painel também é uma pequena sala de jogos. O telemóvel é o comando: arraste para cima e para baixo no Pong, para a esquerda e para a direita no Breakout, ou toque nos botões grandes no Tetris, Snake, Prince of Persia e Lode Runner.

- **Pong.** Dois telemóveis jogam um contra o outro, ou um telemóvel joga contra o computador (que pode ser vencido). O primeiro a chegar aos 11 ganha. Um segundo telemóvel pode juntar-se a um jogo já a decorrer — **Pong · 2.º jogador junta-se**, no painel de controlo — e ficar com a raquete da direita sem reiniciar o jogo.
- **Breakout.** Regras de arcade: três vidas, uma bola que acelera, uma raquete que encolhe quando chega ao topo e uma parede nova e mais rápida de cada vez que limpa uma.
- **Tetris.** O poço de 10×20 virado de lado para encher o painel (incline a cabeça para a esquerda): as peças caem para a direita, com a peça seguinte, a pontuação, as linhas e o nível à direita. Peça fantasma, atraso de bloqueio, queda suave e queda rápida.
- **Snake.** Coma maçãs, cresça e não bata nas paredes nem em si próprio; acelera à medida que pontua.
- **Prince of Persia.** Corra, salte, trepe e lute por quatro salas de masmorra até ao portão, contra o relógio.
- **Lode Runner.** Trepe escadas, pendure-se em cordas e cave buracos nos pisos de tijolo para prender os guardas; apanhe todas as barras de ouro e depois trepe a escada de fuga que aparece. Cinco níveis.

**Para jogar,** prima um botão **Jogar** no separador Jogos do painel de controlo. Para convidados, prima **Mostrar o QR no painel** ou ative **«Ler para jogar» entre ecrãs**: qualquer pessoa na sua rede Wi-Fi pode ler o código e juntar-se, sem precisar de iniciar sessão. A página do jogo só chega ao jogo, nunca às suas definições. Adicione-a ao ecrã principal para voltar a jogar com um só toque.

Os telemóveis que vibram tremem quando a pontuação muda. Quando ninguém joga há um minuto, o painel volta a mostrar voos.

---

## Fazer cópia de segurança das suas estatísticas (opcional)

Para evitar o desgaste da memória flash do painel, as suas estatísticas e o mapa de calor vivem na RAM enquanto o painel está a funcionar. Se quiser que o histórico de 30 dias e o mapa de calor sobrevivam a falhas de energia, reinícios e atualizações de firmware, escolha qualquer uma das opções:

| Opção | Como funciona | Ideal para |
|---|---|---|
| **Transferência manual** | Abra **Estatísticas → Persistência e cópia de segurança** e toque em **Transferir cópia de segurança** / **Restaurar cópia de segurança** (ficheiro `.fwan`). | Cópias de segurança ocasionais rápidas — sem configuração necessária. |
| **Cópia de segurança automática em LAN / NAS** | Execute o pequeno script sem dependências [`desk/stats_server.py`](desk/stats_server.py) num PC, Raspberry Pi ou NAS na sua rede Wi-Fi. O painel guarda automaticamente a cada 15 minutos e restaura automaticamente ao reiniciar. | Persistência sem intervenção entre reinícios e atualizações. |

> [!NOTE]
> **Porquê um servidor HTTP em vez de um caminho de pasta `\\NAS\share`?** O ESP32-S3 do painel tem apenas cerca de 35 KiB de RAM livre, o que não chega para um cliente de partilha de ficheiros SMB do Windows. HTTP simples (`GET`/`PUT /checkpoint`) usa quase nenhuma RAM e [`desk/stats_server.py`](desk/stats_server.py) usa apenas a biblioteca padrão do Python 3 (zero pacotes para instalar).

<details>
<summary><strong>Configuração num PC Windows / NAS Windows (arranca invisivelmente no arranque)</strong></summary>

1. Copie [`desk/stats_server.py`](desk/stats_server.py) para o seu PC Windows ou NAS (por exemplo, `C:\FreeBirdWall\stats_server.py`). Instale o Python 3, se necessário (`winget install Python.Python.3.12`).
2. Teste-o no PowerShell, apontando `--dir` para qualquer pasta local ou partilhada:
   ```powershell
   py C:\FreeBirdWall\stats_server.py --port 8090 --dir "D:\YourShare\freebirdwall-stats"
   ```
   *(Se o executar noutro PC Windows sempre ligado, `--dir` também pode apontar diretamente para uma partilha de rede UNC como `"\\NAS\share\freebirdwall-stats"`.)*
3. Permita a porta `8090` na sua rede privada (execute uma vez num **PowerShell de administrador**):
   ```powershell
   New-NetFirewallRule -DisplayName "FreeBirdWall Stats Backup" -Direction Inbound -Protocol TCP -LocalPort 8090 -Profile Private -Action Allow
   ```
4. Arranque automático e invisível quando o Windows arranca (execute uma vez num **PowerShell de administrador** — corre em segundo plano, sem janela de terminal, mesmo antes de alguém iniciar sessão):
   ```powershell
   $pyw = (Get-Command pythonw.exe).Source
   $action = New-ScheduledTaskAction -Execute $pyw -Argument 'C:\FreeBirdWall\stats_server.py --port 8090 --dir "D:\YourShare\freebirdwall-stats"'
   $trigger = New-ScheduledTaskTrigger -AtStartup
   $settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -RestartCount 3 -RestartInterval (New-TimeSpan -Minutes 1) -ExecutionTimeLimit ([TimeSpan]::Zero)
   Register-ScheduledTask -TaskName "FreeBirdWallStatsBackup" -Action $action -Trigger $trigger -Settings $settings -User "SYSTEM" -RunLevel Highest -Force
   Start-ScheduledTask -TaskName "FreeBirdWallStatsBackup"
   ```

</details>

<details>
<summary><strong>Configuração com Docker (Synology, Unraid, TrueNAS, QNAP, Linux)</strong></summary>

Copie [`desk/stats_server.py`](desk/stats_server.py) para uma pasta no seu NAS (por exemplo, `/path/on/nas/freebirdwall`) e execute:

```bash
docker run -d --name freebirdwall-stats --restart unless-stopped \
  -p 8090:8090 \
  -v /path/on/nas/freebirdwall:/data \
  python:3-alpine \
  python /data/stats_server.py --port 8090 --dir /data
```

</details>

<details>
<summary><strong>Configuração em Linux / Mac / Raspberry Pi (Python 3 diretamente)</strong></summary>

```bash
python3 desk/stats_server.py --port 8090 --dir ./freebirdwall-stats
```

</details>

**Ligar o seu painel (3 passos):**
1. Abra `http://<server-ip>:8090/health` num navegador — deverá ver `{"ok": true, ...}`.
2. No painel de controlo do painel, vá a **Estatísticas → Persistência e cópia de segurança**, introduza `http://<server-ip>:8090` e prima **Guardar**.
3. Prima **Fazer cópia de segurança agora** e confirme que `checkpoint.fwan` aparece na sua pasta de cópias de segurança.

---

## Atualizações

**Os painéis atualizam-se sozinhos.** A partir do firmware de 12 de dezembro de 2026, o painel verifica o site do projeto a cada poucas horas e instala novas versões por si só; só aceita firmware assinado pelo projeto, mantém as suas definições e volta sozinho à versão anterior se uma nova não arrancar devidamente. O cartão **Dispositivo › Firmware** do painel de controlo mostra a versão, tem **Verificar agora** e **Instalar atualização**, e um interruptor para desligar as atualizações automáticas. Uma atualização por Wi-Fi substitui o firmware original guardado no painel; a sua cópia de segurança repõe-no (abaixo).

**Painéis mais antigos, ou por USB.** Ligue o cabo USB e abra novamente o instalador; ele tem sempre a versão mais recente. Ele percebe que o painel já corre o FreeBirdWall, mantém as suas definições e sessões iniciadas, e atualiza-o. O firmware original fica no painel durante uma atualização por USB.

Instalou com um instalador anterior a 28 de outubro de 2026? Esses substituíam o firmware original com a primeira atualização. O instalador diz-lhe quando isso aconteceu; a sua cópia de segurança repõe-no (abaixo).

## Voltar atrás

Ligue o cabo USB, abra o instalador e clique em **Ligar**. Em **Voltar atrás**, pode:

- **Arrancar novamente o firmware do fabricante.** O firmware original fica no painel depois de uma instalação e depois das atualizações, por isso isto só muda qual deles arranca. As definições do seu painel de controlo ficam no painel, para o caso de voltar.
- **Restaurar uma cópia de segurança.** Repõe o seu ficheiro de cópia de segurança, para que o painel fique exatamente como estava quando o guardou. Guarde a cópia de segurança da sua primeira instalação: é a única cópia do seu painel tal como veio.

---

## Se algo correr mal

**O navegador não lista o painel.** Use outro cabo USB-C (muitos só carregam) e ligue-o diretamente ao computador, não através de um hub. Use o Chrome ou o Edge num computador; telemóveis e o Safari ou o Firefox não conseguem fazer isto. No Windows, não é preciso nenhum controlador.

**A ligação falha.** Desligue o cabo USB e volte a ligá-lo, depois tente outra vez. Se continuar a falhar, mantenha premido o botão **BOOT** (S1, ver a fotografia acima) enquanto liga o cabo, depois tente outra vez.

**A verificação da placa falha.** Pare aqui. O instalador não alterou nada e o painel continua a funcionar como antes. O seu painel tem hardware diferente daquele para o qual este firmware foi escrito (o fabricante pode mudar peças entre lotes) e instalá-lo mesmo assim poderia danificá-lo. Abra uma issue com uma fotografia da lista de verificações.

**O painel está apagado ou está sempre a reiniciar depois da instalação.** Se o firmware falhar três vezes seguidas, arranca num modo seguro só com Wi-Fi. Ligue o USB, abra o instalador e use **Arrancar novamente o firmware do fabricante** ou **Restaurar uma cópia de segurança**.

**Dar o painel, ou mudá-lo para outra rede Wi-Fi.** No separador **Dispositivo** do painel de controlo, use **Dar este painel** → **Reposição de fábrica** e escreva `RESET`. O painel apaga o seu Wi-Fi, definições, área de casa, sessões iniciadas e estatísticas, mantém o FreeBirdWall instalado e reinicia a mostrar o seu código QR de configuração. O novo dono lê-o com o telemóvel, escolhe a sua rede Wi-Fi na página que abre e o painel reinicia para essa rede. Um painel que não encontra a rede Wi-Fi guardada (uma casa nova, um router novo) mostra o mesmo código QR por si só, sem reposição; a sua rede antiga fica guardada ao lado da nova. Antes de o dar, remova também o painel da sua conta da aplicação FlightWall, se lá estiver: a reposição não pode alterar isso.

**Não consigo encontrar o endereço do painel de controlo.**
- O código QR aparece durante um minuto depois de o painel se juntar ao Wi-Fi, enquanto nenhum navegador tiver sessão iniciada. Desligue a alimentação do painel durante alguns segundos para o ver outra vez.
- A lista de dispositivos ligados do seu router também mostra o painel.
- Os telemóveis numa rede Wi-Fi de *convidados* normalmente não conseguem chegar aos dispositivos da rede principal.

---

## Bom saber

- **Não é oficial.** O FreeBirdWall não é feito pelos fabricantes do FlightWall nem está ligado a eles. FlightWall é o nome deles; é usado aqui apenas para dizer em que hardware isto corre.
- **Os seus dados ficam em casa.** O painel de controlo corre no próprio painel, na sua rede Wi-Fi. Códigos de início de sessão, chaves e a localização da sua casa nunca são escritos nos seus registos. O mapa de áreas é a única exceção a «nada sai da sua rede»: o seu telemóvel carrega o mapa e a pesquisa de lugares do OpenStreetMap, por isso o OpenStreetMap vê a parte do mapa que está a ver. O painel em si nunca o contacta.
- **Suave para o painel.** As definições só são guardadas quando altera alguma coisa, por isso a memória flash desgasta-se no máximo tanto como com o firmware original. Os voos acompanhados e as viagens são consultados cerca de uma vez por minuto, não a cada poucos segundos.
- **A verificação da placa** confirma o chip (ESP32-S3), 8 MB de flash, que os chips de flash e de memória deixam livres os pinos do ecrã, que a encriptação da flash e o arranque seguro estão desligados, que a disposição da memória é a do FlightWall mini e que o painel corre o firmware do fabricante ou o FreeBirdWall. O firmware repete a mesma verificação de cada vez que arranca e deixa o ecrã desligado se alguma parte falhar.

## Para programadores

| | |
|---|---|
| `runtime/firmware/` | O firmware (ESP-IDF 4.4.7). Comece pelo seu [README](runtime/firmware/README.md); as notas de conceção estão em `FEED.md`, `SETTINGS.md`, `SYNC.md`, `UPDATES.md` e nos outros documentos aí existentes. |
| `installer/` | O instalador USB. `py installer/tools/build_installer.py` compila `dist/freebirdwall-installer.html` a partir da compilação *keepable* e `publish_site.py` coloca-o no site (`docs/install/`, servido pelo GitHub Pages; `docs/index.html` é a página inicial escrita à mão); `node installer/tests/test_installer.mjs` executa os seus testes; acrescente `#demo` ao endereço da página para o experimentar num painel fingido. |
| `desk/` | Ferramentas de secretária para o seu próprio painel por Wi-Fi: estado, o registo, atualizações e o firmware do fabricante de volta para a slot sobresselente (`py desk/firmware_cli.py status\|log\|update\|spare`), com o endereço e a chave do seu painel em `desk/device.json` (nunca incluído no repositório), além do servidor opcional de cópia de segurança de estatísticas em LAN/NAS (`desk/stats_server.py`). Testes: `py -m unittest discover desk`. |
| `shared/` | Código partilhado pelo firmware e pelas ferramentas de secretária: o verificador de atualizações, SHA-256, nomes de aeroportos e as raízes TLS fixadas. |
| `runtime/net/`, `runtime/src/` | O cliente HTTPS compilado a partir do código-fonte e o leitor de feeds da comunidade, com os seus próprios testes. |

O FreeBirdWall está sob licença MIT (`LICENSE`); o código de terceiros mantém a sua própria licença (`THIRD-PARTY-NOTICES.md`). Começou como um estudo de engenharia inversa do firmware do fabricante, por isso as notas de conceção citam onde o comportamento de origem foi encontrado (os endereços `FUN_…` referem-se à imagem da aplicação do fabricante). Não está incluído nenhum código nem imagens do fabricante; quatro pequenas tabelas de dados foram lidas do firmware do fabricante para que o painel tenha o mesmo aspeto: os glifos de texto extra (`fw_text/vendor_charmap.c`), os glifos de data do relógio (`fw_clock/clock_tables.c`), as disposições do ecrã (`vendor-layouts.json`) e as famílias de silhuetas dos tipos de aeronave (`fw_logo/aircraft_families.c`). Os logótipos, ícones e imagens do fabricante nunca estão neste repositório: o painel transfere-os do servidor de atualizações do próprio fabricante e verifica a assinatura do fabricante.

---

## 👨‍💻 Sobre o Autor & Agradecimentos

Olá, sou o **Carlos Correia**! Sou entusiasta de tecnologia e programador, apaixonado por smart home e pelo ecossistema Home Assistant. Queria que o meu Flight Wall Mini mostrasse mais do que os aviões que passam por cima de casa — os quadros do Home Assistant e o contador de subscritores do YouTube — e foi essa vontade de juntar o painel à casa inteligente e ao canal que motivou este fork aberto e transparente, construído sobre o excelente trabalho do MrSco e dos contribuidores do FreeBirdWall, a quem deixo o meu agradecimento.

### Apoie o Projeto:
- 📺 **Subscreva o meu canal no YouTube:** [@Carlos___Correia](https://www.youtube.com/@Carlos___Correia)
- ⭐ Deixe uma estrela neste repositório e partilhe-o com a comunidade de smart home/Home Assistant!
