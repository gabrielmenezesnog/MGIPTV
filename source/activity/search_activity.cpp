#include "activity/search_activity.hpp"

#include <algorithm>

#include "data/catalog_repository.hpp"
#include "data/task_queue.hpp"
#include "data/text_utils.hpp"
#include "data/xtream_client.hpp"
#include "ui/poster_row_cell.hpp"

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
    brls::Box* rootBox = new brls::Box();
    rootBox->setAxis(brls::Axis::COLUMN);
    rootBox->setPadding(30, 60, 30, 60);
    // Precisa de algo focável enquanto não há resultados, senão o B não chega
    // a esta tela.
    rootBox->setFocusable(true);

    brls::Box* titleRow = new brls::Box();
    titleRow->setAxis(brls::Axis::ROW);
    titleRow->setAlignItems(brls::AlignItems::FLEX_END);
    titleRow->setMarginBottom(16);

    brls::Label* titleLabel = new brls::Label();
    titleLabel->setFontSize(28);
    titleLabel->setText("Busca");
    titleRow->addView(titleLabel);

    brls::Label* hintLabel = new brls::Label();
    hintLabel->setFontSize(16);
    hintLabel->setMarginLeft(20);
    hintLabel->setText("L/R: trocar aba   Y: nova busca   B: voltar");
    titleRow->addView(hintLabel);
    rootBox->addView(titleRow);

    tabsRow = new brls::Box();
    tabsRow->setAxis(brls::Axis::ROW);
    tabsRow->setMarginBottom(12);
    tabsRow->setVisibility(brls::Visibility::GONE);
    for (size_t i = 0; i < sectionLabels.size(); i++) {
        brls::Button* button = (brls::Button*)brls::Button::create();
        button->setText(sectionLabels[i]);
        button->setWidth(240);
        button->setMarginRight(16);
        // Trocar de aba só de passar o foco, como na barra lateral do app.
        button->getFocusEvent()->subscribe([this, i](brls::View*) { selectTab(i); });
        button->registerClickAction([this, i](brls::View*) {
            selectTab(i);
            return true;
        });
        tabButtons.push_back(button);
        tabsRow->addView(button);
    }
    rootBox->addView(tabsRow);

    statusRow = new brls::Box();
    statusRow->setAxis(brls::Axis::ROW);
    statusRow->setAlignItems(brls::AlignItems::CENTER);
    statusRow->setMarginBottom(10);

    spinner = new brls::ProgressSpinner();
    spinner->setWidth(20);
    spinner->setHeight(20);
    spinner->setMarginRight(10);
    spinner->setVisibility(brls::Visibility::GONE);
    statusRow->addView(spinner);

    statusLabel = new brls::Label();
    statusLabel->setFontSize(18);
    statusLabel->setText("Digite um termo para buscar...");
    statusRow->addView(statusLabel);
    rootBox->addView(statusRow);

    resultsRecycler = new brls::RecyclerFrame();
    resultsRecycler->setGrow(1.0f);
    resultsRecycler->setPaddingRight(20);
    resultsRecycler->estimatedRowHeight = 290;
    resultsRecycler->registerCell("PosterRow", []() { return PosterRowCell::create(); });
    resultsRecycler->setDataSource(new ResultsDataSource(this));
    rootBox->addView(resultsRecycler);

    return rootBox;
}

void SearchActivity::onContentAvailable() {
    getContentView()->registerAction("Voltar", brls::BUTTON_B, [](brls::View*) {
        brls::Application::popActivity();
        return true;
    });
    getContentView()->registerAction("Nova busca", brls::BUTTON_Y, [this](brls::View*) {
        openKeyboard();
        return true;
    });
    getContentView()->registerAction("Aba anterior", brls::BUTTON_LB, [this](brls::View*) {
        cycleTab(-1);
        return true;
    });
    getContentView()->registerAction("Próxima aba", brls::BUTTON_RB, [this](brls::View*) {
        cycleTab(1);
        return true;
    });

    // `onContentAvailable()` roda ANTES de esta Activity ser empilhada; abrir o
    // teclado um tick depois garante que ele (e um eventual `popActivity`)
    // atuem sobre a tela certa.
    auto aliveFlag = alive;
    brls::delay(1, [this, aliveFlag]() {
        if (*aliveFlag) openKeyboard();
    });
}

void SearchActivity::openKeyboard() {
    if (searching) return;

    auto aliveFlag = alive;
    bool confirmed = brls::Application::getImeManager()->openForText(
        [this, aliveFlag](std::string text) {
            if (!*aliveFlag) return;
            runSearch(text);
        },
        "Busca", "Nome do canal, filme ou série", 60, "");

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

    // Limpa o resultado anterior antes de buscar de novo.
    brls::Application::giveFocus(getContentView());
    for (auto& section : results) section.clear();
    for (auto& error : errors) error.clear();
    finishedSections = 0;
    currentTab = 0;
    tabsRow->setVisibility(brls::Visibility::GONE);
    resultsRecycler->reloadData();
    updateStatus();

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

    if (finishedSections < sectionLabels.size()) {
        updateStatus();
        return;
    }
    searching = false;
    showResults();
}

void SearchActivity::showResults() {
    size_t first = 0;
    for (size_t i = 0; i < results.size(); i++) {
        std::string count = std::to_string(results[i].size());
        if (results[i].size() >= kMaxResultsPerSection) count += "+";
        tabButtons[i]->setText(sectionLabels[i] + (errors[i].empty() ? " (" + count + ")" : " (erro)"));
    }
    while (first + 1 < results.size() && results[first].empty()) first++;
    if (results[first].empty()) first = 0;

    tabsRow->setVisibility(brls::Visibility::VISIBLE);
    currentTab = results.size();  // força o primeiro `selectTab`
    selectTab(first);

    // Se outra tela está por cima, não rouba o foco dela.
    if (!isFocusInside(getContentView())) return;
    if (results[first].empty()) {
        brls::Application::giveFocus(tabButtons[first]);
    } else {
        tabsRow->setLastFocusedView(tabButtons[first]);
        brls::Application::giveFocus(resultsRecycler);
    }
}

void SearchActivity::selectTab(size_t tab) {
    if (tab >= results.size() || tab == currentTab) return;
    currentTab = tab;
    for (size_t i = 0; i < tabButtons.size(); i++) {
        tabButtons[i]->setStyle(i == tab ? &brls::BUTTONSTYLE_PRIMARY : &brls::BUTTONSTYLE_BORDERED);
    }
    // Subir da grade volta para a aba ativa, não para outra.
    tabsRow->setLastFocusedView(tabButtons[tab]);
    resultsRecycler->reloadData();
    updateStatus();
}

void SearchActivity::cycleTab(int step) {
    if (searching || !searched) return;
    int count = static_cast<int>(results.size());
    size_t next = static_cast<size_t>((static_cast<int>(currentTab) + step + count) % count);
    // Tira o foco da grade antes de recarregá-la: a célula focada é reciclada.
    brls::Application::giveFocus(tabButtons[next]);
    selectTab(next);
    if (!results[next].empty()) brls::Application::giveFocus(resultsRecycler);
}

void SearchActivity::updateStatus() {
    spinner->setVisibility(searching ? brls::Visibility::VISIBLE : brls::Visibility::GONE);

    std::string status;
    if (searching) {
        status = "Buscando... " + std::to_string(finishedSections) + "/" + std::to_string(sectionLabels.size()) +
                 " (catálogos grandes podem demorar)";
    } else if (currentTab < results.size() && !errors[currentTab].empty()) {
        status = "Falha ao buscar: " + errors[currentTab] + " (Y para tentar de novo)";
    } else if (currentTab < results.size() && results[currentTab].empty()) {
        status = "Nenhum resultado em " + sectionLabels[currentTab] + ".";
    }
    statusLabel->setText(status);
    // Linha vazia não pode ocupar espaço e empurrar a grade.
    statusRow->setVisibility(status.empty() ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
}

bool SearchActivity::isFocusInside(brls::View* container) const {
    for (brls::View* view = brls::Application::getCurrentFocus(); view; view = view->getParent()) {
        if (view == container) return true;
    }
    return false;
}

// ResultsDataSource

int SearchActivity::ResultsDataSource::numberOfRows(brls::RecyclerFrame*, int) {
    if (owner->currentTab >= owner->results.size()) return 0;
    size_t count = owner->results[owner->currentTab].size();
    return static_cast<int>((count + PosterRowCell::kColumns - 1) / PosterRowCell::kColumns);
}

// Cabeçalho com altura fixa e sem foco: com o padrão da lib a grade sai
// deslocada/vazia (mesmo ajuste de `local_list_content_view.cpp`).
std::string SearchActivity::ResultsDataSource::titleForHeader(brls::RecyclerFrame*, int) {
    return owner->currentTab < owner->sectionLabels.size() ? owner->sectionLabels[owner->currentTab] : "";
}

float SearchActivity::ResultsDataSource::heightForHeader(brls::RecyclerFrame*, int) {
    return 44;
}

brls::RecyclerCell* SearchActivity::ResultsDataSource::cellForHeader(brls::RecyclerFrame* recycler, int section) {
    brls::RecyclerCell* header = brls::RecyclerDataSource::cellForHeader(recycler, section);
    header->setHeight(44);
    header->setFocusable(false);
    return header;
}

brls::RecyclerCell* SearchActivity::ResultsDataSource::cellForRow(brls::RecyclerFrame* recycler,
                                                                    brls::IndexPath index) {
    PosterRowCell* cell = (PosterRowCell*)recycler->dequeueReusableCell("PosterRow");
    size_t tab = owner->currentTab;
    if (tab >= owner->results.size() || index.row < 0) return cell;

    const std::vector<iptv::CatalogItem>& items = owner->results[tab];
    size_t rowEnd = std::min((static_cast<size_t>(index.row) + 1) * PosterRowCell::kColumns, items.size());
    size_t rowStart = std::min(static_cast<size_t>(index.row) * PosterRowCell::kColumns, rowEnd);
    std::vector<iptv::CatalogItem> itemsInRow(items.begin() + rowStart, items.begin() + rowEnd);

    SearchActivity* ownerPtr = owner;
    cell->setItems(itemsInRow, [ownerPtr, tab, rowStart](int slot) {
        if (tab >= ownerPtr->results.size()) return;
        std::vector<iptv::CatalogItem>& tabItems = ownerPtr->results[tab];
        size_t globalIndex = rowStart + static_cast<size_t>(slot);
        if (globalIndex >= tabItems.size()) return;
        if (ownerPtr->onSelect) ownerPtr->onSelect(tabItems[globalIndex], tabItems);
    });
    return cell;
}

void SearchActivity::ResultsDataSource::didSelectRowAt(brls::RecyclerFrame*, brls::IndexPath) {
    // Seleção acontece por pôster (ver `setItems`/callback em cellForRow).
}
