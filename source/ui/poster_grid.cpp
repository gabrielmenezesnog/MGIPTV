#include "ui/poster_grid.hpp"

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <unordered_map>

#include "data/http_client.hpp"
#include "data/storage.hpp"
#include "data/task_queue.hpp"

namespace ui {

namespace {

// Imagens passam por uma fila única (threads próprias estouravam a pilha no
// Switch); o cache em memória evita baixar de novo ao rolar.
std::mutex cacheMutex;
std::unordered_map<std::string, std::string> cache;
size_t cacheBytes = 0;
constexpr size_t kMaxCacheBytes = 24 * 1024 * 1024;

const char* kindIcon(iptv::ContentKind kind) {
    if (kind == iptv::ContentKind::Live) return icon::live;
    if (kind == iptv::ContentKind::Vod) return icon::movie;
    return icon::series;
}

class PosterSlot : public brls::Box {
  public:
    explicit PosterSlot(const GridSpec& spec) : spec(spec) {
        setAxis(brls::Axis::COLUMN);
        setWidth(spec.width);
        setMarginRight(spec.gap);
        setFocusable(true);
        setHideHighlightBackground(true);
        setHighlightPadding(3);
        setHighlightCornerRadius(14);
        // Uma vez só: a capa é reaproveitada na rolagem, e cada reconhecedor a
        // mais abriria a tela de novo no mesmo toque.
        addGestureRecognizer(new brls::TapGestureRecognizer(this));

        card = new brls::Box();
        card->setWidth(spec.width);
        card->setHeight(spec.height);
        card->setCornerRadius(10);
        card->setBackgroundColor(s1());
        card->setClipsToBounds(true);
        card->setAlignItems(brls::AlignItems::CENTER);
        card->setJustifyContent(brls::JustifyContent::CENTER);

        spinner = new Spinner(20);
        spinner->setPositionType(brls::PositionType::ABSOLUTE);
        spinner->setPositionTop(spec.height / 2 - 10);
        spinner->setPositionLeft(spec.width / 2 - 10);
        card->addView(spinner);

        placeholder = new Icon(icon::movie, 40, t3());
        placeholder->setPositionType(brls::PositionType::ABSOLUTE);
        placeholder->setPositionTop(spec.height / 2 - 24);
        placeholder->setPositionLeft(spec.width / 2 - 20);
        card->addView(placeholder);

        image = new brls::Image();
        image->setPositionType(brls::PositionType::ABSOLUTE);
        image->setClipsToBounds(true);
        shape(spec.fit);
        card->addView(image);

        watched = badge(icon::check, ok(), true);
        favorite = badge(icon::heart, danger(), false);

        track = new brls::Rectangle(s3());
        fill = new brls::Rectangle(accent());
        for (brls::Rectangle* bar : {track, fill}) {
            bar->setPositionType(brls::PositionType::ABSOLUTE);
            bar->setPositionTop(spec.height - 12);
            bar->setPositionLeft(8);
            bar->setHeight(4);
            bar->setCornerRadius(2);
            card->addView(bar);
        }
        track->setWidth(spec.width - 16);
        addView(card);

        name = line1("", 16, t2(), spec.width);
        name->setMarginTop(8);
        addView(name);
        if (spec.showRemaining) {
            remaining = line1(" ", 14, t3(), spec.width);
            remaining->setMarginTop(2);
            addView(remaining);
        }
    }

    ~PosterSlot() override { ++*generation; }

    void set(const iptv::CatalogItem& item) {
        clear();
        unsigned wanted = *generation;
        setVisibility(brls::Visibility::VISIBLE);
        name->setText(item.name);
        placeholder->setText(kindIcon(item.kind));
        // Logos de canal aparecem inteiros, mesmo numa grade de pôsteres.
        shape(spec.fit || item.kind == iptv::ContentKind::Live);
        id = item.id;
        updateState(item);

        if (item.logo.empty()) return;
        loading = true;
        show(spinner, true);
        show(placeholder, false);
        std::string url = item.logo;
        auto current = generation;
        auto error = failed;
        image->setImageAsync([url, current, error, wanted](std::function<void(const std::string&, size_t)> finish) {
            std::string cached;
            {
                std::lock_guard<std::mutex> lock(cacheMutex);
                auto it = cache.find(url);
                if (it != cache.end()) cached = it->second;
            }
            if (!cached.empty()) {
                finish(cached, cached.size());
                return;
            }
            iptv::runImage([url, finish, current, error, wanted](bool cancelled) {
                if (cancelled || *current != wanted) {
                    if (*current == wanted) *error = true;
                    finish("", 0);
                    return;
                }
                iptv::HttpResponse response = iptv::httpGetWithTimeout(url, 6L);
                if (response.ok && !response.body.empty()) {
                    std::lock_guard<std::mutex> lock(cacheMutex);
                    if (cacheBytes + response.body.size() > kMaxCacheBytes) {
                        cache.clear();
                        cacheBytes = 0;
                    }
                    if (cache.emplace(url, response.body).second) cacheBytes += response.body.size();
                }
                bool usable = response.ok && !response.body.empty() && *current == wanted;
                if (!usable && *current == wanted) *error = true;
                finish(response.body, usable ? response.body.size() : 0);
            });
        });
    }

    // Selos e progresso: mudam enquanto a capa continua a mesma.
    void updateState(const iptv::CatalogItem& item) {
        show(favorite, iptv::isFavorite(item.id));

        bool seen = iptv::isWatched(item.id);
        double fraction = 0, left = 0;
        if (auto progress = iptv::getProgress(item.id)) {
            fraction = progress->positionSeconds / progress->durationSeconds;
            left = progress->durationSeconds - progress->positionSeconds;
            if (fraction >= 0.9) seen = true;
        }
        bool partial = fraction > 0.02 && fraction < 0.9;
        show(watched, seen && !partial);
        show(track, partial);
        show(fill, partial);
        if (partial) fill->setWidth((spec.width - 16) * static_cast<float>(fraction));
        if (remaining) remaining->setText(partial ? minutesLeft(left) : " ");
    }

    void clear() {
        ++*generation;
        *failed = false;
        loading = false;
        image->clear();
        show(spinner, false);
        show(placeholder, true);
    }

    void draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
              brls::FrameContext* ctx) override {
        if (loading && (image->getTexture() != 0 || *failed)) {
            loading = false;
            show(spinner, false);
            show(placeholder, image->getTexture() == 0);
        }
        Box::draw(vg, x, y, width, height, style, ctx);
    }

    void onFocusGained() override {
        Box::onFocusGained();
        name->setTextColor(t1());
    }

    void onFocusLost() override {
        Box::onFocusLost();
        name->setTextColor(t2());
    }

    void setFavorite(bool value) { show(favorite, value); }

    std::string id;
    size_t position = 0;

  private:
    GridSpec spec;
    brls::Box* card;
    Spinner* spinner;
    Icon* placeholder;
    brls::Image* image;
    brls::Box* watched;
    brls::Box* favorite;
    brls::Rectangle* track;
    brls::Rectangle* fill;
    brls::Label* name;
    brls::Label* remaining = nullptr;
    bool loading = false;
    std::shared_ptr<std::atomic<unsigned>> generation = std::make_shared<std::atomic<unsigned>>(0);
    std::shared_ptr<std::atomic<bool>> failed = std::make_shared<std::atomic<bool>>(false);

    void shape(bool fit) {
        float inset = fit ? 12 : 0;
        image->setPositionTop(inset);
        image->setPositionLeft(inset);
        image->setWidth(spec.width - inset * 2);
        image->setHeight(spec.height - inset * 2);
        image->setScalingType(fit ? brls::ImageScalingType::FIT : brls::ImageScalingType::FILL);
        image->setCornerRadius(fit ? 0 : 10);
    }

    static void show(brls::View* view, bool visible) {
        view->setVisibility(visible ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    }

    brls::Box* badge(const char* glyph, NVGcolor color, bool left) {
        auto* box = new brls::Box();
        box->setPositionType(brls::PositionType::ABSOLUTE);
        box->setPositionTop(8);
        if (left)
            box->setPositionLeft(8);
        else
            box->setPositionRight(8);
        box->setWidth(26);
        box->setHeight(26);
        box->setCornerRadius(13);
        box->setBackgroundColor(nvgRGBA(0, 0, 0, 170));
        box->setAlignItems(brls::AlignItems::CENTER);
        box->setJustifyContent(brls::JustifyContent::CENTER);
        box->addView(new Icon(glyph, 16, color));
        card->addView(box);
        return box;
    }
};

class PosterRow : public brls::RecyclerCell {
  public:
    explicit PosterRow(const GridSpec& spec) {
        setAxis(brls::Axis::ROW);
        setHeight(rowHeight(spec));
        setPadding(6, 0, 0, 6);
        setFocusable(false);
        for (int i = 0; i < spec.columns; i++) {
            auto* slot = new PosterSlot(spec);
            slots.push_back(slot);
            addView(slot);
        }
    }

    static float rowHeight(const GridSpec& spec) { return spec.height + (spec.showRemaining ? 72 : 50); }

    void prepareForReuse() override {
        for (auto* slot : slots) slot->clear();
    }

    std::vector<PosterSlot*> slots;
};

void collectSlots(brls::View* view, std::vector<PosterSlot*>& slots) {
    if (auto* slot = dynamic_cast<PosterSlot*>(view)) {
        slots.push_back(slot);
        return;
    }
    if (auto* box = dynamic_cast<brls::Box*>(view)) {
        for (brls::View* child : box->getChildren()) collectSlots(child, slots);
    }
}

}  // namespace

class PosterGrid::Source : public brls::RecyclerDataSource {
  public:
    explicit Source(PosterGrid* owner) : owner(owner) {}

    int numberOfRows(brls::RecyclerFrame*, int) override {
        int columns = owner->spec.columns;
        return (static_cast<int>(owner->items.size()) + columns - 1) / columns;
    }

    float heightForRow(brls::RecyclerFrame*, brls::IndexPath) override { return PosterRow::rowHeight(owner->spec); }

    brls::RecyclerCell* cellForRow(brls::RecyclerFrame* recycler, brls::IndexPath index) override {
        auto* row = static_cast<PosterRow*>(recycler->dequeueReusableCell("Row"));
        PosterGrid* grid = owner;
        for (int i = 0; i < grid->spec.columns; i++) {
            PosterSlot* slot = row->slots[i];
            size_t position = static_cast<size_t>(index.row) * grid->spec.columns + i;
            if (position >= grid->items.size()) {
                slot->clear();
                slot->setVisibility(brls::Visibility::INVISIBLE);
                continue;
            }
            slot->position = position;
            slot->set(grid->items[position]);
            slot->registerClickAction([grid, position](brls::View*) {
                if (position < grid->items.size() && grid->onSelect) {
                    iptv::CatalogItem item = grid->items[position];
                    grid->onSelect(item);
                }
                return true;
            });
            slot->registerAction("Favoritar", brls::BUTTON_X, [grid, position, slot](brls::View*) {
                if (position >= grid->items.size()) return true;
                iptv::CatalogItem item = grid->items[position];
                iptv::toggleFavorite(iptv::toFavoriteItem(item));
                bool favorite = iptv::isFavorite(item.id);
                slot->setFavorite(favorite);
                toast(favorite ? "Adicionado aos favoritos" : "Removido dos favoritos");
                if (grid->onFavoriteChanged) grid->onFavoriteChanged(item);
                return true;
            });
        }
        return row;
    }

    void didSelectRowAt(brls::RecyclerFrame*, brls::IndexPath) override {}

  private:
    PosterGrid* owner;
};

PosterGrid::PosterGrid(GridSpec spec) : spec(spec) {
    setAxis(brls::Axis::COLUMN);
    setGrow(1.0f);
    buildRecycler();
    pane = new StatusPane();
    addView(pane);
}

void PosterGrid::buildRecycler() {
    recycler = new brls::RecyclerFrame();
    recycler->setGrow(1.0f);
    recycler->setPaddingLeft(18);
    recycler->estimatedRowHeight = PosterRow::rowHeight(spec);
    GridSpec cellSpec = spec;
    recycler->registerCell("Row", [cellSpec]() { return new PosterRow(cellSpec); });
    recycler->setDataSource(new Source(this));
    // Uma RecyclerFrame vazia e visível cria células sem parar (borealis).
    recycler->setVisibility(brls::Visibility::INVISIBLE);
    addView(recycler, 0);
}

void PosterGrid::setSpec(GridSpec next) {
    if (next.columns == spec.columns && next.width == spec.width && next.height == spec.height) return;
    holdFocus();
    removeView(recycler);
    spec = next;
    items.clear();
    buildRecycler();
}

void PosterGrid::holdFocus() {
    if (!focusInside(recycler)) return;
    wantFocus = true;
    pane->loading();
    brls::Application::giveFocus(pane->focusTarget());
}

void PosterGrid::setItems(std::vector<iptv::CatalogItem> next) {
    holdFocus();
    if (focusInside(pane)) wantFocus = true;
    items = std::move(next);
    keepPosition = false;
    pending = true;
}

void PosterGrid::updateItems(std::vector<iptv::CatalogItem> next) {
    if (pending) {
        items = std::move(next);
        return;
    }
    if (items.empty()) {
        setItems(std::move(next));
        return;
    }
    bool same = std::equal(items.begin(), items.end(), next.begin(), next.end(),
                           [](const iptv::CatalogItem& a, const iptv::CatalogItem& b) { return a.id == b.id; });
    items = std::move(next);
    if (same) {
        refresh();
        return;
    }
    keepPosition = true;
    pending = true;
}

void PosterGrid::refresh() {
    std::vector<PosterSlot*> slots;
    collectSlots(recycler, slots);
    for (PosterSlot* slot : slots) {
        if (slot->position < items.size() && slot->id == items[slot->position].id)
            slot->updateState(items[slot->position]);
    }
}

void PosterGrid::showLoading() {
    holdFocus();
    items.clear();
    pending = true;
    pane->loading();
}

void PosterGrid::showMessage(const std::string& glyph, const std::string& title, const std::string& text,
                             const std::string& button, std::function<void()> action, bool isError) {
    holdFocus();
    items.clear();
    pending = true;
    pane->message(glyph, title, text, button, std::move(action), isError);
    if (wantFocus) brls::Application::giveFocus(pane->focusTarget());
}

void PosterGrid::focusContent() {
    if (!items.empty() && !pending) {
        brls::Application::giveFocus(recycler);
        return;
    }
    wantFocus = true;
    if (pane->isShown()) brls::Application::giveFocus(pane->focusTarget());
}

void PosterGrid::draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
                      brls::FrameContext* ctx) {
    // Recarrega só com a view na tela e com o tamanho final.
    if (pending && width > 0) {
        pending = false;
        reload();
    }
    Box::draw(vg, x, y, width, height, style, ctx);
}

void PosterGrid::reload() {
    // O foco é lido aqui, e não quando os itens chegaram: ao voltar de outra
    // tela, a borealis só o devolve depois do `onResume`.
    bool inList = focusInside(recycler);
    auto* focused = inList ? dynamic_cast<PosterSlot*>(brls::Application::getCurrentFocus()) : nullptr;
    bool keep = keepPosition && focused;
    keepPosition = false;

    // A lista da borealis lê fora do vetor ao recarregar vazia: só esconde.
    recycler->setVisibility(items.empty() ? brls::Visibility::INVISIBLE : brls::Visibility::VISIBLE);
    if (items.empty()) {
        if (inList) brls::Application::giveFocus(pane->focusTarget());
        return;
    }

    size_t target = 0;
    float offset = recycler->getContentOffsetY();
    bool sameRow = false;
    if (keep) {
        auto same = std::find_if(items.begin(), items.end(),
                                 [focused](const iptv::CatalogItem& item) { return item.id == focused->id; });
        target = same != items.end() ? static_cast<size_t>(same - items.begin())
                                     : std::min(focused->position, items.size() - 1);
        sameRow = target / spec.columns == focused->position / spec.columns;
    }
    recycler->setDefaultCellFocus(brls::IndexPath(0, target / spec.columns));
    recycler->reloadData();
    bool grab = wantFocus && focusInside(this);
    pane->hide();
    wantFocus = false;

    // Continuando na mesma linha, a lista não rola um pixel.
    if (sameRow) recycler->setContentOffsetY(offset, false);
    if (keep) {
        std::vector<PosterSlot*> slots;
        collectSlots(recycler, slots);
        for (PosterSlot* slot : slots) {
            if (slot->position == target && slot->id == items[target].id) {
                brls::Application::giveFocus(slot);
                return;
            }
        }
    }
    if (grab || inList) brls::Application::giveFocus(recycler);
}

brls::View* PosterGrid::getDefaultFocus() {
    if (pane->isShown()) return pane->getDefaultFocus();
    return Box::getDefaultFocus();
}

}  // namespace ui
