#pragma once

#include <borealis.hpp>
#include <functional>
#include <map>
#include <memory>
#include <vector>

#include "data/catalog_types.hpp"
#include "data/storage.hpp"
#include "ui/kit.hpp"

class RailItem;

// Tela principal: trilho de seções à esquerda, conteúdo à direita e, no
// rodapé, os botões válidos ali.
class CatalogActivity : public brls::Activity {
  public:
    explicit CatalogActivity(iptv::StoredAuth auth);
    ~CatalogActivity() override;

    brls::View* createContentView() override;
    void onContentAvailable() override;
    void onResume() override;

  private:
    enum class Section { Live, Movies, Series, Favorites, History };

    iptv::StoredAuth auth;
    brls::Box* root = nullptr;
    brls::Box* rail = nullptr;
    brls::Box* host = nullptr;
    ui::HintBar* hints = nullptr;
    std::vector<Section> sections;
    std::vector<RailItem*> railItems;
    std::map<Section, brls::Box*> views;
    Section active = Section::Live;
    bool attached = false;
    unsigned switchToken = 0;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    void show(Section section);
    void cycle(int step);
    void updateHints();
    void openSearch();
    void openMenu();
    void confirmExit();
    void confirmLogout();
    void showAbout();
    std::function<void(iptv::CatalogItem, std::vector<iptv::CatalogItem>)> buildOnSelect();
};
