#include "activity/player_activity.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>

#include "data/storage.hpp"
#include "data/stream_url.hpp"
#include "data/task_queue.hpp"
#include "ui/mpv_view.hpp"
#include "ui/player_controls.hpp"

namespace {

std::string formatEpgTime(const std::string& datetime) {
    size_t spacePos = datetime.find(' ');
    if (spacePos != std::string::npos && datetime.size() >= spacePos + 6) {
        std::string timePart = datetime.substr(spacePos + 1, 5);
        if (timePart.size() == 5 && timePart[2] == ':') return timePart;
    }

    // Alguns provedores mandam timestamp Unix cru (só dígitos) em vez de
    // data formatada — mesmo bug corrigido no Android/web.
    bool allDigits = !datetime.empty() && std::all_of(datetime.begin(), datetime.end(), [](unsigned char c) { return std::isdigit(c); });
    if (allDigits) {
        if (datetime.size() > 12) return datetime;  // não é um timestamp
        time_t epochSeconds = static_cast<time_t>(std::stoll(datetime));
        struct tm tmResult{};
        if (!localtime_r(&epochSeconds, &tmResult)) return datetime;
        char buf[8];
        snprintf(buf, sizeof(buf), "%02d:%02d", tmResult.tm_hour, tmResult.tm_min);
        return std::string(buf);
    }
    return datetime;
}

}  // namespace

PlayerActivity::PlayerActivity(iptv::StoredAuth auth, iptv::CatalogItem item,
                                std::vector<iptv::CatalogItem> playlist)
    : auth(std::move(auth)),
      item(std::move(item)),
      playlist(std::move(playlist)),
      isLive(this->item.kind == iptv::ContentKind::Live),
      fullscreen(!isLive) {}

PlayerActivity::~PlayerActivity() {
    *alive = false;
    brls::Application::getPlatform()->disableScreenDimming(false);
}

brls::View* PlayerActivity::createContentView() {
    rootBox = new brls::Box();
    rootBox->setAxis(brls::Axis::COLUMN);
    rootBox->setFocusable(true);

    headerBox = new brls::Box();
    headerBox->setAxis(brls::Axis::ROW);
    headerBox->setHeight(60);
    headerBox->setPadding(12, 20, 12, 20);

    titleLabel = new brls::Label();
    titleLabel->setFontSize(22);
    titleLabel->setGrow(1.0f);
    titleLabel->setText(item.name);
    headerBox->addView(titleLabel);

    hintLabel = new brls::Label();
    hintLabel->setFontSize(16);
    hintLabel->setText("A: tela cheia   Cima/Baixo: trocar canal   X: opções   Y: favoritar   B: voltar");
    headerBox->addView(hintLabel);

    rootBox->addView(headerBox);

    brls::Box* videoWrapperBox = new brls::Box();
    videoWrapperBox->setAxis(brls::Axis::ROW);
    videoWrapperBox->setJustifyContent(brls::JustifyContent::CENTER);
    videoWrapperBox->setWidth(brls::Application::contentWidth);

    videoBox = new brls::Box();
    mpvView = new MpvView();
    // videoBox é ROW (padrão do Box) — grow preenche a largura (eixo
    // principal); a altura (eixo cruzado) já estica sozinha por padrão. Sem
    // isso, mpvView fica com largura zero e `draw()` nunca roda de verdade.
    mpvView->setGrow(1.0f);
    mpvView->setOnProgress([this](double position, double duration) {
        if (!playbackStarted) {
            playbackStarted = true;
            loadingLabel->setVisibility(brls::Visibility::GONE);
            loadingSpinner->setVisibility(brls::Visibility::GONE);
            errorLabel->setVisibility(brls::Visibility::GONE);
            // Retomada pendente: só agora, com o stream comprovadamente
            // aberto e tocando, é que o seek pra posição salva é confiável
            // (ver comentário em `playCurrentItem` pro porquê de não pedir
            // pro mpv já abrir direto numa posição).
            if (pendingResumeSeconds > 0) {
                mpvView->player()->seekAbsolute(pendingResumeSeconds);
                pendingResumeSeconds = -1;
            }
            controls->show();
        }
        lastKnownDuration = duration;
        controls->setTime(position, duration);
        refreshState();
        // Ao vivo não tem "posição" que faça sentido retomar depois.
        if (item.kind == iptv::ContentKind::Live || duration <= 0) return;
        iptv::updateProgress(item.id, position, duration);
    });
    mpvView->setOnBuffering([this](bool buffering) {
        // Antes do primeiro quadro o "Carregando..." já está na tela.
        if (!playbackStarted || errorLabel->getVisibility() == brls::Visibility::VISIBLE) return;
        auto visibility = buffering ? brls::Visibility::VISIBLE : brls::Visibility::GONE;
        loadingLabel->setVisibility(visibility);
        loadingSpinner->setVisibility(visibility);
    });
    mpvView->setOnError([this](const std::string& message) {
        showPlaybackError("Erro na reprodução: " + message);
    });
    videoBox->addView(mpvView);

    // Coluna sobreposta (cobre o vídeo inteiro) com o spinner acima do
    // texto, centralizada nos dois eixos — mais fácil/seguro que centralizar
    // o spinner sozinho com posicionamento absoluto fixo, já que o tamanho
    // do videoBox muda (ao vivo janela pequena vs. filme/episódio tela cheia).
    brls::Box* loadingBox = new brls::Box();
    loadingBox->setAxis(brls::Axis::COLUMN);
    loadingBox->setPositionType(brls::PositionType::ABSOLUTE);
    loadingBox->setPositionTop(0);
    loadingBox->setPositionLeft(0);
    loadingBox->setPositionRight(0);
    loadingBox->setPositionBottom(0);
    loadingBox->setAlignItems(brls::AlignItems::CENTER);
    loadingBox->setJustifyContent(brls::JustifyContent::CENTER);

    loadingSpinner = new brls::ProgressSpinner(brls::ProgressSpinnerSize::LARGE);
    loadingSpinner->setMarginBottom(12);
    loadingBox->addView(loadingSpinner);

    loadingLabel = new brls::Label();
    loadingLabel->setFontSize(20);
    loadingLabel->setText("Carregando...");
    loadingLabel->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    loadingBox->addView(loadingLabel);

    videoBox->addView(loadingBox);

    errorLabel = new brls::Label();
    errorLabel->setFontSize(18);
    errorLabel->setPositionType(brls::PositionType::ABSOLUTE);
    errorLabel->setPositionTop(0);
    errorLabel->setPositionLeft(20);
    errorLabel->setPositionRight(20);
    errorLabel->setPositionBottom(0);
    errorLabel->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    errorLabel->setVisibility(brls::Visibility::GONE);
    videoBox->addView(errorLabel);

    PlayerControls::Actions actions;
    actions.playPause = [this]() { togglePause(); };
    actions.rewind = [this]() { seekBy(-30); };
    actions.forward = [this]() { seekBy(30); };
    actions.previous = [this]() { playNeighbor(-1); };
    actions.next = [this]() { playNeighbor(1); };
    actions.volumeDown = [this]() { changeVolume(-10); };
    actions.volumeUp = [this]() { changeVolume(10); };
    actions.mute = [this]() { toggleMute(); };
    actions.options = [this]() { showOptions(); };
    actions.seekTo = [this](double fraction) { seekTo(fraction); };
    actions.barVisible = [this](bool visible) { mpvView->player()->setSubtitlesRaised(visible); };
    controls = new PlayerControls(!isLive, playlist.size() > 1, actions);
    videoBox->addView(controls);
    volume = iptv::loadVolume();

    videoWrapperBox->addView(videoBox);

    rootBox->addView(videoWrapperBox);

    epgBox = new brls::Box();
    epgBox->setAxis(brls::Axis::COLUMN);
    epgBox->setPadding(8, 20, 4, 20);

    brls::Box* epgStatusRow = new brls::Box();
    epgStatusRow->setAxis(brls::Axis::ROW);
    epgStatusRow->setAlignItems(brls::AlignItems::CENTER);

    epgSpinner = new brls::ProgressSpinner();
    epgSpinner->setWidth(18);
    epgSpinner->setHeight(18);
    epgSpinner->setMarginRight(10);
    epgStatusRow->addView(epgSpinner);

    epgStatusLabel = new brls::Label();
    epgStatusLabel->setFontSize(18);
    epgStatusLabel->setText("Carregando programação...");
    epgStatusRow->addView(epgStatusLabel);
    epgBox->addView(epgStatusRow);

    epgListBox = new brls::Box();
    epgListBox->setAxis(brls::Axis::COLUMN);
    epgBox->addView(epgListBox);

    rootBox->addView(epgBox);

    return rootBox;
}

void PlayerActivity::onContentAvailable() {
    applyLayout();

    // Sem isso o console escurece e entra em repouso no meio da reprodução
    // (issue #2 do projeto original).
    brls::Application::getPlatform()->disableScreenDimming(true, "Reproduzindo vídeo", "MGIPTV");

    auto action = [this](const std::string& name, brls::ControllerButton button, std::function<void()> run,
                         bool repeat = false) {
        rootBox->registerAction(name, button, [run](brls::View*) {
            run();
            return true;
        }, false, repeat);
    };
    // Cima/baixo: canal ao vivo, volume em filme/episódio.
    action("Acima", brls::BUTTON_UP, [this]() { isLive ? playNeighbor(-1) : changeVolume(10); }, !isLive);
    action("Abaixo", brls::BUTTON_DOWN, [this]() { isLive ? playNeighbor(1) : changeVolume(-10); }, !isLive);
    // Ao vivo, A primeiro abre em tela cheia; depois pausa.
    action("Pausar/Continuar", brls::BUTTON_A, [this]() {
        if (isLive && !fullscreen) toggleFullscreen();
        else togglePause();
    });
    action("Voltar 30 s", brls::BUTTON_LEFT, [this]() { seekBy(-30); }, true);
    action("Avançar 30 s", brls::BUTTON_RIGHT, [this]() { seekBy(30); }, true);
    action("Anterior", brls::BUTTON_LB, [this]() { playNeighbor(-1); });
    action("Próximo", brls::BUTTON_RB, [this]() { playNeighbor(1); });
    action("Diminuir volume", brls::BUTTON_LT, [this]() { changeVolume(-10); }, true);
    action("Aumentar volume", brls::BUTTON_RT, [this]() { changeVolume(10); }, true);
    action("Mudo", brls::BUTTON_BACK, [this]() { toggleMute(); });
    action("Opções", brls::BUTTON_X, [this]() { showOptions(); });
    rootBox->registerAction("Voltar", brls::BUTTON_B, [this](brls::View*) {
        handleBack();
        return true;
    });
    rootBox->registerAction("Favoritar", brls::BUTTON_Y, [this](brls::View*) {
        iptv::toggleFavorite(iptv::toFavoriteItem(item));
        controls->toast(iptv::isFavorite(item.id) ? "Adicionado aos favoritos" : "Removido dos favoritos");
        return true;
    });

    promptResumeIfNeeded();
    if (isLive) loadEpg();
}

void PlayerActivity::promptResumeIfNeeded() {
    // Ao vivo não tem "posição" que faça sentido retomar depois.
    if (isLive) {
        playCurrentItem(0);
        return;
    }

    auto progress = iptv::getProgress(item.id);
    // Só oferece continuar se não estiver "quase no fim" (95%) — igual
    // `PlayerView.tsx`, pra não perguntar bobagem bem no final por engano.
    if (!progress || progress->positionSeconds >= progress->durationSeconds * 0.95) {
        playCurrentItem(0);
        return;
    }

    double resumeSeconds = progress->positionSeconds;
    // O dialog não é filho da view da Activity (é um overlay à parte), então
    // sobrevive se o usuário sair da tela (B) antes de escolher um botão —
    // sem o `alive`, o clique chamaria `playCurrentItem` numa Activity já
    // destruída (mesmo motivo de todo outro callback adiado neste arquivo).
    auto aliveFlag = alive;
    // `dialog->open()` chama `Application::pushActivity` — se feito direto
    // daqui, ainda estamos dentro do `onContentAvailable()` desta própria
    // Activity, chamado ANTES dela mesma ser empilhada (ver
    // `Application::pushActivity`: só dá `push_back` na pilha depois de
    // rodar `onContentAvailable()`). Isso fazia o diálogo entrar na pilha
    // primeiro e o player ser empilhado por cima logo em seguida — abrindo
    // "atrás". Adiar um tick garante que o player já esteja na pilha antes.
    brls::delay(1, [this, aliveFlag, resumeSeconds]() {
        if (!*aliveFlag) return;
        brls::Dialog* dialog = new brls::Dialog("Você já assistiu parte disso. Deseja continuar de onde parou?");
        dialog->addButton("Continuar de onde parou", [this, aliveFlag, resumeSeconds]() {
            if (!*aliveFlag) return;
            playCurrentItem(resumeSeconds);
        });
        dialog->addButton("Do início", [this, aliveFlag]() {
            if (!*aliveFlag) return;
            playCurrentItem(0);
        });
        dialog->setCancelable(false);
        dialog->open();
    });
}

void PlayerActivity::playCurrentItem(double startSeconds) {
    playbackStarted = false;
    loadingLabel->setVisibility(brls::Visibility::VISIBLE);
    loadingSpinner->setVisibility(brls::Visibility::VISIBLE);
    errorLabel->setVisibility(brls::Visibility::GONE);

    std::string url = iptv::resolveStreamUrl(auth, item);
    unsigned generation = ++playbackGeneration;
    titleLabel->setText(item.name);

    if (!mpvView->player()->isReady()) {
        showPlaybackError("Não foi possível iniciar o player de vídeo.");
        return;
    }
    if (url.empty()) {
        showPlaybackError("Este item não tem endereço de reprodução.");
        return;
    }

    lastPlaybackUrl = url;
    // Carrega SEMPRE do início: pedir pro mpv já abrir o arquivo direto numa
    // posição (opção `start=` do `loadUrl`) falha silenciosamente com
    // alguns provedores — o stream nunca chega a tocar, sem erro nenhum
    // (confirmado com usuário real: a retomada nunca funcionava, sempre
    // caía pro início). Guarda a posição desejada e só faz o seek de
    // verdade quando o vídeo já está tocando (ver `setOnProgress` acima) —
    // mesmo mecanismo, comprovado, do arrastar a barra de progresso.
    pendingResumeSeconds = startSeconds > 0 ? startSeconds : -1;
    lastKnownDuration = 0;
    controls->setTime(0, 0);
    mpvView->player()->loadUrl(url, 0);
    mpvView->player()->setVolume(volume);
    controls->setState(false, false, mpvView->player()->isMuted());
    mpvView->setReadyToRender(true);

    auto aliveFlag = alive;
    brls::delay(35000, [this, aliveFlag, generation]() {
        if (!*aliveFlag || generation != playbackGeneration || playbackStarted) return;
        if (errorLabel->getVisibility() == brls::Visibility::VISIBLE) return;  // já há um erro específico
        showPlaybackError("Sem resposta do servidor. Pressione B e tente novamente.");
    });
    iptv::recordHistory(iptv::toFavoriteItem(item));
}

void PlayerActivity::showPlaybackError(const std::string& message) {
    loadingLabel->setVisibility(brls::Visibility::GONE);
    loadingSpinner->setVisibility(brls::Visibility::GONE);
    errorLabel->setText(message);
    errorLabel->setVisibility(brls::Visibility::VISIBLE);
}

void PlayerActivity::loadEpg() {
    unsigned request = ++epgRequest;
    if (item.streamId == 0 || auth.mode != iptv::AuthMode::Xtream) {
        epgStatusLabel->setText("Sem informações de programação disponíveis.");
        epgSpinner->setVisibility(brls::Visibility::GONE);
        return;
    }

    epgStatusLabel->setText("Carregando programação...");
    epgSpinner->setVisibility(brls::Visibility::VISIBLE);
    epgListBox->clearViews();

    auto aliveFlag = alive;
    iptv::Credentials creds = auth.credentials;
    long streamId = item.streamId;
    iptv::runData([this, aliveFlag, creds, streamId, request]() {
        iptv::EpgResult result = iptv::getShortEpg(creds, streamId, 10);
        brls::sync([this, aliveFlag, result, request]() {
            if (!*aliveFlag || request != epgRequest) return;
            if (!result.ok) {
                epgStatusLabel->setText("Sem informações de programação disponíveis.");
                epgSpinner->setVisibility(brls::Visibility::GONE);
                return;
            }
            epg = result.listings;
            populateEpgList();
        });
    });
}

void PlayerActivity::populateEpgList() {
    epgSpinner->setVisibility(brls::Visibility::GONE);
    epgListBox->clearViews();

    if (epg.empty()) {
        epgStatusLabel->setText("Sem informações de programação disponíveis.");
        return;
    }
    epgStatusLabel->setText("Programação");

    // Só o que cabe abaixo do vídeo; mais que isso passava por cima dele.
    constexpr size_t kVisibleListings = 4;
    size_t shown = 0;
    for (const auto& listing : epg) {
        if (shown++ >= kVisibleListings) break;
        brls::Box* row = new brls::Box();
        row->setAxis(brls::Axis::ROW);
        row->setPaddingTop(4);
        row->setPaddingBottom(4);

        brls::Label* timeLabel = new brls::Label();
        timeLabel->setFontSize(16);
        timeLabel->setWidth(120);
        timeLabel->setText(formatEpgTime(listing.start) + "-" + formatEpgTime(listing.end));
        row->addView(timeLabel);

        brls::Label* titleRowLabel = new brls::Label();
        titleRowLabel->setFontSize(16);
        titleRowLabel->setGrow(1.0f);
        titleRowLabel->setText(listing.title);
        row->addView(titleRowLabel);

        epgListBox->addView(row);
    }
}

void PlayerActivity::playNeighbor(int step) {
    if (playlist.size() < 2) return;
    auto it = std::find_if(playlist.begin(), playlist.end(),
                           [this](const iptv::CatalogItem& c) { return c.id == item.id; });
    if (it == playlist.end()) return;

    int count = static_cast<int>(playlist.size());
    int next = static_cast<int>(it - playlist.begin()) + step;
    // Canais dão a volta; episódios param no primeiro e no último.
    if (!isLive && (next < 0 || next >= count)) {
        controls->toast(next < 0 ? "Este é o primeiro episódio" : "Este é o último episódio");
        return;
    }
    item = playlist[static_cast<size_t>((next + count) % count)];
    mpvView->player()->stop();
    titleLabel->setText(item.name);
    controls->toast(item.name);
    if (isLive) loadEpg();
    promptResumeIfNeeded();
}

void PlayerActivity::changeVolume(int delta) {
    volume = std::min(130, std::max(0, volume + delta));
    mpvView->player()->setMuted(false);
    mpvView->player()->setVolume(volume);
    iptv::saveVolume(volume);
    controls->toast("Volume " + std::to_string(volume) + "%");
    refreshState();
    controls->show();
}

void PlayerActivity::toggleMute() {
    bool muted = !mpvView->player()->isMuted();
    mpvView->player()->setMuted(muted);
    controls->toast(muted ? "Mudo" : "Volume " + std::to_string(volume) + "%");
    refreshState();
    controls->show();
}

void PlayerActivity::refreshState() {
    iptv::MpvPlayer* player = mpvView->player();
    bool ended = !isLive && player->isEnded();
    controls->setState(playbackStarted && player->isPaused(), playbackStarted && ended, player->isMuted());
}

void PlayerActivity::showOptions() {
    std::vector<std::string> entries = {"Áudio", "Legendas"};
    if (!isLive) entries.push_back("Voltar ao início");
    auto aliveFlag = alive;
    auto* dropdown = new brls::Dropdown(
        "Opções", entries, [](int) {}, 0, [this, aliveFlag](int choice) {
            if (!*aliveFlag) return;
            if (choice == 0) showTrackMenu("audio");
            if (choice == 1) showTrackMenu("sub");
            if (choice == 2) seekTo(0);
        });
    brls::Application::pushActivity(new brls::Activity(dropdown));
}

void PlayerActivity::showTrackMenu(const std::string& type) {
    bool subtitles = type == "sub";
    std::vector<iptv::MediaTrack> tracks = mpvView->player()->tracks(type);
    if (tracks.empty()) {
        controls->toast(subtitles ? "Este vídeo não tem legendas" : "Nenhuma faixa de áudio disponível");
        return;
    }

    std::vector<std::string> names;
    std::vector<int> ids;
    if (subtitles) {
        names.push_back("Desligadas");
        ids.push_back(0);
    }
    int selected = 0;
    for (const auto& track : tracks) {
        if (track.selected) selected = static_cast<int>(ids.size());
        names.push_back(track.label);
        ids.push_back(track.id);
    }

    auto aliveFlag = alive;
    auto* dropdown = new brls::Dropdown(
        subtitles ? "Legendas" : "Áudio", names,
        [this, aliveFlag, type, ids](int choice) {
            if (!*aliveFlag || choice < 0 || choice >= static_cast<int>(ids.size())) return;
            mpvView->player()->selectTrack(type, ids[choice]);
        },
        selected);
    brls::Application::pushActivity(new brls::Activity(dropdown));
}

void PlayerActivity::toggleFullscreen() {
    fullscreen = !fullscreen;
    applyLayout();
}

void PlayerActivity::applyLayout() {
    if (fullscreen) {
        headerBox->setVisibility(brls::Visibility::GONE);
        epgBox->setVisibility(brls::Visibility::GONE);
        videoBox->setWidth(brls::Application::contentWidth);
        videoBox->setHeight(brls::Application::contentHeight);
    } else {
        headerBox->setVisibility(brls::Visibility::VISIBLE);
        epgBox->setVisibility(isLive ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
        videoBox->setWidth(960);
        videoBox->setHeight(540);
    }
}

void PlayerActivity::togglePause() {
    if (!playbackStarted) return;
    iptv::MpvPlayer* player = mpvView->player();
    if (!isLive && player->isEnded()) {
        player->seekAbsolute(0);
        player->setPaused(false);
    } else {
        player->setPaused(!player->isPaused());
    }
    refreshState();
    controls->show();
}

void PlayerActivity::seekBy(double deltaSeconds) {
    if (isLive || !playbackStarted) return;
    mpvView->player()->seek(deltaSeconds);
    if (deltaSeconds < 0 && mpvView->player()->isEnded()) mpvView->player()->setPaused(false);
    controls->toast(deltaSeconds > 0 ? "+30 s" : "-30 s");
    controls->show();
}

void PlayerActivity::seekTo(double fraction) {
    if (isLive || !playbackStarted) return;
    bool ended = mpvView->player()->isEnded();
    mpvView->player()->seekAbsolute(fraction * lastKnownDuration);
    if (ended) mpvView->player()->setPaused(false);
    controls->show();
}

void PlayerActivity::handleBack() {
    if (isLive && fullscreen) {
        fullscreen = false;
        applyLayout();
        return;
    }
    brls::Application::popActivity();
}
