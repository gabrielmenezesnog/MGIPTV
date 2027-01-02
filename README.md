![MGIPTV](art/cover.png)

# MGIPTV

> Fork de [gomprime/switchiptv](https://github.com/gomprime/switchiptv) (IPTV Player,
> de GomGeek), sob GPLv3. Modificado em 27/12/2026: novo nome, arte, pasta de dados
> (`/switch/mgiptv/`), atualizador apontando para este repositório e build automático.

Player de IPTV homebrew para Nintendo Switch (Atmosphère/hbmenu), escrito em
C++ com [borealis](https://github.com/dragonflylee/borealis) (UI nativa com
navegação por controle) e [mpv](https://mpv.io/)/FFmpeg para reprodução.

## Recursos

- Login **Xtream Codes** (URL/usuário/senha) ou **playlist M3U direta**
- Abas de Ao Vivo, Filmes e Séries (ou categorias da playlist, no modo M3U)
- Player com EPG (programação) nos canais ao vivo, zapping com Cima/Baixo,
  pausa/seek em filmes e episódios, barra de progresso
- Retomada de reprodução ("Continuar de onde parou" / "Do início")
- Busca global (botão Y) com resultados em abas (Ao Vivo, Filmes, Séries),
  ignorando maiúsculas, acentos e pontuação; L/R trocam de aba, Y faz nova busca
- Favoritos e histórico — armazenados **somente no cartão SD** (nenhum dado
  sai do console)
- "Surpreenda-me": sorteia um filme aleatório
- Interface em português

## O que mudou na 1.3.4

- **Toque nas capas:** depois de rolar a lista, um toque podia abrir a mesma
  tela várias vezes, e era preciso voltar várias vezes. Agora abre uma só.

## O que mudou na 1.3.3

- **A lista não volta mais para o começo:** ao sair da ficha, dos episódios ou
  do player, você continua no mesmo título e na mesma posição. Vale para canais,
  filmes, séries, busca, favoritos e histórico.
- **Favoritos e Histórico:** remover um item mantém você no mesmo lugar.

## O que mudou na 1.3.2

- **Canal que caía e ficava parado:** o player agora percebe quando o sinal cai
  ou congela e reconecta sozinho, com aviso na tela. Se depois de várias
  tentativas o sinal não voltar, aparece o botão "Tentar de novo".
- **Filme ou episódio cortado no meio:** não é mais tratado como o fim; o player
  reconecta e continua do mesmo ponto.
- **Botões do player alinhados.**

## O que mudou na 1.3.1

- O `.nro` não leva mais fontes proprietárias: o app usa as fontes do console.

## O que mudou na 1.3.0

- **Interface nova:** menu lateral, grades com capas, fichas de filme e de série,
  animação em todo carregamento e a lista de botões no rodapé.
- **Voltar de um episódio** atualiza a lista com o que já foi assistido.
- **Próximo episódio:** corrigido (inclusive a partir do Histórico), com aviso
  "A seguir" no fim do episódio.
- **Imagem travando com o áudio seguindo:** o player agora descarta quadros
  atrasados e ressincroniza. O travamento não foi reproduzido em teste; se
  continuar, abra uma issue.
- **Atualização:** o arquivo novo passa a ser trocado ao fechar o app, e há o
  botão "Reiniciar agora". Vindo da 1.2.0, abra o app **duas vezes** nesta
  atualização.

Os botões mudaram:

| Botão | Nas listas | No player |
|---|---|---|
| A | abrir | pausar / continuar |
| B | voltar | esconder os controles, depois sair |
| X | favoritar | favoritar |
| Y | buscar | áudio e legendas |
| L / R | categoria, filtro ou temporada | anterior / próximo |
| ZL / ZR | trocar de seção | volume |
| + | menu (atualizações, sair da conta, fechar) | mostrar controles |
| − | remover do histórico | mudo |

No player, Esquerda / Direita volta ou avança 30 s; Cima / Baixo muda o volume
(nos canais ao vivo, troca de canal).

## O que mudou na 1.2.0

- **Player completo:** pausar, voltar/avançar 30 s, volume e mudo, anterior e
  próximo (canal ou episódio), troca de áudio e legendas, voltar ao início.
  Os botões na tela também respondem a toque.

| Botão | Filme / episódio | Canal ao vivo |
|---|---|---|
| A | pausar / continuar | tela cheia, depois pausar |
| Esquerda / Direita | -30 s / +30 s | — |
| Cima / Baixo | volume | trocar canal |
| ZL / ZR | volume | volume |
| − | mudo | mudo |
| L / R | episódio anterior / próximo | canal anterior / próximo |
| X | áudio, legendas, voltar ao início | áudio, legendas |
| Y | favoritar | favoritar |

- **Legendas e áudio:** o botão **Áudio/Leg.** (X) troca a faixa de áudio e
  liga ou desliga as legendas que vierem dentro do vídeo.
- **Limpar histórico:** botão na aba **Histórico**, com confirmação; apaga
  também as posições de "continuar assistindo".
- **Atualização pelo app:** ao abrir, o app avisa quando há versão nova, mostra
  o progresso do download e pede para fechar e abrir. O botão **Atualizações**
  na barra lateral faz a mesma checagem quando você quiser.

## O que mudou na 1.1.3

- **Pôster trocado** ao rolar listas rápido (erro introduzido na 1.1.0).
- Indicador de carregamento quando o vídeo para para recarregar.
- A programação não cobre mais o vídeo dos canais ao vivo.
- Número dos episódios, que aparecia como "0.".

## O que mudou na 1.1.2

- **Atualizador mais seguro:** agora confere o certificado HTTPS do GitHub antes
  de baixar o novo `.nro`. Se a atualização pelo app falhar, copie o `.nro` da
  release para o cartão SD.

## O que mudou na 1.1.1

- **Vozes mudas** em filmes e séries com áudio 5.1: o áudio agora é mixado para
  estéreo, inclusive com o console no dock.

## O que mudou na 1.1.0

- **Busca consertada:** o catálogo inteiro era baixado com limite de 15 s e a
  falha aparecia como "nenhum resultado". Agora usa gzip, leitura em fluxo e
  mostra o erro quando houver.
- **Carregamento infinito** ao voltar ao menu
  ([issue #1 do original](https://github.com/gomprime/switchiptv/issues/1)): as
  listas não esperam mais a fila de pôsteres.
- **Console entrando em repouso** durante o vídeo
  ([issue #2 do original](https://github.com/gomprime/switchiptv/issues/2)).
- Estados de carregamento e erro, confirmação antes de sair da conta e proteção
  contra resposta inválida do servidor e arquivo local corrompido.

Testado em build de desktop (Linux) e compilado para Switch; o comportamento no
console ainda precisa de confirmação em aparelho real.

## Instalação

1. Baixe o `MGIPTV.nro` da [página de releases](https://github.com/gabrielmenezesnog/MGIPTV/releases/latest).
2. Copie para a pasta `/switch/` do cartão SD.
3. Abra pelo Homebrew Launcher.

## Compilando

Pré-requisitos: [devkitPro](https://devkitpro.org/) com `devkitA64` e as
portlibs de Switch (`switch-curl`, `switch-libmpv`, `switch-ffmpeg`,
`switch-glfw`, `switch-mesa`).

```bash
git clone --recursive <url-deste-repo>
cd MGIPTV

# Aplica os ajustes locais na borealis (correções de fonte/estilo e APIs
# extras de TabFrame/Recycler que o app usa — ver patches/)
git -C library/borealis apply ../../patches/borealis-iptv.patch

cmake -S . -B build-switch -G Ninja -DPLATFORM_SWITCH=ON
cmake --build build-switch --target MGIPTV.nro
```

O `.nro` sai em `build-switch/MGIPTV.nro`. Para testar sem trocar
o cartão SD toda hora, use `nxlink -s build-switch/MGIPTV.nro`
com o console no menu do hbmenu segurando Y.

## Publicando uma release

Atualize a versão no `CMakeLists.txt` e envie uma tag igual a ela:

```bash
git tag v1.1.0 && git push origin v1.1.0
```

O GitHub Actions compila o `.nro` e publica a release.

## Aviso

Este app é apenas um player: não fornece, hospeda nem distribui nenhum
conteúdo. Você precisa das credenciais do seu próprio provedor de IPTV ou de
uma playlist M3U de sua escolha. A playlist sugerida na tela de login (canais
públicos em português) faz parte do repositório
[iptv-org/iptv](https://github.com/iptv-org/iptv).

## Créditos

- [borealis](https://github.com/dragonflylee/borealis) (fork do dragonflylee,
  branch `switchfin`) — biblioteca de UI, com pequenos ajustes locais em
  `patches/`
- [Switchfin](https://github.com/dragonflylee/switchfin) — referência
  arquitetural de app borealis + mpv para Switch
- [mpv](https://mpv.io/) / [FFmpeg](https://ffmpeg.org/) — reprodução de vídeo
- [lunasvg](https://github.com/sammycage/lunasvg) — renderização de SVG
- [nlohmann/json](https://github.com/nlohmann/json) — parse de JSON
  (vendorizada em `source/third_party/`)
- [libcurl](https://curl.se/libcurl/) — HTTP
- [devkitPro](https://devkitpro.org/) / libnx — toolchain de homebrew
- [iptv-org/iptv](https://github.com/iptv-org/iptv) — playlist M3U pública
  sugerida na tela de login

Desenvolvido por GomGeek com o [Claude Code](https://claude.com/claude-code)
(Anthropic).

## Agradecimentos

CostelaBR e AurelioEB.

## Licença

[GPLv3](LICENSE).
