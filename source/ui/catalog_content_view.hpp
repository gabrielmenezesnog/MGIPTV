#pragma once

#include <borealis.hpp>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <vector>

#include "data/catalog_repository.hpp"
#include "data/storage.hpp"
#include "ui/poster_grid.hpp"

// Uma seção do catálogo: categorias à esquerda, grade à direita.
class CatalogContentView : public brls::Box {
  public:
    using OnSelect = std::function<void(iptv::CatalogItem, std::vector<iptv::CatalogItem>)>;

    CatalogContentView(iptv::StoredAuth auth, iptv::ContentTab tab, OnSelect onSelect,
                       std::function<void()> onSearch);

    // B: da grade volta às categorias. Falso quando já não há para onde.
    bool back();
    // Atualiza selos e progresso ao voltar de outra tela.
    void refresh();

    brls::View* getDefaultFocus() override;
    void draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
              brls::FrameContext* ctx) override;

  private:
    class Categories;

    iptv::StoredAuth auth;
    iptv::ContentTab tab;
    bool isM3u;
    OnSelect onSelect;

    ui::Header* header = nullptr;
    ui::Button* surprise = nullptr;
    brls::Box* sidebar = nullptr;
    brls::RecyclerFrame* list = nullptr;
    ui::StatusPane* listPane = nullptr;
    ui::PosterGrid* grid = nullptr;

    std::vector<iptv::Category> categories;
    std::vector<iptv::M3uCategory> m3uCache;
    int selected = -1;
    bool failed = false;
    bool listPending = false;
    unsigned focusToken = 0;
    // Pedido atual: os enfileirados e já ultrapassados nem vão à rede.
    std::shared_ptr<std::atomic<unsigned>> request = std::make_shared<std::atomic<unsigned>>(0);
    // Últimas categorias abertas, da mais antiga para a mais nova.
    std::vector<std::pair<std::string, std::vector<iptv::CatalogItem>>> recent;
    std::vector<iptv::CatalogItem> allMovies;

    void loadCategories();
    void showCategories();
    void selectCategory(int index);
    void showItems(const std::vector<iptv::CatalogItem>& items);
    void stepCategory(int step);
    void pickSurprise();
};
