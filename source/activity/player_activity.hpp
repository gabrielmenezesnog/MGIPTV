#pragma once

#include <borealis.hpp>
#include <memory>
#include <vector>

#include "data/catalog_types.hpp"
#include "data/storage.hpp"
#include "data/xtream_client.hpp"
#include "ui/kit.hpp"

class MpvView;
class PlayerControls;

// Player em tela cheia. Ao vivo: Cima/Baixo trocam de canal; filme/episódio:
// volume. Retoma sozinho de onde parou.
class PlayerActivity : public brls::Activity {
  public:
    PlayerActivity(iptv::StoredAuth auth, iptv::CatalogItem item, std::vector<iptv::CatalogItem> playlist,
                   bool fromStart = false);
    ~PlayerActivity() override;

    brls::View* createContentView() override;
    void onContentAvailable() override;

  private:
    iptv::StoredAuth auth;
    iptv::CatalogItem item;
    // Canais da categoria, ou episódios da série, para anterior/próximo.
    std::vector<iptv::CatalogItem> playlist;
    bool isLive;
    bool fromStart;

    // Activity não tem deletionToken: flag manual para callbacks adiados.
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    brls::Box* rootBox = nullptr;
    PlayerControls* controls = nullptr;
    MpvView* mpvView = nullptr;
    ui::Spinner* spinner = nullptr;
    ui::StatusPane* errorPane = nullptr;

    int volume = 100;
    double lastPosition = 0;
    double lastKnownDuration = 0;
    double savedPosition = -1;
    double pendingResumeSeconds = -1;
    bool playbackStarted = false;
    // Invalidam respostas/temporizadores do item anterior.
    unsigned playbackGeneration = 0;
    unsigned epgRequest = 0;
    // Depois de trocar de item o provedor pode ainda contar a conexão antiga.
    int retries = 0;
    // Reconexão: provedores derrubam o stream no meio, muitas vezes sem erro.
    int reconnects = 0;          // tentativas desde a última reprodução saudável
    int waitingSeconds = 0;      // esperando o primeiro quadro
    int stalledSeconds = 0;      // tocando, mas a posição não anda
    int healthySeconds = 0;
    double watchedPosition = -1;
    double droppedAt = -1;       // onde o filme/episódio foi cortado da última vez
    int desyncSeconds = 0;
    bool nextDismissed = false;
    int nextCountdown = -1;

    int position() const;  // posição do item na lista, ou -1
    void playCurrentItem(double startSeconds, bool reconnecting = false);
    void watchStream(unsigned generation);  // uma vez por segundo
    void reconnect();
    void resetReconnect();
    // O mpv chegou ao fim porque a conexão caiu, não porque o vídeo acabou.
    bool cutOff() const;
    void resumeAndPlay();
    void showPlaybackError(const std::string& message);
    void onPlaybackError(const std::string& message);
    void onTick(double position, double duration);
    void updateNextCard();
    void saveProgress();
    void loadEpg();
    void loadSeriesPlaylist();
    void refreshChrome();
    void playNeighbor(int step);
    void changeVolume(int delta);
    void toggleMute();
    void toggleFavorite();
    void seekTo(double fraction);
    void refreshState();
    void showOptions();
    void showTrackMenu(const std::string& type);
    void togglePause();
    void seekBy(double deltaSeconds);
};
