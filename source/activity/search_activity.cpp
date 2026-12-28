#include "activity/search_activity.hpp"

#include <algorithm>

#include "data/catalog_repository.hpp"
#include "data/task_queue.hpp"
#include "data/text_utils.hpp"
#include "data/xtream_client.hpp"

namespace {
constexpr ui::GridSpec kResultPosters{7, 144, 216, 22, false, false};
constexpr ui::GridSpec kResultChannels{7, 144, 100, 22, true, false};
}  // namespace

SearchActivity::SearchActivity(iptv::StoredAuth auth,
                               std::function<void(iptv::CatalogItem, std::vector<iptv::CatalogItem>)> onSelect)
    : auth(std::move(auth)), onSelect(std::move(onSelect)) {
    results.resize(sectionLabels.size());
    errors.resize(sectionLabels.size());
}

SearchActivity::~SearchActivity() {
    *alive = false;
}

brls::View* SearchActivity::createContentView() {
    rootBox = ui::column();
    rootBox->setBackgroundColor(ui::bg());

    auto* body = ui::column();
    body->setGrow(1.0f);
    body->setPadding(24, 48, 0, 48);

    field = new ui::Button(ui::icon::search, "Nome do canal, filme ou série", ui::ButtonKind::Secondary,
                           [this]() { openKeyboard(); });
    field->setWidth(560);
    field->setJustifyContent(brls::JustifyContent::FLEX_START);
    body->addView(field);

    tabsRow = ui::row();
    tabsRow->setHeight(48);
    tabsRow->setMarginTop(8);
    tabsRow->setVisibility(brls::Visibility::INVISIBLE);
    for (size_t i = 0; i < sectionLabels.size(); i++) {
        auto* chip = new ui::Button("", sectionLabels[i], ui::ButtonKind::Chip, [this, i]() { selectTab(i); });
        chip->onFocused = [this, i]() { selectTab(i); };
        chip->setMarginRight(8);
        tabButtons.push_back(chip);
        tabsRow->addView(chip);
    }
    body->addView(tabsRow);

    grid = new ui::PosterGrid(kResultPosters);
    grid->onSelect = [this](const iptv::CatalogItem& item) {
        if (this->onSelect) this->onSelect(item, grid->getItems());
    };
    body->addView(grid);
    rootBox->addView(body);

    auto* hints = new ui::HintBar();
    hints->set({{ui::key::a, "Abrir", nullptr},
                {ui::key::x, "Favoritar", nullptr},
                {ui::key::y, "Nova busca", [this]() { openKeyboard(); }},
                {std::string(ui::key::l) + ui::key::r, "Aba", nullptr},
                {ui::key::b, "Voltar", []() { brls::Application::popActivity(); }}});
    rootBox->addView(hints);
    return rootBox;
}

void SearchActivity::onContentAvailable() {
    auto action = [this](const std::string& name, brls::ControllerButton button, std::function<void()> run) {
        rootBox->registerAction(name, button, [run](brls::View*) {
            run();
            return true;
        });
    };
    action("Voltar", brls::BUTTON_B, []() { brls::Application::popActivity(); });
    action("Nova busca", brls::BUTTON_Y, [this]() { openKeyboard(); });
    action("Aba anterior", brls::BUTTON_LB, [this]() { cycleTab(-1); });
    action("Próxima aba", brls::BUTTON_RB, [this]() { cycleTab(1); });

    // `onContentAvailable()` roda antes de a tela ser empilhada: o teclado abre
    // um tick depois.
    auto aliveFlag = alive;
    brls::delay(1, [this, aliveFlag]() {
        if (*aliveFlag) openKeyboard();
    });
}

void SearchActivity::onResume() {
    if (searched && !searching && !grid->getItems().empty()) showTab();
}

void SearchActivity::openKeyboard() {
    if (searching) return;

    auto aliveFlag = alive;
    bool confirmed = brls::Application::getImeManager()->openForText(
        [this, aliveFlag](std::string text) {
            if (!*aliveFlag) return;
            runSearch(text);
        },
        "Busca", "Nome do canal, filme ou série", 60, term);

    // Teclado cancelado antes de qualquer busca: não há o que mostrar.
    if (!confirmed && !searched) brls::Application::popActivity();
}

namespace {

// Termos curtos casam com milhares de itens; a grade não precisa de todos.
constexpr size_t kMaxResultsPerSection = 200;

// Playlists M3U não têm tipo; os provedores Xtream separam pelo caminho.
size_t m3uSection(const std::string& url) {
    if (url.find("/movie/") != std::string::npos) return 1;
    if (url.find("/series/") != std::string::npos) return 2;
    return 0;
}

// Os mais relevantes primeiro, para o limite não cortar o que se procura.
std::vector<iptv::CatalogItem> matching(const std::vector<iptv::CatalogItem>& items, const iptv::SearchQuery& query) {
    std::vector<iptv::CatalogItem> byScore[3];
    for (const auto& item : items) {
        int score = query.score(item.name);
        if (score >= 0 && byScore[score].size() < kMaxResultsPerSection) byScore[score].push_back(item);
    }
    std::vector<iptv::CatalogItem> found;
    for (const auto& group : byScore) {
        for (const auto& item : group) {
            if (found.size() >= kMaxResultsPerSection) return found;
            found.push_back(item);
        }
    }
    return found;
}

}  // namespace

void SearchActivity::runSearch(const std::string& text) {
    iptv::SearchQuery query(text);
    if (query.empty() || searching) return;
    searching = true;
    searched = true;
    term = text;
    field->setText(term);

    // Limpa o resultado anterior antes de buscar de novo.
    brls::Application::giveFocus(field);
    for (auto& section : results) section.clear();
    for (auto& error : errors) error.clear();
    finishedSections = 0;
    currentTab = 0;
    tabsRow->setVisibility(brls::Visibility::INVISIBLE);
    grid->showLoading();

    auto aliveFlag = alive;
    iptv::StoredAuth authCopy = auth;

    if (authCopy.mode == iptv::AuthMode::M3u) {
        iptv::runData([this, aliveFlag, authCopy, query]() {
            if (!*aliveFlag) return;
            iptv::M3uCatalogResult result = iptv::fetchM3uCatalog(authCopy.m3uUrl);
            std::vector<std::vector<iptv::CatalogItem>> bySection(3);
            for (const auto& category : result.categories) {
                for (const auto& channel : category.channels) {
                    bySection[m3uSection(channel.m3uUrl)].push_back(channel);
                }
            }
            for (auto& section : bySection) section = matching(section, query);
            std::string error = result.ok ? "" : result.error;
            brls::sync([this, aliveFlag, bySection, error]() {
                if (!*aliveFlag) return;
                for (size_t i = 0; i < bySection.size(); i++) finishSection(i, bySection[i], error);
            });
        });
        return;
    }

    for (size_t i = 0; i < sectionLabels.size(); i++) {
        iptv::runData([this, aliveFlag, authCopy, query, i]() {
            if (!*aliveFlag) return;
            // categoryId vazio = todos os itens dessa aba.
            iptv::ItemsResult result =
                iptv::fetchItems(authCopy.credentials, static_cast<iptv::ContentTab>(i), "", {});
            std::vector<iptv::CatalogItem> found = matching(result.items, query);
            std::string error = result.ok ? "" : result.error;
            brls::sync([this, aliveFlag, i, found, error]() {
                if (!*aliveFlag) return;
                finishSection(i, found, error);
            });
        });
    }
}

void SearchActivity::finishSection(size_t section, std::vector<iptv::CatalogItem> matches,
                                   const std::string& error) {
    if (section >= results.size()) return;
    results[section] = std::move(matches);
    errors[section] = error;
    finishedSections++;
    if (finishedSections < sectionLabels.size()) return;
    searching = false;
    showResults();
}

void SearchActivity::showResults() {
    size_t first = 0;
    for (size_t i = 0; i < results.size(); i++) {
        std::string count = std::to_string(results[i].size());
        if (results[i].size() >= kMaxResultsPerSection) count += "+";
        tabButtons[i]->setText(sectionLabels[i] + (errors[i].empty() ? "  " + count : "  erro"));
    }
    while (first + 1 < results.size() && results[first].empty()) first++;
    if (results[first].empty()) first = 0;

    tabsRow->setVisibility(brls::Visibility::VISIBLE);
    currentTab = results.size();  // força o primeiro `selectTab`
    selectTab(first);
    if (ui::focusInside(rootBox)) grid->focusContent();
}

void SearchActivity::selectTab(size_t tab) {
    if (searching || tab >= results.size() || tab == currentTab) return;
    currentTab = tab;
    for (size_t i = 0; i < tabButtons.size(); i++) tabButtons[i]->setSelected(i == tab);
    tabsRow->setLastFocusedView(tabButtons[tab]);
    showTab();
}

void SearchActivity::showTab() {
    if (currentTab >= results.size()) return;
    grid->setSpec(currentTab == 0 ? kResultChannels : kResultPosters);
    if (!errors[currentTab].empty()) {
        grid->showMessage(ui::icon::offline, "Falha ao buscar", errors[currentTab], "Tentar de novo",
                          [this]() { runSearch(term); }, true);
    } else if (results[currentTab].empty()) {
        grid->showMessage(ui::icon::search, "Nada encontrado para \"" + term + "\"",
                          "Tente outro nome ou confira as outras abas.", "Nova busca", [this]() { openKeyboard(); });
    } else {
        grid->setItems(results[currentTab]);
    }
}

void SearchActivity::cycleTab(int step) {
    if (searching || !searched) return;
    int count = static_cast<int>(results.size());
    size_t next = static_cast<size_t>((static_cast<int>(currentTab) + step + count) % count);
    brls::Application::giveFocus(tabButtons[next]);
    selectTab(next);
    if (!results[next].empty()) grid->focusContent();
}
