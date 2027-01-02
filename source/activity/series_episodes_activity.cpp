#include "activity/series_episodes_activity.hpp"

#include <algorithm>
#include <cstdlib>

#include "activity/player_activity.hpp"
#include "data/task_queue.hpp"

namespace {

std::string episodeId(const iptv::Episode& episode) { return "series-ep-" + episode.id; }

struct EpisodeState {
    double fraction = 0, left = 0;
    bool watched = false, partial = false;
};

EpisodeState stateOf(const iptv::Episode& episode) {
    EpisodeState state;
    state.watched = iptv::isWatched(episodeId(episode));
    if (auto progress = iptv::getProgress(episodeId(episode))) {
        state.fraction = progress->positionSeconds / progress->durationSeconds;
        state.left = progress->durationSeconds - progress->positionSeconds;
        if (state.fraction >= 0.9) state.watched = true;
        state.partial = state.fraction > 0.02 && state.fraction < 0.9;
    }
    return state;
}

class EpisodeCell : public brls::RecyclerCell {
  public:
    static constexpr float kWidth = 840;

    EpisodeCell() {
        setAxis(brls::Axis::ROW);
        setAlignItems(brls::AlignItems::CENTER);
        setHeight(76);
        setPadding(0, 16, 0, 16);
        setCornerRadius(10);
        setHighlightCornerRadius(14);
        setHideHighlightBackground(true);
        setHighlightPadding(-4);
        setFocusable(true);
        number = ui::line1("", 20, ui::t3(), 56);
        addView(number);
        title = ui::line1("", 18, ui::t1(), 0);
        title->setGrow(1.0f);
        title->setShrink(1.0f);
        addView(title);

        auto* state = ui::row();
        state->setWidth(220);
        state->setShrink(0);
        state->setMarginLeft(16);
        state->setJustifyContent(brls::JustifyContent::FLEX_END);
        bar = new brls::Box();
        bar->setWidth(96);
        bar->setHeight(4);
        bar->setMarginRight(10);
        bar->setBackgroundColor(ui::s3());
        fill = new brls::Rectangle(ui::accent());
        fill->setHeight(4);
        bar->addView(fill);
        state->addView(bar);
        check = new ui::Icon(ui::icon::check, 20, ui::ok());
        check->setMarginRight(8);
        state->addView(check);
        status = ui::label("", 14, ui::t2());
        status->setSingleLine(true);
        state->addView(status);
        addView(state);
    }

    // Cartão 4 px menor que a célula, para separar um episódio do outro.
    void draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
              brls::FrameContext* ctx) override {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y + 4, width, height - 8, 10);
        nvgFillColor(vg, a(ui::s1()));
        nvgFill(vg);
        Box::draw(vg, x, y, width, height, style, ctx);
    }

    void set(const iptv::Episode& episode) {
        EpisodeState state = stateOf(episode);
        number->setText(std::to_string(episode.episodeNum));
        title->setText(episode.title);
        title->setTextColor(state.watched && !state.partial ? ui::t2() : ui::t1());
        auto show = [](brls::View* view, bool visible) {
            view->setVisibility(visible ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
        };
        show(bar, state.partial);
        show(check, state.watched && !state.partial);
        if (state.partial) fill->setWidth(96 * static_cast<float>(state.fraction));
        status->setText(state.partial ? ui::minutesLeft(state.left) : state.watched ? "Assistido" : "");
    }

  private:
    brls::Label* number;
    brls::Label* title;
    brls::Box* bar;
    brls::Rectangle* fill;
    ui::Icon* check;
    brls::Label* status;
};

}  // namespace

std::vector<iptv::CatalogItem> episodePlaylist(const iptv::CatalogItem& series, const iptv::SeriesInfo& info) {
    std::vector<iptv::CatalogItem> playlist;
    for (const auto& season : info.episodesBySeason) {
        for (const auto& episode : season.second) {
            iptv::CatalogItem item;
            item.id = episodeId(episode);
            item.kind = iptv::ContentKind::Episode;
            item.name = series.name + " - " + episode.title;
            item.logo = series.logo;
            item.categoryId = series.categoryId;
            item.categoryName = series.categoryName;
            item.containerExtension = episode.containerExtension;
            item.streamId = std::strtol(episode.id.c_str(), nullptr, 10);
            item.seriesId = series.streamId;
            playlist.push_back(std::move(item));
        }
    }
    return playlist;
}

class SeriesEpisodesActivity::Source : public brls::RecyclerDataSource {
  public:
    explicit Source(SeriesEpisodesActivity* owner) : owner(owner) {}

    int numberOfRows(brls::RecyclerFrame*, int) override {
        const auto& seasons = owner->info.episodesBySeason;
        return owner->season < seasons.size() ? static_cast<int>(seasons[owner->season].second.size()) : 0;
    }

    float heightForRow(brls::RecyclerFrame*, brls::IndexPath) override { return 76; }

    brls::RecyclerCell* cellForRow(brls::RecyclerFrame* recycler, brls::IndexPath index) override {
        auto* cell = static_cast<EpisodeCell*>(recycler->dequeueReusableCell("Episode"));
        if (index.row >= 0 && index.row < numberOfRows(recycler, 0))
            cell->set(owner->info.episodesBySeason[owner->season].second[index.row]);
        return cell;
    }

    void didSelectRowAt(brls::RecyclerFrame*, brls::IndexPath index) override {
        owner->playEpisode(owner->season, index.row);
    }

  private:
    SeriesEpisodesActivity* owner;
};

namespace {

// Desenha a lista e aplica as recargas pendentes, já com o layout pronto.
class Deferred : public brls::Box {
  public:
    std::function<void()> beforeDraw;
    void draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
              brls::FrameContext* ctx) override {
        if (beforeDraw && width > 0) beforeDraw();
        Box::draw(vg, x, y, width, height, style, ctx);
    }
};

}  // namespace

SeriesEpisodesActivity::SeriesEpisodesActivity(iptv::StoredAuth auth, iptv::CatalogItem series)
    : auth(std::move(auth)), series(std::move(series)) {}

SeriesEpisodesActivity::~SeriesEpisodesActivity() {
    *alive = false;
}

brls::View* SeriesEpisodesActivity::createContentView() {
    rootBox = ui::column();
    rootBox->setBackgroundColor(ui::bg());

    auto* body = new brls::Box();
    body->setAxis(brls::Axis::ROW);
    body->setGrow(1.0f);
    body->setPadding(32, 48, 0, 48);

    auto* side = ui::column();
    side->setWidth(264);
    side->setMarginRight(32);

    auto* cover = new brls::Box();
    cover->setWidth(200);
    cover->setHeight(300);
    cover->setCornerRadius(10);
    cover->setBackgroundColor(ui::s1());
    cover->setClipsToBounds(true);
    cover->setAlignItems(brls::AlignItems::CENTER);
    cover->setJustifyContent(brls::JustifyContent::CENTER);
    cover->addView(new ui::Icon(ui::icon::series, 48, ui::t3()));
    auto* image = new brls::Image();
    image->setPositionType(brls::PositionType::ABSOLUTE);
    image->setPositionTop(0);
    image->setPositionLeft(0);
    image->setWidth(200);
    image->setHeight(300);
    image->setScalingType(brls::ImageScalingType::FILL);
    image->setClipsToBounds(true);
    image->setCornerRadius(10);
    cover->addView(image);
    side->addView(cover);
    ui::loadImage(image, series.logo);

    auto* name = ui::line1(series.name, 20, ui::t1(), 264);
    name->setMarginTop(16);
    side->addView(name);
    plot = ui::label("", 14, ui::t2());
    plot->setWidth(264);
    plot->setIsWrapping(true);
    plot->setLineHeight(1.4f);
    plot->setMarginTop(8);
    side->addView(plot);
    resume = new ui::Button(ui::icon::play, "Assistir", ui::ButtonKind::Primary, [this]() {
        size_t target = 0;
        int row = 0;
        std::string text;
        resumeTarget(target, row, text);
        playEpisode(target, row);
    });
    resume->setMarginTop(16);
    resume->setVisibility(brls::Visibility::GONE);
    side->addView(resume);
    body->addView(side);

    auto* main = ui::column();
    main->setGrow(1.0f);
    auto* scroll = new brls::HScrollingFrame();
    scroll->setHeight(52);
    chips = ui::row();
    chips->setPadding(6, 6, 6, 6);
    scroll->setContentView(chips);
    main->addView(scroll);

    auto* area = new Deferred();
    area->setAxis(brls::Axis::COLUMN);
    area->setGrow(1.0f);
    list = new brls::RecyclerFrame();
    list->setGrow(1.0f);
    list->setPadding(6, 24, 6, 6);
    list->estimatedRowHeight = 76;
    list->registerCell("Episode", []() { return new EpisodeCell(); });
    list->setDataSource(new Source(this));
    list->setVisibility(brls::Visibility::INVISIBLE);
    area->addView(list);
    pane = new ui::StatusPane();
    area->addView(pane);
    area->beforeDraw = [this]() {
        if (!pending) return;
        pending = false;
        list->setDefaultCellFocus(brls::IndexPath(0, static_cast<size_t>(focusRow)));
        list->reloadData();
        pane->hide();
        // Na volta de outra tela o foco já foi devolvido a uma célula reciclada.
        if (wantFocus || ui::focusInside(list)) brls::Application::giveFocus(list);
        wantFocus = false;
    };
    main->addView(area);
    body->addView(main);
    rootBox->addView(body);

    auto* hints = new ui::HintBar();
    hints->set({{ui::key::a, "Assistir", nullptr},
                {ui::key::x, "Favoritar série", nullptr},
                {std::string(ui::key::l) + ui::key::r, "Temporada", nullptr},
                {ui::key::b, "Voltar", []() { brls::Application::popActivity(); }}});
    rootBox->addView(hints);
    return rootBox;
}

void SeriesEpisodesActivity::onContentAvailable() {
    auto action = [this](const std::string& name, brls::ControllerButton button, std::function<void()> run) {
        rootBox->registerAction(name, button, [run](brls::View*) {
            run();
            return true;
        });
    };
    action("Voltar", brls::BUTTON_B, []() { brls::Application::popActivity(); });
    action("Favoritar série", brls::BUTTON_X, [this]() {
        iptv::toggleFavorite(iptv::toFavoriteItem(series));
        ui::toast(iptv::isFavorite(series.id) ? "Adicionado aos favoritos" : "Removido dos favoritos");
    });
    action("Temporada anterior", brls::BUTTON_LB, [this]() { cycleSeason(-1); });
    action("Próxima temporada", brls::BUTTON_RB, [this]() { cycleSeason(1); });
    loadEpisodes();
}

void SeriesEpisodesActivity::loadEpisodes() {
    list->setVisibility(brls::Visibility::INVISIBLE);
    pane->loading();
    if (series.streamId == 0 || auth.mode != iptv::AuthMode::Xtream) {
        pane->message(ui::icon::folder, "Sem episódios disponíveis", "");
        return;
    }

    auto aliveFlag = alive;
    iptv::Credentials creds = auth.credentials;
    long seriesId = series.streamId;
    iptv::runData([this, aliveFlag, creds, seriesId]() {
        iptv::SeriesInfoResult result = iptv::getSeriesInfo(creds, seriesId);
        brls::sync([this, aliveFlag, result]() {
            if (!*aliveFlag) return;
            if (!result.ok) {
                pane->message(ui::icon::offline, "Não foi possível carregar", result.error, "Tentar de novo",
                              [this]() { loadEpisodes(); }, true);
                return;
            }
            info = result.info;
            auto& seasons = info.episodesBySeason;
            seasons.erase(std::remove_if(seasons.begin(), seasons.end(),
                                         [](const auto& entry) { return entry.second.empty(); }),
                          seasons.end());
            if (seasons.empty()) {
                pane->message(ui::icon::folder, "Nenhum episódio encontrado", "");
                return;
            }

            std::string synopsis = info.plot;
            if (synopsis.size() > 160) {
                size_t cut = synopsis.rfind(' ', 160);
                synopsis = synopsis.substr(0, cut == std::string::npos ? 0 : cut) + "…";
            }
            plot->setText(synopsis);

            chips->clearViews();
            seasonButtons.clear();
            for (size_t i = 0; i < seasons.size(); i++) {
                auto* chip = new ui::Button("", "Temporada " + seasons[i].first, ui::ButtonKind::Chip,
                                            [this, i]() { showSeason(i, 0); });
                chip->setMarginRight(8);
                seasonButtons.push_back(chip);
                chips->addView(chip);
            }

            size_t target = 0;
            int row = 0;
            std::string text;
            resumeTarget(target, row, text);
            resume->setVisibility(brls::Visibility::VISIBLE);
            updateResume();
            list->setVisibility(brls::Visibility::VISIBLE);
            wantFocus = true;
            showSeason(target, row);
        });
    });
}

void SeriesEpisodesActivity::showSeason(size_t next, int row) {
    if (next >= info.episodesBySeason.size()) return;
    if (ui::focusInside(list)) {
        // A célula focada vai ser reciclada.
        wantFocus = true;
        brls::Application::giveFocus(resume);
    }
    season = next;
    focusRow = row;
    pending = true;
    for (size_t i = 0; i < seasonButtons.size(); i++) seasonButtons[i]->setSelected(i == season);
    chips->setLastFocusedView(seasonButtons[season]);
}

void SeriesEpisodesActivity::cycleSeason(int step) {
    int count = static_cast<int>(info.episodesBySeason.size());
    if (count < 2) return;
    bool inChips = ui::focusInside(chips);
    size_t next = static_cast<size_t>((static_cast<int>(season) + step + count) % count);
    showSeason(next, 0);
    if (inChips)
        brls::Application::giveFocus(seasonButtons[next]);
    else
        wantFocus = true;
}

void SeriesEpisodesActivity::resumeTarget(size_t& outSeason, int& outRow, std::string& label) const {
    const auto& seasons = info.episodesBySeason;
    outSeason = 0;
    outRow = 0;
    auto name = [&](size_t s, int r) {
        return "T" + seasons[s].first + " E" + std::to_string(seasons[s].second[r].episodeNum);
    };

    // O último episódio tocado manda: continuar nele ou ir ao seguinte.
    for (const auto& entry : iptv::loadHistory()) {
        for (size_t s = 0; s < seasons.size(); s++) {
            for (int r = 0; r < static_cast<int>(seasons[s].second.size()); r++) {
                if (episodeId(seasons[s].second[r]) != entry.id) continue;
                EpisodeState state = stateOf(seasons[s].second[r]);
                outSeason = s;
                outRow = r;
                if (!state.watched || state.partial) {
                    label = "Continuar " + name(s, r);
                } else if (r + 1 < static_cast<int>(seasons[s].second.size())) {
                    outRow = r + 1;
                    label = "Assistir " + name(s, outRow);
                } else if (s + 1 < seasons.size()) {
                    outSeason = s + 1;
                    outRow = 0;
                    label = "Assistir " + name(outSeason, 0);
                } else {
                    outSeason = 0;
                    outRow = 0;
                    label = "Rever " + name(0, 0);
                }
                return;
            }
        }
    }
    label = "Assistir " + name(0, 0);
}

void SeriesEpisodesActivity::updateResume() {
    size_t target = 0;
    int row = 0;
    std::string text;
    resumeTarget(target, row, text);
    resume->setText(text);
}

void SeriesEpisodesActivity::onResume() {
    // Ainda carregando: o spinner continua na tela.
    if (info.episodesBySeason.empty() || seasonButtons.empty()) return;
    updateResume();
    size_t target = season;
    int row = focusRow;
    for (const auto& entry : iptv::loadHistory()) {
        bool found = false;
        for (size_t s = 0; s < info.episodesBySeason.size() && !found; s++) {
            const auto& episodes = info.episodesBySeason[s].second;
            for (size_t r = 0; r < episodes.size() && !found; r++) {
                if (episodeId(episodes[r]) == entry.id) {
                    target = s;
                    row = static_cast<int>(r);
                    found = true;
                }
            }
        }
        if (found) break;
    }
    // Mesmo episódio: só atualiza o progresso, sem mexer na rolagem.
    if (target == season && row == focusRow && !pending) {
        refreshCells(list);
        return;
    }
    // A recarga acontece no desenho seguinte, já com o foco devolvido: quem
    // estava na lista volta a ela, quem estava em "Assistir" continua no botão.
    season = target;
    focusRow = row;
    pending = true;
    for (size_t i = 0; i < seasonButtons.size(); i++) seasonButtons[i]->setSelected(i == season);
}

void SeriesEpisodesActivity::refreshCells(brls::View* view) {
    if (auto* cell = dynamic_cast<EpisodeCell*>(view)) {
        const auto& episodes = info.episodesBySeason[season].second;
        int row = cell->getIndexPath().row;
        if (row >= 0 && row < static_cast<int>(episodes.size())) cell->set(episodes[row]);
        return;
    }
    if (auto* box = dynamic_cast<brls::Box*>(view)) {
        for (brls::View* child : box->getChildren()) refreshCells(child);
    }
}

void SeriesEpisodesActivity::playEpisode(size_t s, int row) {
    if (s >= info.episodesBySeason.size()) return;
    const auto& episodes = info.episodesBySeason[s].second;
    if (row < 0 || row >= static_cast<int>(episodes.size())) return;
    // Se nada for para o histórico (o vídeo não abriu), volta neste episódio.
    focusRow = row;
    std::vector<iptv::CatalogItem> playlist = episodePlaylist(series, info);
    std::string wanted = episodeId(episodes[row]);
    for (const auto& item : playlist) {
        if (item.id == wanted) {
            brls::Application::pushActivity(new PlayerActivity(auth, item, playlist));
            return;
        }
    }
}
