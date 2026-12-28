#pragma once

#include <borealis.hpp>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "data/catalog_types.hpp"
#include "data/storage.hpp"
#include "ui/poster_grid.hpp"

// Busca em todo o catálogo, com os resultados separados por tipo.
class SearchActivity : public brls::Activity {
  public:
    SearchActivity(iptv::StoredAuth auth, std::function<void(iptv::CatalogItem, std::vector<iptv::CatalogItem>)> onSelect);
    ~SearchActivity() override;

    brls::View* createContentView() override;
    void onContentAvailable() override;
    void onResume() override;

  private:
    iptv::StoredAuth auth;
    std::function<void(iptv::CatalogItem, std::vector<iptv::CatalogItem>)> onSelect;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    brls::Box* rootBox = nullptr;
    brls::Box* tabsRow = nullptr;
    ui::Button* field = nullptr;
    ui::PosterGrid* grid = nullptr;

    std::vector<std::string> sectionLabels = {"Ao Vivo", "Filmes", "Séries"};
    std::vector<ui::Button*> tabButtons;
    // Só os resultados ficam na memória, nunca o catálogo inteiro.
    std::vector<std::vector<iptv::CatalogItem>> results;
    std::vector<std::string> errors;  // um por seção; vazio = sem erro
    std::string term;
    size_t currentTab = 0;
    size_t finishedSections = 0;
    bool searching = false;
    bool searched = false;

    void openKeyboard();
    void runSearch(const std::string& text);
    void finishSection(size_t section, std::vector<iptv::CatalogItem> matches, const std::string& error);
    void showResults();
    void selectTab(size_t tab);
    void cycleTab(int step);
    void showTab();
};
