#include <cstdlib>
#include "activity/series_episodes_activity.hpp"

#include "activity/player_activity.hpp"
#include "data/storage.hpp"
#include "data/task_queue.hpp"

#include <algorithm>
#include "ui/list_cell.hpp"

SeriesEpisodesActivity::SeriesEpisodesActivity(iptv::StoredAuth auth, iptv::CatalogItem series)
    : auth(std::move(auth)), series(std::move(series)) {}

SeriesEpisodesActivity::~SeriesEpisodesActivity() {
    *alive = false;
}

brls::View* SeriesEpisodesActivity::createContentView() {
    rootBox = new brls::Box();
    // Focável enquanto carrega (ou em erro), senão o B não funciona.
    rootBox->setFocusable(true);
    rootBox->setAxis(brls::Axis::COLUMN);
    rootBox->setPadding(30, 60, 30, 60);

    // Título + legenda na mesma linha — economiza espaço vertical pra lista
    // de episódios (era uma linha inteira só pra legenda antes).
    brls::Box* titleRow = new brls::Box();
    titleRow->setAxis(brls::Axis::ROW);
    titleRow->setAlignItems(brls::AlignItems::FLEX_END);
    titleRow->setMarginBottom(16);

    brls::Label* titleLabel = new brls::Label();
    titleLabel->setFontSize(28);
    titleLabel->setText(series.name);
    titleRow->addView(titleLabel);

    brls::Label* hintLabel = new brls::Label();
    hintLabel->setFontSize(16);
    hintLabel->setText("A: assistir episódio   Y: favoritar série   B: voltar");
    hintLabel->setMarginLeft(20);
    titleRow->addView(hintLabel);

    rootBox->addView(titleRow);

    brls::Box* statusRow = new brls::Box();
    statusRow->setAxis(brls::Axis::ROW);
    statusRow->setAlignItems(brls::AlignItems::CENTER);

    statusSpinner = new brls::ProgressSpinner();
    statusSpinner->setWidth(20);
    statusSpinner->setHeight(20);
    statusSpinner->setMarginRight(10);
    statusRow->addView(statusSpinner);

    statusLabel = new brls::Label();
    statusLabel->setFontSize(18);
    statusLabel->setText("Carregando episódios...");
    statusRow->addView(statusLabel);
    rootBox->addView(statusRow);

    episodesRecycler = new brls::RecyclerFrame();
    episodesRecycler->setGrow(1.0f);
    episodesRecycler->setPaddingRight(20);
    episodesRecycler->estimatedRowHeight = 50;
    episodesRecycler->registerCell("Cell", []() { return ListCell::create(); });
    episodesRecycler->setDataSource(new EpisodesDataSource(this));
    rootBox->addView(episodesRecycler);

    return rootBox;
}

void SeriesEpisodesActivity::onContentAvailable() {
    rootBox->registerAction("Voltar", brls::BUTTON_B, [](brls::View*) {
        brls::Application::popActivity();
        return true;
    });
    rootBox->registerAction("Favoritar série", brls::BUTTON_Y, [this](brls::View*) {
        iptv::toggleFavorite(iptv::toFavoriteItem(series));
        return true;
    });
    loadEpisodes();
}

void SeriesEpisodesActivity::loadEpisodes() {
    if (series.streamId == 0 || auth.mode != iptv::AuthMode::Xtream) {
        statusLabel->setText("Sem episódios disponíveis.");
        statusSpinner->setVisibility(brls::Visibility::GONE);
        return;
    }

    auto aliveFlag = alive;
    iptv::Credentials creds = auth.credentials;
    long seriesId = series.streamId;
    iptv::runData([this, aliveFlag, creds, seriesId]() {
        iptv::SeriesInfoResult result = iptv::getSeriesInfo(creds, seriesId);
        brls::sync([this, aliveFlag, result]() {
            if (!*aliveFlag) return;

            statusSpinner->setVisibility(brls::Visibility::GONE);
            if (!result.ok) {
                statusLabel->setText(result.error);
                return;
            }
            info = result.info;
            auto& seasons = info.episodesBySeason;
            seasons.erase(std::remove_if(seasons.begin(), seasons.end(),
                                          [](const auto& season) { return season.second.empty(); }),
                          seasons.end());
            if (info.episodesBySeason.empty()) {
                statusLabel->setText("Nenhum episódio encontrado.");
                return;
            }
            statusLabel->setVisibility(brls::Visibility::GONE);
            episodesRecycler->reloadData();
            // Sem isso, o foco fica "preso" em nada: quando a Activity foi
            // criada a lista ainda não tinha nenhuma célula (dados só
            // chegam depois, via rede), então não havia o que focar ainda.
            brls::Application::giveFocus(episodesRecycler);
        });
    });
}

void SeriesEpisodesActivity::playEpisode(const iptv::Episode& ep) {
    // Todos os episódios, na ordem da tela, para anterior/próximo no player.
    std::vector<iptv::CatalogItem> playlist;
    iptv::CatalogItem chosen;
    for (const auto& season : info.episodesBySeason) {
        for (const auto& episode : season.second) {
            iptv::CatalogItem item;
            item.id = "series-ep-" + episode.id;
            item.kind = iptv::ContentKind::Episode;
            item.name = series.name + " - " + episode.title;
            item.logo = series.logo;
            item.categoryId = series.categoryId;
            item.categoryName = series.categoryName;
            item.containerExtension = episode.containerExtension;
            item.streamId = std::strtol(episode.id.c_str(), nullptr, 10);
            if (episode.id == ep.id) chosen = item;
            playlist.push_back(std::move(item));
        }
    }
    if (chosen.id.empty()) return;
    brls::Application::pushActivity(new PlayerActivity(auth, chosen, playlist));
}

// EpisodesDataSource

int SeriesEpisodesActivity::EpisodesDataSource::numberOfSections(brls::RecyclerFrame*) {
    return static_cast<int>(owner->info.episodesBySeason.size());
}

int SeriesEpisodesActivity::EpisodesDataSource::numberOfRows(brls::RecyclerFrame*, int section) {
    if (section < 0 || static_cast<size_t>(section) >= owner->info.episodesBySeason.size()) return 0;
    return static_cast<int>(owner->info.episodesBySeason[section].second.size());
}

std::string SeriesEpisodesActivity::EpisodesDataSource::titleForHeader(brls::RecyclerFrame*, int section) {
    if (section < 0 || static_cast<size_t>(section) >= owner->info.episodesBySeason.size()) return "";
    return "Temporada " + owner->info.episodesBySeason[section].first;
}

float SeriesEpisodesActivity::EpisodesDataSource::heightForHeader(brls::RecyclerFrame*, int) {
    return 44;
}

brls::RecyclerCell* SeriesEpisodesActivity::EpisodesDataSource::cellForRow(brls::RecyclerFrame* recycler,
                                                                            brls::IndexPath index) {
    ListCell* cell = (ListCell*)recycler->dequeueReusableCell("Cell");
    const auto& seasons = owner->info.episodesBySeason;
    if (index.section < 0 || static_cast<size_t>(index.section) >= seasons.size() || index.row < 0 ||
        static_cast<size_t>(index.row) >= seasons[index.section].second.size()) {
        cell->title->setText("");
        return cell;
    }
    const iptv::Episode& ep = seasons[index.section].second[index.row];
    std::string title = std::to_string(ep.episodeNum) + ". " + ep.title;
    // Mesmo id que `playEpisode()` grava no histórico — se existe progresso
    // salvo, o episódio já foi assistido (ao menos iniciado) antes.
    if (iptv::getProgress("series-ep-" + ep.id).has_value()) {
        title += "  (Assistido)";
    }
    cell->title->setText(title);
    return cell;
}

void SeriesEpisodesActivity::EpisodesDataSource::didSelectRowAt(brls::RecyclerFrame*, brls::IndexPath index) {
    const auto& seasons = owner->info.episodesBySeason;
    if (index.section < 0 || static_cast<size_t>(index.section) >= seasons.size() || index.row < 0 ||
        static_cast<size_t>(index.row) >= seasons[index.section].second.size()) {
        return;
    }
    owner->playEpisode(seasons[index.section].second[index.row]);
}
