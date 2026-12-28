#pragma once

#include <borealis.hpp>
#include <memory>

#include "data/catalog_types.hpp"
#include "data/storage.hpp"
#include "data/xtream_client.hpp"
#include "ui/kit.hpp"

// Ficha do filme antes de tocar (só no modo Xtream).
class MovieInfoActivity : public brls::Activity {
  public:
    MovieInfoActivity(iptv::StoredAuth auth, iptv::CatalogItem item);
    ~MovieInfoActivity() override;

    brls::View* createContentView() override;
    void onContentAvailable() override;
    void onResume() override;

  private:
    iptv::StoredAuth auth;
    iptv::CatalogItem item;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    brls::Box* rootBox = nullptr;
    brls::Label* meta = nullptr;
    ui::Button* playButton = nullptr;
    ui::Button* restartButton = nullptr;
    ui::Button* favoriteButton = nullptr;
    brls::Box* progressRow = nullptr;
    brls::Rectangle* progressFill = nullptr;
    brls::Label* progressLabel = nullptr;
    brls::Box* details = nullptr;
    ui::Spinner* spinner = nullptr;

    void loadInfo();
    void refresh();
    void toggleFavorite();
    void play(bool fromStart);
};
