#pragma once

#include <borealis.hpp>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "data/catalog_types.hpp"
#include "data/storage.hpp"

// Busca — tela dedicada (não um campo no cabeçalho da aba): como Activity
// empilhada, o D-pad não alcança nada fora dela até o usuário apertar B.
//
// Os resultados ficam separados em abas no topo (Ao Vivo/Filmes/Séries):
// esquerda/direita trocam de aba, baixo entra na grade, L/R trocam de qualquer
// lugar da tela e Y faz uma nova busca.
class SearchActivity : public brls::Activity {
  public:
    SearchActivity(iptv::StoredAuth auth, std::function<void(iptv::CatalogItem, std::vector<iptv::CatalogItem>)> onSelect);
    ~SearchActivity() override;

    brls::View* createContentView() override;
    void onContentAvailable() override;

  private:
    class ResultsDataSource : public brls::RecyclerDataSource {
      public:
        explicit ResultsDataSource(SearchActivity* owner) : owner(owner) {}
        int numberOfRows(brls::RecyclerFrame* recycler, int section) override;
        brls::RecyclerCell* cellForRow(brls::RecyclerFrame* recycler, brls::IndexPath index) override;
        brls::RecyclerCell* cellForHeader(brls::RecyclerFrame* recycler, int section) override;
        std::string titleForHeader(brls::RecyclerFrame* recycler, int section) override;
        float heightForHeader(brls::RecyclerFrame* recycler, int section) override;
        void didSelectRowAt(brls::RecyclerFrame* recycler, brls::IndexPath index) override;

      private:
        SearchActivity* owner;
    };

    iptv::StoredAuth auth;
    std::function<void(iptv::CatalogItem, std::vector<iptv::CatalogItem>)> onSelect;

    // Ver `player_activity.hpp`/outras Activities — mesmo motivo: callbacks
    // adiados (async, IME) não podem tocar `this` depois que o usuário sair
    // da tela antes deles rodarem.
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    brls::Box* tabsRow = nullptr;
    brls::Box* statusRow = nullptr;
    brls::Label* statusLabel = nullptr;
    brls::ProgressSpinner* spinner = nullptr;
    brls::RecyclerFrame* resultsRecycler = nullptr;

    std::vector<std::string> sectionLabels = {"Ao Vivo", "Filmes", "Séries"};
    std::vector<brls::Button*> tabButtons;
    // Só os resultados ficam na memória, nunca o catálogo inteiro.
    std::vector<std::vector<iptv::CatalogItem>> results;
    std::vector<std::string> errors;  // um por seção; vazio = sem erro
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
    void updateStatus();
    bool isFocusInside(brls::View* container) const;
};
