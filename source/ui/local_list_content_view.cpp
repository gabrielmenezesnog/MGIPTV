#include "ui/local_list_content_view.hpp"

#include <algorithm>

LocalListContentView::LocalListContentView(bool history, OnSelect onSelect)
    : history(history), onSelect(std::move(onSelect)) {
    setAxis(brls::Axis::COLUMN);

    auto* header = new ui::Header(history ? "Histórico" : "Favoritos");
    if (history) {
        clearButton = new ui::Button(ui::icon::trash, "Limpar", ui::ButtonKind::Chip, [this]() { confirmClear(); });
        header->addAction(clearButton);
    }
    addView(header);

    chips = ui::row();
    chips->setHeight(48);
    chips->setShrink(0);
    chips->setPadding(0, 24, 0, 24);
    const char* names[] = {"Tudo", "Ao Vivo", "Filmes", "Séries"};
    for (int i = 0; i < 4; i++) {
        auto* chip = new ui::Button("", names[i], ui::ButtonKind::Chip, [this, i]() { applyFilter(i); });
        chip->onFocused = [this, i]() { applyFilter(i); };
        chip->setMarginRight(8);
        filterButtons.push_back(chip);
        chips->addView(chip);
    }
    addView(chips);

    grid = new ui::PosterGrid({6, 148, 222, 22, false, history});
    grid->onSelect = [this](const iptv::CatalogItem& item) {
        std::vector<iptv::CatalogItem> channels;
        for (const auto& entry : all) {
            if (entry.kind == iptv::ContentKind::Live) channels.push_back(entry);
        }
        if (this->onSelect) this->onSelect(item, channels);
    };
    // Nos favoritos, desfavoritar tira o item da lista.
    if (!history) grid->onFavoriteChanged = [this](const iptv::CatalogItem&) { reload(); };
    addView(grid);

    for (auto button : {std::make_pair(brls::BUTTON_LB, -1), std::make_pair(brls::BUTTON_RB, 1)}) {
        int step = button.second;
        registerAction("Filtro", button.first, [this, step](brls::View*) {
            cycleFilter(step);
            return true;
        });
    }
    if (history) {
        registerAction("Remover", brls::BUTTON_BACK, [this](brls::View*) {
            removeFocused();
            return true;
        });
    }
    reload();
}

bool LocalListContentView::matches(const iptv::CatalogItem& item, int filter) {
    if (filter == 1) return item.kind == iptv::ContentKind::Live;
    if (filter == 2) return item.kind == iptv::ContentKind::Vod;
    if (filter == 3) return item.kind == iptv::ContentKind::Series || item.kind == iptv::ContentKind::Episode;
    return true;
}

void LocalListContentView::reload() {
    all.clear();
    if (history) {
        for (const auto& entry : iptv::loadHistory()) all.push_back(iptv::fromFavoriteItem(entry));
    } else {
        for (const auto& entry : iptv::loadFavorites()) all.push_back(iptv::fromFavoriteItem(entry));
    }
    for (int i = 1; i < 4; i++) {
        bool any = std::any_of(all.begin(), all.end(), [i](const iptv::CatalogItem& c) { return matches(c, i); });
        filterButtons[i]->setVisibility(any ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    }
    bool empty = all.empty();
    chips->setVisibility(empty ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
    if (clearButton) {
        if (empty && ui::focusInside(clearButton)) brls::Application::giveFocus(grid);
        clearButton->setVisibility(empty ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
    }
    applyFilter(filter);
}

void LocalListContentView::applyFilter(int next) {
    std::vector<iptv::CatalogItem> shown;
    for (const auto& item : all) {
        if (matches(item, next)) shown.push_back(item);
    }
    if (shown.empty() && next != 0 && !all.empty()) {
        applyFilter(0);
        return;
    }
    // O mesmo filtro (voltar de outra tela, remover um item) não volta ao topo.
    bool sameFilter = next == filter;
    filter = next;
    for (int i = 0; i < 4; i++) filterButtons[i]->setSelected(i == filter);
    chips->setLastFocusedView(filterButtons[filter]);

    if (!shown.empty()) {
        if (sameFilter)
            grid->updateItems(shown);
        else
            grid->setItems(shown);
    } else if (history) {
        grid->showMessage(ui::icon::history, "Nada assistido ainda",
                          "O que você assistir aparece aqui, para continuar de onde parou.");
    } else {
        grid->showMessage(ui::icon::heartEmpty, "Nenhum favorito ainda",
                          "Aperte X em qualquer título para guardá-lo aqui.");
    }
}

void LocalListContentView::cycleFilter(int step) {
    if (all.empty()) return;
    int next = filter;
    do {
        next = (next + step + 4) % 4;
    } while (filterButtons[next]->getVisibility() != brls::Visibility::VISIBLE);
    bool inGrid = ui::focusInside(grid);
    applyFilter(next);
    if (inGrid)
        grid->focusContent();
    else
        brls::Application::giveFocus(filterButtons[next]);
}

void LocalListContentView::removeFocused() {
    brls::View* view = brls::Application::getCurrentFocus();
    if (!view || !ui::focusInside(grid)) return;
    // Posição do pôster: linha da célula e coluna dentro dela.
    auto* row = dynamic_cast<brls::RecyclerCell*>(view->getParent());
    if (!row) return;
    const auto& siblings = row->getChildren();
    size_t column = std::find(siblings.begin(), siblings.end(), view) - siblings.begin();
    size_t index = static_cast<size_t>(row->getIndexPath().row) * 6 + column;
    const auto& items = grid->getItems();
    if (index >= items.size()) return;
    iptv::removeHistoryItem(items[index].id);
    ui::toast("Removido do histórico");
    reload();
}

void LocalListContentView::confirmClear() {
    ui::showDialog("Limpar todo o histórico?", "Você também perde o ponto de onde parou.",
                   {{"Cancelar", nullptr},
                    {"Limpar",
                     [this]() {
                         iptv::clearHistory();
                         reload();
                         brls::Application::giveFocus(grid);
                     },
                     ui::ButtonKind::Danger}});
}

brls::View* LocalListContentView::getDefaultFocus() {
    if (getLastFocusedView()) return Box::getDefaultFocus();
    return grid->getDefaultFocus();
}
