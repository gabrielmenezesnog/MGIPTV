#pragma once

#include <borealis.hpp>
#include <functional>
#include <vector>

#include "data/catalog_types.hpp"
#include "data/storage.hpp"
#include "ui/poster_grid.hpp"

// Favoritos ou Histórico, em grade, com filtro por tipo.
class LocalListContentView : public brls::Box {
  public:
    using OnSelect = std::function<void(iptv::CatalogItem, std::vector<iptv::CatalogItem>)>;

    LocalListContentView(bool history, OnSelect onSelect);
    void reload();
    brls::View* getDefaultFocus() override;

  private:
    bool history;
    OnSelect onSelect;
    int filter = 0;  // 0 = tudo, 1 = ao vivo, 2 = filmes, 3 = séries
    std::vector<iptv::CatalogItem> all;

    brls::Box* chips = nullptr;
    std::vector<ui::Button*> filterButtons;
    ui::Button* clearButton = nullptr;
    ui::PosterGrid* grid = nullptr;

    static bool matches(const iptv::CatalogItem& item, int filter);
    void applyFilter(int filter);
    void cycleFilter(int step);
    void confirmClear();
    void removeFocused();
};
