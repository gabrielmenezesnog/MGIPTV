# MGIPTV — regras do projeto

Escrito a partir do código na versão 1.3.1. Se o código e este arquivo
divergirem, o código manda: corrija este arquivo na mesma mudança.

## 1. O que é

Player de IPTV **homebrew para Nintendo Switch** (Atmosphère/hbmenu), em C++17,
com UI nativa em borealis e vídeo por libmpv/FFmpeg. Entregue como um único
`MGIPTV.nro`.

- Fork de `gomprime/switchiptv` (remote `upstream`), sob **GPLv3**. O repositório
  próprio é `gabrielmenezesnog/MGIPTV` (remote `origin`), branch `master`.
- Entra com **Xtream Codes** (servidor, usuário, senha) ou **playlist M3U**.
- É só um player: não fornece, hospeda nem distribui conteúdo.

### Princípios que definem o projeto

1. **Feito para controle.** Tudo se faz por botão; o toque é um complemento.
2. **Tudo em português (pt-BR)**, qualquer que seja o idioma do console.
3. **A tela nunca trava nem fica vazia sem explicação.** Rede sempre fora da
   thread da UI; todo estado tem carregando, vazio ou erro.
4. **Hardware fraco e pouca memória.** Toda decisão respeita isso (limites,
   streaming, cache pequeno, uma fila só).
5. **Dados só no cartão SD.** Sem telemetria e sem servidor próprio.
6. **Tolerante a provedor ruim.** JSON com tipos trocados, emoji no nome,
   certificado vencido e servidor lento são o normal.
7. **Nada proprietário no repositório nem no `.nro`** (fontes, marcas, arte).

## 2. Tecnologias

| Peça | Uso |
|---|---|
| C++17 (+ um `.c` da borealis) | linguagem |
| CMake ≥ 3.18 + Ninja | build |
| devkitPro (devkitA64, libnx) | toolchain do Switch |
| [borealis](https://github.com/dragonflylee/borealis), branch `switchfin` | UI (submódulo + patch local) |
| nanovg / OpenGL / GLFW | desenho e FBO do vídeo (vêm com a borealis) |
| libmpv + FFmpeg | reprodução (`switch-libmpv`, `switch-ffmpeg`) |
| libcurl | HTTP (`switch-curl`) |
| nlohmann/json | JSON, vendorizado em `source/third_party/` |
| lunasvg | submódulo, linkado no build |
| Material Icons, DejaVu Sans | ícones; fonte das legendas |
| GitHub Actions | build e release (`.github/workflows/release.yml`) |
| Python 3 + Pillow | gera a pixel art (`art/generate.py`) |

Não há gerenciador de pacotes, framework de testes, linter nem `.clang-format`.
Não adicione dependência sem necessidade clara: ela precisa existir como portlib
do Switch ou ser header-only (foi por isso que saiu o jsoncpp).

## 3. Onde fica cada coisa

```
CMakeLists.txt            versão do app, flags, alvos Switch e desktop
source/
  main.cpp                inicialização: curl, locale, tema, tela inicial, update
  activity/               telas inteiras (brls::Activity), uma por arquivo
    login_activity          login (Automático / Xtream / Link M3U)
    catalog_activity        tela principal: trilho + seção ativa + rodapé
    movie_info_activity     ficha do filme (só Xtream)
    series_episodes_activity série: temporadas e episódios
    search_activity         busca global com abas
    player_activity         lógica do player
  ui/                     componentes visuais reutilizáveis
    kit                     cores, ícones, botões, diálogo, estados, cabeçalho
    poster_grid             grade de capas/canais com carregar/vazio/erro
    catalog_content_view    categorias + grade (Ao Vivo, Filmes, Séries)
    local_list_content_view Favoritos e Histórico
    player_controls         camada sobre o vídeo (não conhece o mpv)
    mpv_view                vídeo em FBO; único lugar com GL bruto
    update_prompt           diálogos de atualização
  player/
    mpv_player              invólucro do libmpv (sem borealis/nanovg)
  data/                   rede, parsing e persistência (sem telas)
    http_client             libcurl
    task_queue              fila de segundo plano (dados antes de imagens)
    xtream_client           API Xtream (login, EPG, info de filme/série)
    catalog_repository      categorias e itens (parse em fluxo)
    m3u_parser              playlist M3U
    catalog_types           CatalogItem, Category, ContentKind
    auth_repository         fluxo de login
    storage                 data.json no SD
    stream_url              monta a URL de reprodução
    text_utils              remove emoji; busca sem acento
    updater                 release do GitHub, download e troca do .nro
  third_party/            código de terceiros: não editar
library/                  submódulos borealis e lunasvg
patches/borealis-iptv.patch  todas as alterações locais na borealis
resources/                vira o romfs do .nro (TUDO aqui é empacotado)
  certs/                  raízes usadas pelo atualizador
  i18n/{pt-BR,en-US}/     textos internos da borealis (hints.json)
  icon/  img/             ícone do hbmenu, logos, ícones de sistema
  material/  subfont/     Material Icons; DejaVu Sans das legendas
  xml/                    sobras antigas: nenhum código carrega
art/                      gerador da arte e capa do README
```

### Camadas (dependências só para baixo)

`activity` → `ui` → `data` / `player`

- `data/` não conhece telas. Usa da borealis só `async` e `Logger` (`task_queue`).
- `player/` não conhece nanovg nem views.
- `PlayerControls` recebe estado e devolve ações por `Actions`; quem fala com o
  mpv é a `PlayerActivity`.
- `update_prompt` é a exceção de nome: mora em `ui/`, mas no namespace `iptv`.

## 4. Fluxos principais

- **Abertura:** sessão salva → `CatalogActivity`; senão `LoginActivity`. Depois
  uma checagem silenciosa de atualização.
- **Login Automático:** tenta Xtream; se falhar, monta `get.php` e tenta M3U.
- **Seções:** Xtream = Ao Vivo, Filmes, Séries, Favoritos, Histórico. M3U =
  Canais, Favoritos, Histórico.
- **Abrir item:** série → episódios; filme Xtream → ficha; resto → player. A
  regra fica em `CatalogActivity::buildOnSelect()`; a busca reaproveita.
- **Stream Xtream:** `base/{live|movie|series}/usuário/senha/id.ext`. M3U usa a
  URL do próprio item.

## 5. Padrão de código

### Estilo

- 4 espaços, sem tab; linhas de até ~120 colunas; chave na mesma linha.
- `if`/`for` de uma instrução pode ficar sem chaves.
- `#pragma once`; um par `.hpp`/`.cpp` por componente.
- Includes: o próprio header, depois sistema/bibliotecas, depois os do projeto,
  com linha em branco entre grupos. Caminho a partir de `source/`
  (`"ui/kit.hpp"`).
- Auxiliares de um só arquivo ficam em `namespace { }`.
- Lambdas com captura explícita do que usam.

### Nomes

| O quê | Padrão | Exemplo |
|---|---|---|
| Arquivo | `snake_case` | `poster_grid.cpp` |
| Classe, struct, enum | `PascalCase` | `PosterGrid` |
| Função, método, variável, membro | `camelCase`, sem prefixo | `selectCategory` |
| Constante | `kNome` | `kMaxHistory` |
| Namespaces | `iptv` (dados e player), `ui` (kit e grade) | |

Telas e as duas `*ContentView` ficam no namespace global. Identificadores em
inglês; **comentários, textos de tela, logs e commits em português**.

### Comentários

Explicam o **porquê**: a limitação do Switch, o bug do provedor, o que quebra se
remover. Não narre o que o código já diz. Ajuste caro descoberto em aparelho
real tem comentário obrigatório.

### Erros

- A camada de dados **não lança** para quem chama: devolve `struct XResult { bool
  ok; std::string error; ... }`.
- `error` é texto pronto para o usuário, em português. (Erros do libcurl chegam
  como vêm, via `curl_easy_strerror`.)
- JSON de provedor: cheque o tipo (`is_object`, `is_array`), aceite número ou
  string, envolva em `try`. Um item ruim não derruba a lista.
- Exceção nunca atravessa callback de biblioteca C.
- Resposta vazia (sem EPG, sem sinopse) não é erro.

## 6. Concorrência e tempo de vida (crítico)

A borealis tem **uma única thread** para `brls::async`.

- Rede **nunca** na thread da UI.
- Dados que o usuário espera: `iptv::runData(...)`.
- Imagens: `iptv::runImage(...)` (ou `ui::loadImage`). Trate `cancelled`.
- Volta para a UI: `brls::sync(...)`. Só lá se toca em view.
- **Não crie `std::thread`**: threads próprias estouravam a pilha no Switch.
- Funções de `data/` são síncronas; quem chama escolhe a fila.

Todo callback adiado precisa saber se o dono ainda existe:

| Onde | Padrão |
|---|---|
| `brls::Activity` e `PlayerControls` | `std::shared_ptr<bool> alive`; `*alive = false` no destrutor; capturar a cópia e testar antes de usar `this` |
| Views (`brls::Box`) | `ASYNC_RETAIN` / `ASYNC_TOKEN` / `ASYNC_RELEASE` |
| Resposta ultrapassada | contador de geração/pedido (`request`, `playbackGeneration`, `switchToken`, `epgRequest`, `focusToken`) |

Copie `auth`/`credentials` para dentro da lambda em vez de ler de `this` em
segundo plano.

## 7. Dados e persistência

- Arquivo único: `sdmc:/switch/mgiptv/data.json` (desktop: `mgiptv-data.json`).
  Chaves: `auth`, `favorites`, `history`, `watched`, `volume`.
- Só `data/storage.cpp` lê e grava. Gravação em `.tmp` + troca; há recuperação
  do `.tmp`. Arquivo ou entrada corrompida não pode derrubar o app.
- Campos em `camelCase` (mesmo formato dos outros clientes do projeto original).
  Campo novo precisa de valor padrão para arquivos antigos.
- `loadRoot()` devolve **cópia** do cache: não chame em `draw()`.
- A senha fica em texto puro no `data.json`, e as URLs Xtream carregam usuário e
  senha: **nunca registre URL ou credencial em log**.

IDs são estáveis e prefixados (favoritos e histórico dependem deles):
`live-<id>`, `vod-<id>`, `series-<id>`, `series-ep-<id>`, `m3u-<url>`.

## 8. Limites e tempos (não mude sem motivo)

| Item | Valor |
|---|---|
| Histórico / assistidos | 50 / 2000 |
| Concluído | ≥ 90% |
| Retoma se posição | > 5 s e < 90% |
| Selo de progresso parcial | entre 2% e 90% |
| Salva progresso | a cada 10 s, ao pausar, trocar e sair |
| Cache de pôsteres / fila de imagens | 24 MB / 40 pedidos |
| Corpo máximo de resposta | 128 MB |
| Cache do mpv | 64 MiB à frente, 16 MiB atrás |
| Resultados de busca por aba | 200 |
| Timeouts | 15 s padrão; 6 s imagem; 300 s catálogo (desiste se parar por 30 s) |
| Player: sem resposta | 35 s (15 s numa reconexão) |
| Ao vivo parado → reconecta | 12 s |
| Reconexões | 10, após 1, 2, 4, 8, 10, 15, 20, 30, 30, 30 s; zeram com 5 s tocando |
| Filme cortado (e não acabado) | faltando mais de 60 s |
| Player: novas tentativas após zapear | 2, a cada 2 s |
| Espera do foco: trilho / categoria | 250 ms / 350 ms |
| Controles somem / toast | 4 s / 1,8 s |
| "A seguir" | faltando 20 s; troca em 10 s |

Catálogos grandes são lidos com **SAX** (`ItemsReader`), guardando só os campos
usados. Não troque por DOM.

mpv: `hwdec=no` (com hardware a tela ficava preta), `framedrop=decoder+vo`,
`audio-channels=stereo` (senão as vozes 5.1 somem), `sub-fonts-dir` próprio,
`gpu-dumb-mode=yes`. Cada opção tem o motivo no código.

TLS: provedores IPTV **não** verificam certificado (muitos são vencidos). O
atualizador **sempre** usa HTTPS verificado (`httpGetVerified`,
`httpDownloadToFile`). Nunca misture os dois.

## 9. Padrão de UI/UX

Telas montadas em **C++** (não em XML), na resolução lógica **1280×720**, tema
escuro fixo. Use sempre o `ui/kit`; componente repetido vai para lá.

### Cores (`ui::`)

| Token | Valor | Uso |
|---|---|---|
| `bg` | 14,17,22 | fundo das telas |
| `rail` | 10,12,16 | trilho e rodapé |
| `s1` / `s2` / `s3` | superfícies | cartão / botão / foco e trilho de barra |
| `t1` / `t2` / `t3` | textos | principal / secundário / apagado |
| `accent` / `accentSoft` / `onAccent` | 2,177,244 | ação, seleção, texto sobre ação |
| `danger` / `ok` / `liveRed` | | erro e destrutivo / assistido / AO VIVO |
| `glass` | preto translúcido | camadas sobre o vídeo |

Cor nova entra no `kit.hpp`. Literais só para preto/branco translúcido sobre
imagem ou vídeo. Cores internas da borealis são trocadas em `ui::applyTheme()`.

### Tipografia e forma

- Tamanhos: **34** título de ficha · **26** título de tela · **20** título de
  diálogo e item · **18** corpo e botão · **16** secundário · **14** legenda.
- Cantos: **10** cartões e botões · realce de foco **14** · diálogos e cartão
  "A seguir" **16** · selo **6**.
- Espaçamento em múltiplos de 4 (8, 12, 16, 24, 48).
- Cabeçalho 64 px, rodapé 44 px, trilho 104 px.
- Botões: 48 px; chip 40 px.
- Texto de uma linha: `ui::line1` com largura definida.

### Grades

| Onde | Colunas | Cartão | Vão |
|---|---|---|---|
| Filmes e séries | 5 | 156×234 | 20 |
| Canais | 5 | 156×104 | 20 |
| Favoritos e Histórico | 6 | 148×222 | 22 |
| Busca (pôster / canal) | 7 | 144×216 / 144×100 | 22 |

Pôster preenche (`FILL`); logo de canal aparece inteiro (`FIT`).

### Componentes (use, não recrie)

| Precisa de | Use |
|---|---|
| Texto | `ui::label`, `ui::line1` |
| Layout | `ui::row`, `ui::column`, `ui::spacer` |
| Ícone | `ui::Icon` + `ui::icon::*` (nunca Label comum) |
| Botão | `ui::Button` (`Primary`, `Secondary`, `Chip`, `Danger`) |
| Toque | `ui::clickable` (foca e aciona) ou `ui::onTap` (sem mover o foco) |
| Carregando / vazio / erro | `ui::StatusPane` (`PosterGrid` já embute) |
| Espera pequena | `ui::Spinner`; `Button::setBusy` |
| Cabeçalho / rodapé | `ui::Header` / `ui::HintBar` |
| Confirmação e menu | `ui::showDialog` |
| Aviso curto | `ui::toast` (no player, `controls->toast`) |

### Regras de experiência

- **Todo carregamento tem animação**; o spinner só aparece após 150 ms.
- **Erro tem título, motivo e "Tentar de novo".** Vazio diz o que fazer.
- Checagem automática falhou → silêncio. Pedida pelo usuário → responde sempre.
- **Sempre há algo focado.** Antes de reciclar, esconder ou remover a view
  focada, mova o foco (senão o B para de responder ou o app cai).
- **B volta um nível:** grade → categorias → trilho → confirmar saída. No
  player: cancela "A seguir" → esconde controles → sai.
- A grade nunca nasce vazia: a primeira categoria já vem selecionada.
- Carregar ao focar só depois que o foco parar (debounce).
- Voltar de outra tela atualiza favoritos e progresso (`onResume`) **sem sair do
  lugar**: mesmo item focado, mesma rolagem. Na grade, use `PosterGrid::refresh`
  (só selos) ou `updateItems` (a lista mudou); `setItems` volta ao topo e é só
  para lista nova. A borealis devolve o foco **depois** do `onResume`.
- **Stream que cai se recupera sozinho**, com aviso persistente
  (`PlayerControls::setNotice`). Provedores costumam fechar a conexão sem erro:
  o mpv só marca `eof-reached` e pausa. Quem vigia é
  `PlayerActivity::watchStream` (1 vez por segundo); não dependa de `onTick`,
  que para quando o mpv fica ocioso.
- Botões do player dividem a mesma faixa de 60 px, para alinhar centros e glifos.
- **Nunca há botão que não faz nada:** esconda (ou apague, nas pontas).
- Ação destrutiva (sair da conta, limpar histórico) pede confirmação; "Cancelar"
  vem primeiro e recebe o foco; a ação usa `Danger`.
- O rodapé lista os botões válidos ali. Mudou um botão, mude o rodapé e o README.
- Sair da conta mantém favoritos e histórico e pré-preenche o login.
- No vídeo, nada cobre a imagem permanentemente; o descanso de tela fica
  desligado durante a reprodução; a legenda sobe quando a barra aparece.

### Botões

| Botão | Nas listas | No player |
|---|---|---|
| A | abrir | pausar / continuar (ou aceitar "A seguir") |
| B | voltar | cancelar "A seguir", esconder controles, sair |
| X | favoritar | favoritar |
| Y | buscar | áudio e legendas (e voltar ao início) |
| L / R | categoria, filtro, temporada ou aba | anterior / próximo |
| ZL / ZR | trocar de seção | volume |
| Esquerda / Direita | navegar | −30 s / +30 s |
| Cima / Baixo | navegar | volume; ao vivo, troca de canal |
| + | menu (na tela de login, fechar) | mostrar/esconder controles |
| − | remover do histórico | mudo |

Glifos em `ui::key::*`.

### Texto de tela

- Português do Brasil, direto, tratando por "você".
- Frases curtas; botão é verbo ("Assistir", "Tentar de novo", "Agora não").
- Sem jargão técnico. Diga o problema e a saída.
- Nomes vindos do provedor passam por `stripEmoji`.

### Marca

Pixel art gerada por `art/generate.py` (ícone, logos e capa). Não edite os PNG na
mão: mude o script e rode `python3 art/generate.py` na raiz.

## 10. Como fazer

**Nova tela:** `source/activity/nome_activity.{hpp,cpp}`; comentário no topo do
header dizendo o que é; montar em `createContentView()`, registrar botões em
`onContentAvailable()`, `alive` no destrutor, `ui::HintBar` no rodapé, B volta.
O CMake pega o `.cpp` por glob (rode o `cmake` de novo).

**Nova seção no trilho:** `enum Section` em `catalog_activity.hpp`, lista
`sections`, rótulo e ícone em `createContentView()`, construção em `show()`,
`updateHints()`.

**Nova chamada Xtream:** struct de resultado + função em `data/xtream_client`
(ou `catalog_repository`), URL por `buildApiUrl`; na tela, `runData` +
`brls::sync`, com carregando, vazio e erro.

**Novo dado salvo:** só em `data/storage`, com padrão na leitura e `try`.

**Novo ícone:** código em `ui::icon` (`kit.hpp`).

**Mexer na borealis:** evite. Se precisar, edite em `library/borealis`, comente o
porquê no código e regenere o patch; **não** faça commit no submódulo.

```bash
git -C library/borealis diff > patches/borealis-iptv.patch
```

Arquivo novo na borealis precisa de `git -C library/borealis add -N <arquivo>`
antes. O patch corrige travamentos reais (recycler, foco pendurado, fonte) e
aplica a atualização em `switch_wrapper.c`: não perca trechos ao regenerar.

## 11. Compilar e testar

```bash
git clone --recursive <url>
git -C library/borealis apply ../../patches/borealis-iptv.patch   # uma vez

# Switch (requer devkitPro + switch-curl, switch-libmpv, switch-ffmpeg,
# switch-glfw, switch-mesa)
cmake -S . -B build-switch -G Ninja -DPLATFORM_SWITCH=ON
cmake --build build-switch --target MGIPTV.nro

# Switch sem devkitPro instalado: mesma imagem do CI
docker run --rm -v "$PWD":/w -w /w devkitpro/devkita64 bash -c \
  'cmake -S . -B build-switch -G Ninja -DPLATFORM_SWITCH=ON && cmake --build build-switch --target MGIPTV.nro'

# Desktop, para iterar (macOS: brew install cmake ninja mpv pkgconf)
cmake -S . -B build-desktop -G Ninja -DPLATFORM_DESKTOP=ON \
  -DCMAKE_MODULE_PATH=<dir com um FindMPV.cmake> -DMPV_INCLUDE_DIR=<dir só com mpv/> \
  -DMPV_LIBRARY=/opt/homebrew/lib/libmpv.dylib -DCMAKE_EXE_LINKER_FLAGS="-framework CoreWLAN"
cmake --build build-desktop
(cd build-desktop && ./MGIPTV)
```

- `nxlink -s build-switch/MGIPTV.nro` envia ao console (hbmenu, segurando Y) e
  mostra os logs.
- `-d` na linha de comando liga o log de depuração.
- `build-desktop/` não está no `.gitignore`: não faça commit dele.
- O `FindMPV.cmake` não está no repositório: ele só define `MPV_INCLUDE_DIR` e
  `MPV_LIBRARY`. Não use `/opt/homebrew/include` inteiro (conflita com o `fmt`).
- No desktop, copie `library/borealis/resources/font/switch_font.ttf` para
  `build-desktop/resources/font/font.ttf`, senão os textos não aparecem.
- Para testar queda de sinal, use um servidor local que feche, congele ou
  recuse a conexão do stream.
- **Não há testes automatizados.** Valide compilando e usando o app. Diga o que
  foi testado em desktop e o que falta confirmar no console; não afirme que algo
  funciona no Switch sem ter rodado no aparelho.

Roteiro mínimo: login (Xtream e M3U), trocar seções e categorias rápido, abrir e
voltar de canal, filme e série, retomar, próximo episódio, busca, favoritar,
limpar histórico, sem rede.

## 12. Versão, release e git

1. Versão em `CMakeLists.txt` (`VERSION_MAJOR/MINOR/ALTER`, fonte única; vira
   `APP_VERSION`).
2. README: seção "O que mudou na X.Y.Z", em linguagem de usuário.
3. Commit em português: `vX.Y.Z: resumo`.
4. `git tag vX.Y.Z && git push origin vX.Y.Z`.

O CI compila em push na `master`, em PR e em tag; na tag, confere se bate com o
CMake e publica a release com o `.nro`. O app atualiza lendo a última release do
`origin` e o primeiro anexo `.nro`: não mude o nome do repositório, o formato da
tag nem a publicação sem ajustar `data/updater.cpp`. Uma release quebrada chega a
todos os usuários.

## 13. Licença e conteúdo

- GPLv3: manter `LICENSE`, o crédito a GomGeek e o aviso de modificação.
- Tudo em `resources/` entra no `.nro`. `resources/font/` é ignorada pelo git,
  mas **seria empacotada num build local**: nunca distribua `.nro` gerado com
  fontes proprietárias ali.
- Não incluir listas, credenciais ou servidores de IPTV. A única sugestão é a
  playlist pública do `iptv-org`.

## 14. Armadilhas e dívidas conhecidas

- `RecyclerFrame` vazia e visível cria células sem parar: deixe `INVISIBLE` até
  haver dados, e recarregue em `draw()` quando `width > 0`.
- Botão HOME só suspende: a troca do `.nro` exige fechar o app de verdade.
- Retomada faz `seek` depois que o vídeo começa; a opção `start=` falha calada
  em alguns provedores. (O comentário de `MpvPlayer::loadUrl` no header ainda
  descreve o jeito antigo.)
- `mpv_view.hpp` diz que o progresso chega a cada ~5 s; é a cada 1 s.
- Modo M3U marca todo item como `Live`, inclusive filmes e séries: eles tocam
  sem seek nem retomada. A busca só os separa em abas pela URL.
- `LocalListContentView::removeFocused()` tem o número de colunas (6) fixo.
- Sem uso: `resources/xml/`, `httpPostJson`, `replaceHistory`, e as extensões de
  `TabFrame` e de estilo da sidebar no patch.
- A primeira tabela de botões do README (1.3.0) é a atual; a da seção 1.2.0 é
  histórica e diz X/Y ao contrário.
- Comentários que citam `storage.ts`, `PlayerView.tsx` etc. apontam para os
  clientes web do projeto original, que não estão neste repositório.
