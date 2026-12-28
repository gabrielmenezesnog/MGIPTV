#include "ui/catalog_content_view.hpp"

#include <algorithm>
#include <random>

#include "data/task_queue.hpp"
#include "data/xtream_client.hpp"

namespace {

class CategoryCell : public brls::RecyclerCell {
  public:
    CategoryCell() {
        setAxis(brls::Axis::ROW);
        setAlignItems(brls::AlignItems::CENTER);
        setHeight(48);
        setPadding(0, 12, 0, 16);
        setCornerRadius(10);
        setHighlightCornerRadius(14);
        setFocusable(true);
        name = ui::line1("", 16, ui::t2(), 200);
        addView(name);
    }

    void draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
              brls::FrameContext* ctx) override {
        bool selected = isSelected && isSelected(getIndexPath().row);
        if (selected) {
            nvgBeginPath(vg);
            nvgRoundedRect(vg, x, y, width, height, 10);
            nvgFillColor(vg, a(ui::accentSoft()));
            nvgFill(vg);
            nvgBeginPath(vg);
            nvgRoundedRect(vg, x, y + 12, 3, height - 24, 1.5f);
            nvgFillColor(vg, a(ui::accent()));
            nvgFill(vg);
        }
        if (selected != painted) {
            painted = selected;
            name->setTextColor(selected ? ui::accent() : ui::t2());
        }
        Box::draw(vg, x, y, width, height, style, ctx);
    }

    void onFocusGained() override {
        RecyclerCell::onFocusGained();
        if (onFocused) onFocused(getIndexPath().row);
    }

    brls::Label* name;
    std::function<bool(int)> isSelected;
    std::function<void(int)> onFocused;

  private:
    bool painted = false;
};

}  // namespace

class CatalogContentView::Categories : public brls::RecyclerDataSource {
  public:
    explicit Categories(CatalogContentView* owner) : owner(owner) {}

    int numberOfRows(brls::RecyclerFrame*, int) override { return static_cast<int>(owner->categories.size()); }
    float heightForRow(brls::RecyclerFrame*, brls::IndexPath) override { return 48; }

    brls::RecyclerCell* cellForRow(brls::RecyclerFrame* recycler, brls::IndexPath index) override {
        auto* cell = static_cast<CategoryCell*>(recycler->dequeueReusableCell("Category"));
        bool valid = index.row >= 0 && static_cast<size_t>(index.row) < owner->categories.size();
        cell->name->setText(valid ? owner->categories[index.row].name : "");
        CatalogContentView* view = owner;
        cell->isSelected = [view](int row) { return row == view->selected; };
        cell->onFocused = [view](int row) {
            // Carrega quando o foco para na categoria.
            unsigned token = ++view->focusToken;
            std::shared_ptr<std::atomic<unsigned>> alive = view->request;
            view->ptrLock();
            brls::delay(350, [view, token, row]() {
                if (token == view->focusToken) view->selectCategory(row);
                view->ptrUnlock();
            });
        };
        return cell;
    }

    void didSelectRowAt(brls::RecyclerFrame*, brls::IndexPath index) override {
        ++owner->focusToken;
        owner->selectCategory(index.row);
        owner->grid->focusContent();
    }

  private:
    CatalogContentView* owner;
};

CatalogContentView::CatalogContentView(iptv::StoredAuth auth, iptv::ContentTab tab, OnSelect onSelect,
                                       std::function<void()> onSearch)
    : auth(std::move(auth)), tab(tab), isM3u(this->auth.mode == iptv::AuthMode::M3u), onSelect(std::move(onSelect)) {
    setAxis(brls::Axis::COLUMN);

    const char* title = isM3u                             ? "Canais"
                        : tab == iptv::ContentTab::Vod    ? "Filmes"
                        : tab == iptv::ContentTab::Series ? "Séries"
                                                          : "Ao Vivo";
    header = new ui::Header(title);
    if (!isM3u && tab == iptv::ContentTab::Vod) {
        surprise = new ui::Button(ui::icon::dice, "Surpreenda-me", ui::ButtonKind::Chip, [this]() { pickSurprise(); });
        header->addAction(surprise);
    }
    header->addAction(new ui::Button(ui::icon::search, "Buscar", ui::ButtonKind::Chip, std::move(onSearch)));
    addView(header);

    auto* body = new brls::Box();
    body->setAxis(brls::Axis::ROW);
    body->setGrow(1.0f);

    sidebar = ui::column();
    sidebar->setWidth(256);
    sidebar->setPadding(0, 12, 0, 12);
    list = new brls::RecyclerFrame();
    list->setGrow(1.0f);
    list->setPadding(6, 8, 6, 4);
    list->estimatedRowHeight = 48;
    list->registerCell("Category", []() { return new CategoryCell(); });
    list->setDataSource(new Categories(this));
    // Uma RecyclerFrame vazia e visível cria células sem parar (borealis).
    list->setVisibility(brls::Visibility::INVISIBLE);
    sidebar->addView(list);
    listPane = new ui::StatusPane();
    sidebar->addView(listPane);
    body->addView(sidebar);

    grid = new ui::PosterGrid(!isM3u && tab == iptv::ContentTab::Live ? ui::kChannels
                              : isM3u                                 ? ui::kChannels
                                                                      : ui::kPosters);
    grid->onSelect = [this](const iptv::CatalogItem& item) {
        if (this->onSelect) this->onSelect(item, grid->getItems());
    };
    body->addView(grid);
    addView(body);

    for (auto button : {std::make_pair(brls::BUTTON_LB, -1), std::make_pair(brls::BUTTON_RB, 1)}) {
        int step = button.second;
        registerAction("Categoria", button.first, [this, step](brls::View*) {
            stepCategory(step);
            return true;
        });
    }

    loadCategories();
}

void CatalogContentView::loadCategories() {
    listPane->loading();
    grid->showLoading();

    // A view pode sair de cena no meio da busca.
    if (isM3u) {
        std::string m3uUrl = auth.m3uUrl;
        ASYNC_RETAIN
        iptv::runData([ASYNC_TOKEN, m3uUrl]() {
            iptv::M3uCatalogResult result = iptv::fetchM3uCatalog(m3uUrl);
            brls::sync([ASYNC_TOKEN, result]() {
                ASYNC_RELEASE
                if (!result.ok) {
                    listPane->hide();
                    grid->showMessage(ui::icon::offline, "Não foi possível carregar", result.error, "Tentar de novo",
                                      [this]() { loadCategories(); }, true);
                    return;
                }
                m3uCache = result.categories;
                categories.clear();
                for (const auto& category : m3uCache) categories.push_back({category.name, category.name});
                showCategories();
            });
        });
        return;
    }

    iptv::Credentials creds = auth.credentials;
    iptv::ContentTab contentTab = tab;
    ASYNC_RETAIN
    iptv::runData([ASYNC_TOKEN, creds, contentTab]() {
        iptv::CategoriesResult result = iptv::fetchCategories(creds, contentTab);
        brls::sync([ASYNC_TOKEN, result]() {
            ASYNC_RELEASE
            if (!result.ok) {
                listPane->hide();
                grid->showMessage(ui::icon::offline, "Não foi possível carregar", result.error, "Tentar de novo",
                                  [this]() { loadCategories(); }, true);
                return;
            }
            categories = result.categories;
            showCategories();
        });
    });
}

void CatalogContentView::showCategories() {
    if (categories.empty()) {
        listPane->hide();
        grid->showMessage(ui::icon::folder, "Nada por aqui ainda", "Este provedor não enviou categorias.");
        return;
    }
    listPending = true;
    // A grade nunca nasce vazia.
    selectCategory(0);
}

void CatalogContentView::selectCategory(int index) {
    if (index < 0 || index >= static_cast<int>(categories.size())) return;
    // A mesma categoria só recarrega se a última tentativa falhou.
    if (index == selected && !failed) return;
    failed = false;
    selected = index;
    const std::string categoryId = categories[index].id;
    header->setSubtitle(categories[index].name);
    unsigned wanted = ++*request;

    if (isM3u) {
        for (const auto& category : m3uCache) {
            if (category.name == categoryId) {
                showItems(category.channels);
                return;
            }
        }
        showItems({});
        return;
    }

    for (const auto& entry : recent) {
        if (entry.first == categoryId) {
            showItems(entry.second);
            return;
        }
    }

    grid->showLoading();
    iptv::Credentials creds = auth.credentials;
    iptv::ContentTab contentTab = tab;
    std::vector<iptv::Category> categoriesCopy = categories;
    std::shared_ptr<std::atomic<unsigned>> current = request;
    ASYNC_RETAIN
    iptv::runData([ASYNC_TOKEN, creds, contentTab, categoryId, categoriesCopy, current, wanted]() {
        iptv::ItemsResult result;
        if (*current == wanted) result = iptv::fetchItems(creds, contentTab, categoryId, categoriesCopy);
        brls::sync([ASYNC_TOKEN, result, wanted, categoryId]() {
            ASYNC_RELEASE
            if (wanted != *request) return;
            if (!result.ok) {
                failed = true;
                int again = selected;
                grid->showMessage(ui::icon::offline, "Não foi possível carregar", result.error, "Tentar de novo",
                                  [this, again]() {
                                      selectCategory(again);
                                      grid->focusContent();
                                  },
                                  true);
                return;
            }
            recent.push_back({categoryId, result.items});
            if (recent.size() > 3) recent.erase(recent.begin());
            showItems(result.items);
        });
    });
}

void CatalogContentView::showItems(const std::vector<iptv::CatalogItem>& items) {
    header->setSubtitle(categories[selected].name + "  ·  " + std::to_string(items.size()) +
                        (items.size() == 1 ? " título" : " títulos"));
    if (items.empty()) {
        grid->showMessage(ui::icon::folder, "Nada nesta categoria", "Escolha outra categoria à esquerda.");
        return;
    }
    grid->setItems(items);
}

void CatalogContentView::stepCategory(int step) {
    int count = static_cast<int>(categories.size());
    if (count == 0) return;
    bool inList = ui::focusInside(sidebar);
    int next = (std::max(selected, 0) + step + count) % count;
    ++focusToken;
    selectCategory(next);
    if (inList)
        list->selectRowAt(brls::IndexPath(0, static_cast<size_t>(next)), false);
    else
        grid->focusContent();
}

bool CatalogContentView::back() {
    if (!ui::focusInside(grid) || categories.empty()) return false;
    brls::Application::giveFocus(list);
    return true;
}

void CatalogContentView::refresh() {
    if (!grid->getItems().empty()) grid->setItems(std::vector<iptv::CatalogItem>(grid->getItems()));
}

brls::View* CatalogContentView::getDefaultFocus() {
    if (getLastFocusedView()) return Box::getDefaultFocus();
    if (!categories.empty()) return list->getDefaultFocus();
    return grid->getDefaultFocus();
}

void CatalogContentView::draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
                              brls::FrameContext* ctx) {
    if (listPending && width > 0) {
        listPending = false;
        list->setVisibility(brls::Visibility::VISIBLE);
        list->reloadData();
        listPane->hide();
    }
    Box::draw(vg, x, y, width, height, style, ctx);
}

void CatalogContentView::pickSurprise() {
    auto pick = [this]() {
        if (allMovies.empty()) {
            ui::toast("Nenhum filme encontrado para sortear");
            return;
        }
        static std::mt19937 random(std::random_device{}());
        std::uniform_int_distribution<size_t> range(0, allMovies.size() - 1);
        iptv::CatalogItem chosen = allMovies[range(random)];
        if (onSelect) onSelect(chosen, allMovies);
    };
    if (!allMovies.empty()) {
        pick();
        return;
    }

    surprise->setBusy(true);
    iptv::Credentials creds = auth.credentials;
    ASYNC_RETAIN
    iptv::runData([ASYNC_TOKEN, creds, pick]() {
        iptv::ItemsResult result = iptv::fetchItems(creds, iptv::ContentTab::Vod, "", {});
        brls::sync([ASYNC_TOKEN, result, pick]() {
            ASYNC_RELEASE
            surprise->setBusy(false);
            if (!result.ok) {
                ui::toast(result.error);
                return;
            }
            allMovies = result.items;
            // Se o usuário já saiu daqui, não abre o filme por cima.
            if (ui::focusInside(this)) pick();
        });
    });
}
