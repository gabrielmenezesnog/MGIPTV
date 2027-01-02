#pragma once

#include <borealis.hpp>
#include <memory>
#include <vector>

#include "data/catalog_types.hpp"
#include "data/storage.hpp"
#include "data/xtream_client.hpp"
#include "ui/kit.hpp"

// Todos os episódios da série, na ordem, para anterior/próximo no player.
std::vector<iptv::CatalogItem> episodePlaylist(const iptv::CatalogItem& series, const iptv::SeriesInfo& info);

// Série: capa e "Continuar" à esquerda, uma temporada por vez à direita.
class SeriesEpisodesActivity : public brls::Activity {
  public:
    SeriesEpisodesActivity(iptv::StoredAuth auth, iptv::CatalogItem series);
    ~SeriesEpisodesActivity() override;

    brls::View* createContentView() override;
    void onContentAvailable() override;
    // Voltando do player: relê o progresso e foca o último episódio tocado.
    void onResume() override;

  private:
    class Source;

    iptv::StoredAuth auth;
    iptv::CatalogItem series;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
    iptv::SeriesInfo info;
    size_t season = 0;
    int focusRow = 0;
    bool pending = false;
    bool wantFocus = false;

    brls::Box* rootBox = nullptr;
    brls::Box* chips = nullptr;
    std::vector<ui::Button*> seasonButtons;
    brls::Label* plot = nullptr;
    ui::Button* resume = nullptr;
    brls::RecyclerFrame* list = nullptr;
    ui::StatusPane* pane = nullptr;

    void loadEpisodes();
    void showSeason(size_t season, int row);
    void cycleSeason(int step);
    // Episódio do botão "Continuar": temporada, linha e rótulo.
    void resumeTarget(size_t& season, int& row, std::string& label) const;
    void updateResume();
    void refreshCells(brls::View* view);
    void playEpisode(size_t season, int row);
};
