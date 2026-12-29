#include "activity/player_activity.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <ctime>

#include "activity/series_episodes_activity.hpp"
#include "data/stream_url.hpp"
#include "data/task_queue.hpp"
#include "ui/mpv_view.hpp"
#include "ui/player_controls.hpp"

namespace {

constexpr int kNextCardSeconds = 10;

// Espera antes de cada reconexão. Esgotadas, mostra o erro (de 2,5 a 5 min ao
// todo, conforme o servidor recuse na hora ou fique mudo).
constexpr int kReconnectDelays[] = {1, 2, 4, 8, 10, 15, 20, 30, 30, 30};
constexpr int kMaxReconnects = sizeof(kReconnectDelays) / sizeof(kReconnectDelays[0]);
constexpr int kStallSeconds = 12;           // ao vivo sem avançar
constexpr int kOpenTimeoutSeconds = 35;     // primeira abertura
constexpr int kReconnectTimeoutSeconds = 15;
constexpr int kHealthySeconds = 5;          // tocando isso, a contagem zera
constexpr double kEarlyEndSeconds = 60;     // sobra mínima para ser um corte

std::string formatEpgTime(const std::string& datetime) {
    size_t spacePos = datetime.find(' ');
    if (spacePos != std::string::npos && datetime.size() >= spacePos + 6) {
        std::string timePart = datetime.substr(spacePos + 1, 5);
        if (timePart.size() == 5 && timePart[2] == ':') return timePart;
    }

    // Alguns provedores mandam timestamp Unix cru (só dígitos).
    bool allDigits = !datetime.empty() && std::all_of(datetime.begin(), datetime.end(),
                                                      [](unsigned char c) { return std::isdigit(c); });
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
                               std::vector<iptv::CatalogItem> playlist, bool fromStart)
    : auth(std::move(auth)),
      item(std::move(item)),
      playlist(std::move(playlist)),
      isLive(this->item.kind == iptv::ContentKind::Live),
      fromStart(fromStart) {}

PlayerActivity::~PlayerActivity() {
    *alive = false;
    saveProgress();
    brls::Application::getPlatform()->disableScreenDimming(false);
}

brls::View* PlayerActivity::createContentView() {
    rootBox = new brls::Box();
    rootBox->setFocusable(true);
    rootBox->setHideHighlight(true);
    rootBox->setBackgroundColor(nvgRGB(0, 0, 0));

    mpvView = new MpvView();
    mpvView->setWidth(1280);
    mpvView->setHeight(720);
    mpvView->setOnProgress([this](double position, double duration) { onTick(position, duration); });
    mpvView->setOnBuffering([this](bool buffering) {
        // Antes do primeiro quadro o spinner já está na tela.
        if (!playbackStarted || errorPane->isShown()) return;
        spinner->setVisibility(buffering ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    });
    mpvView->setOnError([this](const std::string& message) { onPlaybackError(message); });
    rootBox->addView(mpvView);

    PlayerControls::Actions actions;
    actions.playPause = [this]() { togglePause(); };
    actions.rewind = [this]() { seekBy(-30); };
    actions.forward = [this]() { seekBy(30); };
    actions.previous = [this]() { playNeighbor(-1); };
    actions.next = [this]() { playNeighbor(1); };
    actions.mute = [this]() { toggleMute(); };
    actions.options = [this]() { showOptions(); };
    actions.favorite = [this]() { toggleFavorite(); };
    actions.cancelNext = [this]() {
        nextDismissed = true;
        controls->hideNextCard();
    };
    actions.seekTo = [this](double fraction) { seekTo(fraction); };
    actions.barVisible = [this](bool visible) { mpvView->player()->setSubtitlesRaised(visible); };
    controls = new PlayerControls(isLive, actions);
    rootBox->addView(controls);

    spinner = new ui::Spinner(56);
    spinner->setPositionType(brls::PositionType::ABSOLUTE);
    spinner->setPositionTop(332);
    spinner->setPositionLeft(612);
    rootBox->addView(spinner);

    errorPane = new ui::StatusPane();
    errorPane->setPositionTop(0);
    errorPane->setBackgroundColor(ui::glass());
    rootBox->addView(errorPane);

    volume = iptv::loadVolume();
    return rootBox;
}

void PlayerActivity::onContentAvailable() {
    // Sem isso o console entra em repouso no meio da reprodução.
    brls::Application::getPlatform()->disableScreenDimming(true, "Reproduzindo vídeo", "MGIPTV");

    auto action = [this](const std::string& name, brls::ControllerButton button, std::function<void()> run,
                         bool repeat = false) {
        rootBox->registerAction(name, button, [run](brls::View*) {
            run();
            return true;
        }, false, repeat);
    };
    action("Acima", brls::BUTTON_UP, [this]() { isLive ? playNeighbor(-1) : changeVolume(10); }, !isLive);
    action("Abaixo", brls::BUTTON_DOWN, [this]() { isLive ? playNeighbor(1) : changeVolume(-10); }, !isLive);
    action("Pausar/Continuar", brls::BUTTON_A, [this]() {
        if (controls->isNextCardShown())
            playNeighbor(1);
        else
            togglePause();
    });
    action("Voltar 30 s", brls::BUTTON_LEFT, [this]() { seekBy(-30); }, true);
    action("Avançar 30 s", brls::BUTTON_RIGHT, [this]() { seekBy(30); }, true);
    action("Anterior", brls::BUTTON_LB, [this]() { playNeighbor(-1); });
    action("Próximo", brls::BUTTON_RB, [this]() { playNeighbor(1); });
    action("Diminuir volume", brls::BUTTON_LT, [this]() { changeVolume(-10); }, true);
    action("Aumentar volume", brls::BUTTON_RT, [this]() { changeVolume(10); }, true);
    action("Mudo", brls::BUTTON_BACK, [this]() { toggleMute(); });
    action("Áudio e legendas", brls::BUTTON_Y, [this]() { showOptions(); });
    action("Favoritar", brls::BUTTON_X, [this]() { toggleFavorite(); });
    action("Controles", brls::BUTTON_START, [this]() { controls->toggle(); });
    action("Voltar", brls::BUTTON_B, [this]() {
        if (controls->isNextCardShown()) {
            nextDismissed = true;
            controls->hideNextCard();
        } else if (controls->isBarShown() && playbackStarted && !mpvView->player()->isPaused() &&
                   !mpvView->player()->isEnded()) {
            controls->hide();
        } else {
            brls::Application::popActivity();
        }
    });

    refreshChrome();
    resumeAndPlay();
    if (isLive)
        loadEpg();
    else if (playlist.empty() && item.kind == iptv::ContentKind::Episode)
        loadSeriesPlaylist();
}

int PlayerActivity::position() const {
    for (size_t i = 0; i < playlist.size(); i++) {
        if (playlist[i].id == item.id) return static_cast<int>(i);
    }
    return -1;
}

void PlayerActivity::refreshChrome() {
    int index = position();
    int count = static_cast<int>(playlist.size());
    bool any = index >= 0 && count > 1;
    controls->setNeighbors(any, isLive || index > 0, isLive || index < count - 1);
    controls->setFavorite(iptv::isFavorite(item.id));

    // "Série - Episódio" vira duas linhas.
    size_t dash = item.name.find(" - ");
    if (item.kind == iptv::ContentKind::Episode && dash != std::string::npos)
        controls->setTitle(item.name.substr(0, dash), item.name.substr(dash + 3));
    else
        controls->setTitle(isLive ? item.categoryName : "", item.name);
}

void PlayerActivity::resumeAndPlay() {
    double resume = 0;
    if (!isLive && !fromStart) {
        auto progress = iptv::getProgress(item.id);
        if (progress && progress->positionSeconds > 5 &&
            progress->positionSeconds < progress->durationSeconds * 0.9)
            resume = progress->positionSeconds;
    }
    fromStart = false;
    playCurrentItem(resume);
    if (resume > 0) controls->toast("Continuando de " + ui::clockTime(resume));
}

void PlayerActivity::playCurrentItem(double startSeconds, bool reconnecting) {
    playbackStarted = false;
    waitingSeconds = stalledSeconds = healthySeconds = 0;
    watchedPosition = -1;
    lastPosition = 0;
    lastKnownDuration = 0;
    savedPosition = -1;
    desyncSeconds = 0;
    spinner->setVisibility(brls::Visibility::VISIBLE);
    if (errorPane->isShown()) {
        brls::Application::giveFocus(rootBox);
        errorPane->hide();
    }
    controls->hideNextCard();

    std::string url = iptv::resolveStreamUrl(auth, item);
    unsigned generation = ++playbackGeneration;

    if (!mpvView->player()->isReady()) {
        showPlaybackError("Não foi possível iniciar o player de vídeo.");
        return;
    }
    if (url.empty()) {
        showPlaybackError("Este item não tem endereço de reprodução.");
        return;
    }

    // Abre sempre do início e só busca a posição salva quando já está tocando:
    // a opção `start=` falha em silêncio com alguns provedores.
    pendingResumeSeconds = startSeconds > 0 ? startSeconds : -1;
    controls->setTime(0, 0);
    mpvView->player()->loadUrl(url, 0);
    mpvView->player()->setVolume(volume);
    controls->setState(false, false, mpvView->player()->isMuted());
    mpvView->setReadyToRender(true);
    controls->show();

    watchStream(generation);
    if (!reconnecting) iptv::recordHistory(iptv::toFavoriteItem(item));
}

void PlayerActivity::watchStream(unsigned generation) {
    auto aliveFlag = alive;
    brls::delay(1000, [this, aliveFlag, generation]() {
        if (!*aliveFlag || generation != playbackGeneration || errorPane->isShown()) return;
        iptv::MpvPlayer* player = mpvView->player();
        if (!playbackStarted) {
            int limit = reconnects > 0 ? kReconnectTimeoutSeconds : kOpenTimeoutSeconds;
            if (++waitingSeconds >= limit) {
                if (reconnects > 0)
                    reconnect();
                else
                    showPlaybackError("Sem resposta do servidor.");
                return;
            }
        } else if (cutOff()) {
            reconnect();
            return;
        } else if (!player->isEnded()) {
            double now = player->getPositionSeconds();
            bool moved = now >= 0 && std::fabs(now - watchedPosition) > 0.1;
            watchedPosition = now;
            stalledSeconds = moved || player->isPaused() ? 0 : stalledSeconds + 1;
            if (moved && ++healthySeconds >= kHealthySeconds) reconnects = 0;
            // Filme parado é só rede lenta: quem encerra é o mpv.
            if (isLive && stalledSeconds >= kStallSeconds) {
                reconnect();
                return;
            }
        }
        watchStream(generation);
    });
}

void PlayerActivity::reconnect() {
    // Se ainda nem tinha voltado a tocar, mantém o ponto da tentativa anterior.
    double resume = !playbackStarted ? pendingResumeSeconds : isLive ? -1 : lastPosition;
    if (playbackStarted && !isLive) {
        droppedAt = lastPosition;
        saveProgress();
    }
    if (reconnects >= kMaxReconnects) {
        pendingResumeSeconds = resume;
        playbackStarted = false;
        mpvView->player()->stop();
        showPlaybackError("O sinal caiu e não voltou. Verifique a internet ou tente mais tarde.");
        return;
    }
    int delay = kReconnectDelays[reconnects++];
    pendingResumeSeconds = resume;
    playbackStarted = false;
    unsigned generation = ++playbackGeneration;
    mpvView->player()->stop();
    spinner->setVisibility(brls::Visibility::VISIBLE);
    controls->hideNextCard();
    controls->setState(false, false, mpvView->player()->isMuted());
    controls->setNotice("Sinal caiu. Reconectando (" + std::to_string(reconnects) + " de " +
                        std::to_string(kMaxReconnects) + ")");
    auto aliveFlag = alive;
    brls::delay(delay * 1000, [this, aliveFlag, generation, resume]() {
        if (*aliveFlag && generation == playbackGeneration) playCurrentItem(resume, true);
    });
}

void PlayerActivity::resetReconnect() {
    reconnects = 0;
    droppedAt = -1;
    controls->setNotice("");
}

bool PlayerActivity::cutOff() const {
    if (!mpvView->player()->isEnded()) return false;
    if (isLive) return true;  // ao vivo não tem fim
    // Cortar duas vezes no mesmo ponto quer dizer que o arquivo acaba ali.
    return lastKnownDuration > 0 && lastKnownDuration - lastPosition > kEarlyEndSeconds &&
           std::fabs(lastPosition - droppedAt) > 5;
}

void PlayerActivity::onPlaybackError(const std::string& message) {
    // Caiu no meio, ou uma reconexão falhou: tenta de novo sozinho.
    if (playbackStarted || reconnects > 0) {
        reconnect();
        return;
    }
    if (retries > 0) {
        retries--;
        unsigned generation = playbackGeneration;
        double resume = pendingResumeSeconds;
        auto aliveFlag = alive;
        brls::delay(2000, [this, aliveFlag, generation, resume]() {
            if (*aliveFlag && generation == playbackGeneration) playCurrentItem(resume);
        });
        return;
    }
    showPlaybackError(message);
}

void PlayerActivity::showPlaybackError(const std::string& message) {
    spinner->setVisibility(brls::Visibility::GONE);
    controls->hideNextCard();
    controls->setNotice("");
    double resume = playbackStarted && !isLive ? lastPosition : pendingResumeSeconds;
    errorPane->message(ui::icon::error, "Não foi possível reproduzir", message, "Tentar de novo",
                       [this, resume]() {
                           resetReconnect();
                           playCurrentItem(resume);
                       }, true);
    brls::Application::giveFocus(errorPane->focusTarget());
}

void PlayerActivity::onTick(double current, double duration) {
    iptv::MpvPlayer* player = mpvView->player();
    if (!playbackStarted) {
        playbackStarted = true;
        retries = 0;
        spinner->setVisibility(brls::Visibility::GONE);
        controls->setNotice("");
        if (errorPane->isShown()) {
            brls::Application::giveFocus(rootBox);
            errorPane->hide();
        }
        // Só com o stream tocando a busca da posição salva é confiável.
        if (pendingResumeSeconds > 0) {
            player->seekAbsolute(pendingResumeSeconds);
            current = pendingResumeSeconds;
            pendingResumeSeconds = -1;
        }
        controls->show();
    }
    lastPosition = current;
    lastKnownDuration = duration;
    controls->setTime(current, duration);
    refreshState();

    if (isLive || duration <= 0) return;
    if (savedPosition < 0 || std::fabs(current - savedPosition) >= 10) saveProgress();

    // Rede de segurança: se o vídeo ficar muito atrás do áudio, realinha.
    desyncSeconds = std::fabs(player->getAvSyncSeconds()) > 3 && !player->isPaused() ? desyncSeconds + 1 : 0;
    if (desyncSeconds >= 5) {
        desyncSeconds = 0;
        player->seekAbsolute(current);
    }
    updateNextCard();
}

void PlayerActivity::updateNextCard() {
    // Um corte de conexão não pode pular para o próximo episódio.
    if (item.kind != iptv::ContentKind::Episode || nextDismissed || cutOff()) return;
    int index = position();
    if (index < 0 || index + 1 >= static_cast<int>(playlist.size())) return;
    bool ended = mpvView->player()->isEnded();
    if (!ended && (lastKnownDuration < 60 || lastKnownDuration - lastPosition > 20)) {
        nextCountdown = -1;
        controls->hideNextCard();
        return;
    }
    if (nextCountdown < 0) nextCountdown = kNextCardSeconds;
    if (nextCountdown == 0) {
        playNeighbor(1);
        return;
    }
    const std::string& name = playlist[index + 1].name;
    size_t dash = name.find(" - ");
    controls->showNextCard(dash == std::string::npos ? name : name.substr(dash + 3), nextCountdown);
    // No último quadro o progresso não avança, mas o relógio do aviso sim.
    if (ended || !mpvView->player()->isPaused()) nextCountdown--;
}

void PlayerActivity::saveProgress() {
    if (isLive || !playbackStarted || lastKnownDuration <= 0) return;
    savedPosition = lastPosition;
    iptv::updateProgress(item.id, lastPosition, lastKnownDuration);
}

void PlayerActivity::loadEpg() {
    unsigned request = ++epgRequest;
    controls->setProgramme(item.name, "");
    if (item.streamId == 0 || auth.mode != iptv::AuthMode::Xtream) return;

    auto aliveFlag = alive;
    iptv::Credentials creds = auth.credentials;
    long streamId = item.streamId;
    iptv::runData([this, aliveFlag, creds, streamId, request]() {
        iptv::EpgResult result = iptv::getShortEpg(creds, streamId, 4);
        brls::sync([this, aliveFlag, result, request]() {
            if (!*aliveFlag || request != epgRequest || !result.ok || result.listings.empty()) return;
            size_t current = 0;
            for (size_t i = 0; i < result.listings.size(); i++) {
                if (result.listings[i].nowPlaying) current = i;
            }
            const auto& now = result.listings[current];
            std::string next;
            if (current + 1 < result.listings.size()) {
                const auto& following = result.listings[current + 1];
                next = "A seguir, " + formatEpgTime(following.start) + ": " + following.title;
            }
            controls->setProgramme("Agora: " + now.title, next);
        });
    });
}

// Episódio aberto pelo Histórico ou Favoritos chega sem lista.
void PlayerActivity::loadSeriesPlaylist() {
    if (item.seriesId == 0 || auth.mode != iptv::AuthMode::Xtream) return;
    auto aliveFlag = alive;
    iptv::Credentials creds = auth.credentials;
    iptv::CatalogItem series;
    series.streamId = item.seriesId;
    series.name = item.name.substr(0, item.name.find(" - "));
    series.logo = item.logo;
    series.categoryName = item.categoryName;
    iptv::runData([this, aliveFlag, creds, series]() {
        iptv::SeriesInfoResult result = iptv::getSeriesInfo(creds, series.streamId);
        if (!result.ok) return;
        std::vector<iptv::CatalogItem> episodes = episodePlaylist(series, result.info);
        brls::sync([this, aliveFlag, episodes]() {
            if (!*aliveFlag) return;
            playlist = episodes;
            refreshChrome();
        });
    });
}

void PlayerActivity::playNeighbor(int step) {
    int index = position();
    int count = static_cast<int>(playlist.size());
    if (index < 0 || count < 2) {
        controls->toast(isLive ? "Sem outros canais nesta lista" : "Não há outro episódio nesta lista");
        return;
    }
    int next = index + step;
    // Canais dão a volta; episódios param no primeiro e no último.
    if (!isLive && (next < 0 || next >= count)) {
        controls->toast(next < 0 ? "Este é o primeiro episódio" : "Este é o último episódio");
        return;
    }
    // Aceitar o "A seguir" conta o atual como assistido.
    if (step > 0 && controls->isNextCardShown()) lastPosition = lastKnownDuration;
    saveProgress();
    item = playlist[static_cast<size_t>((next + count) % count)];
    nextDismissed = false;
    nextCountdown = -1;
    retries = 2;
    resetReconnect();
    mpvView->player()->stop();
    refreshChrome();
    size_t dash = item.kind == iptv::ContentKind::Episode ? item.name.find(" - ") : std::string::npos;
    controls->toast(dash == std::string::npos ? item.name : item.name.substr(dash + 3));
    if (isLive) loadEpg();
    resumeAndPlay();
}

void PlayerActivity::changeVolume(int delta) {
    volume = std::min(130, std::max(0, volume + delta));
    mpvView->player()->setMuted(false);
    mpvView->player()->setVolume(volume);
    iptv::saveVolume(volume);
    controls->toast("Volume " + std::to_string(volume) + "%");
    refreshState();
}

void PlayerActivity::toggleMute() {
    bool muted = !mpvView->player()->isMuted();
    mpvView->player()->setMuted(muted);
    controls->toast(muted ? "Mudo" : "Volume " + std::to_string(volume) + "%");
    refreshState();
}

void PlayerActivity::toggleFavorite() {
    iptv::toggleFavorite(iptv::toFavoriteItem(item));
    bool favorite = iptv::isFavorite(item.id);
    controls->setFavorite(favorite);
    controls->toast(favorite ? "Adicionado aos favoritos" : "Removido dos favoritos");
    controls->show();
}

void PlayerActivity::refreshState() {
    iptv::MpvPlayer* player = mpvView->player();
    // Corte de conexão deixa o mpv pausado no fim: não é pausa nem fim.
    bool atEnd = player->isEnded();
    bool ended = atEnd && !cutOff();
    controls->setState(playbackStarted && player->isPaused() && !atEnd, playbackStarted && ended, player->isMuted());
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

void PlayerActivity::togglePause() {
    if (!playbackStarted) return;
    iptv::MpvPlayer* player = mpvView->player();
    if (!isLive && player->isEnded()) {
        player->seekAbsolute(0);
        player->setPaused(false);
    } else {
        player->setPaused(!player->isPaused());
        if (player->isPaused()) saveProgress();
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
