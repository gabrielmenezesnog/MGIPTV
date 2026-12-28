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
    int desyncSeconds = 0;
    bool nextDismissed = false;
    int nextCountdown = -1;

    int position() const;  // posição do item na lista, ou -1
    void playCurrentItem(double startSeconds);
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
