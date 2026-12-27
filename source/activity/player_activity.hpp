#pragma once

#include <borealis.hpp>
#include <memory>
#include <vector>

#include "data/catalog_types.hpp"
#include "data/storage.hpp"
#include "data/xtream_client.hpp"

class MpvView;
class PlayerControls;

// Player — porte de `PlayerView.tsx`. Canal ao vivo abre pequeno com a
// programação completa embaixo (Cima/Baixo trocam de canal, A alterna tela
// cheia); filme/episódio vai direto pra tela cheia. Mesmo comportamento já
// portado 3x (Android, web, Roku).
class PlayerActivity : public brls::Activity {
  public:
    PlayerActivity(iptv::StoredAuth auth, iptv::CatalogItem item, std::vector<iptv::CatalogItem> playlist);
    ~PlayerActivity() override;

    brls::View* createContentView() override;
    void onContentAvailable() override;

  private:
    iptv::StoredAuth auth;
    iptv::CatalogItem item;
    // Canais da categoria, ou episódios da série, para anterior/próximo.
    std::vector<iptv::CatalogItem> playlist;
    bool isLive;
    bool fullscreen;
    std::vector<iptv::EpgListing> epg;

    // Ver `catalog_content_view.cpp` — mesmo motivo: Activity não tem o
    // mecanismo de deletionToken de View, então usamos um flag manual pra
    // não tocar `this` se o usuário sair da tela antes da EPG responder.
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    brls::Box* rootBox = nullptr;
    brls::Box* headerBox = nullptr;
    brls::Label* titleLabel = nullptr;
    brls::Label* hintLabel = nullptr;
    PlayerControls* controls = nullptr;
    int volume = 100;
    double lastKnownDuration = 0;
    brls::Box* videoBox = nullptr;
    MpvView* mpvView = nullptr;
    brls::Label* loadingLabel = nullptr;
    brls::ProgressSpinner* loadingSpinner = nullptr;
    brls::Label* errorLabel = nullptr;
    bool playbackStarted = false;
    // Invalidam respostas/temporizadores do canal anterior ao zapear.
    unsigned playbackGeneration = 0;
    unsigned epgRequest = 0;
    std::string lastPlaybackUrl;
    // >0 enquanto uma retomada está pendente — só aplicada (via seek, não
    // via abrir o arquivo já numa posição) quando o vídeo realmente começa
    // a tocar. Ver `playCurrentItem`/`setOnProgress` pro porquê.
    double pendingResumeSeconds = -1;
    brls::Box* epgBox = nullptr;
    brls::Label* epgStatusLabel = nullptr;
    brls::ProgressSpinner* epgSpinner = nullptr;
    brls::Box* epgListBox = nullptr;

    void promptResumeIfNeeded();
    void playCurrentItem(double startSeconds);
    void showPlaybackError(const std::string& message);
    void loadEpg();
    void populateEpgList();
    void playNeighbor(int step);
    void changeVolume(int delta);
    void toggleMute();
    void seekTo(double fraction);
    void refreshState();
    void showOptions();
    void showTrackMenu(const std::string& type);
    void toggleFullscreen();
    void togglePause();
    void seekBy(double deltaSeconds);
    void applyLayout();
    void handleBack();
};
