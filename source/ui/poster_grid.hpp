#pragma once

#include <borealis.hpp>
#include <functional>
#include <string>
#include <vector>

#include "data/catalog_types.hpp"
#include "ui/kit.hpp"

namespace ui {

struct GridSpec {
    int columns;
    float width, height, gap;
    bool fit;            // logos de canal aparecem inteiros; pôsteres preenchem
    bool showRemaining;  // "Restam N min" sob o nome
};

constexpr GridSpec kPosters{5, 156, 234, 20, false, false};
constexpr GridSpec kChannels{5, 156, 104, 20, true, false};

// Grade de pôsteres com carregamento, vazio e erro embutidos.
class PosterGrid : public brls::Box {
  public:
    explicit PosterGrid(GridSpec spec);

    void setSpec(GridSpec spec);
    void setItems(std::vector<iptv::CatalogItem> items);
    // Troca os itens sem tirar o usuário do lugar: mantém o foco no mesmo título
    // (ou na mesma posição, se ele saiu da lista).
    void updateItems(std::vector<iptv::CatalogItem> items);
    // Só atualiza selos e progresso das capas na tela, sem recarregar a lista.
    void refresh();
    void showLoading();
    void showMessage(const std::string& glyph, const std::string& title, const std::string& text,
                     const std::string& button = "", std::function<void()> action = nullptr, bool isError = false);
    const std::vector<iptv::CatalogItem>& getItems() const { return items; }
    // Entra na grade (ou no botão do aviso) assim que houver o que focar.
    void focusContent();

    std::function<void(const iptv::CatalogItem&)> onSelect;
    std::function<void(const iptv::CatalogItem&)> onFavoriteChanged;

    void draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
              brls::FrameContext* ctx) override;
    brls::View* getDefaultFocus() override;

  private:
    class Source;
    GridSpec spec;
    std::vector<iptv::CatalogItem> items;
    brls::RecyclerFrame* recycler = nullptr;
    StatusPane* pane = nullptr;
    bool pending = false;
    bool wantFocus = false;
    bool keepPosition = false;

    void buildRecycler();
    void holdFocus();
    void reload();
};

}  // namespace ui
