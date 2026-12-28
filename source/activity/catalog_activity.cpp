#include "activity/catalog_activity.hpp"

#include <algorithm>

#include "activity/login_activity.hpp"
#include "activity/movie_info_activity.hpp"
#include "activity/player_activity.hpp"
#include "activity/search_activity.hpp"
#include "activity/series_episodes_activity.hpp"
#include "ui/catalog_content_view.hpp"
#include "ui/local_list_content_view.hpp"
#include "ui/update_prompt.hpp"

class RailItem : public brls::Box {
  public:
    RailItem(const std::string& glyph, const std::string& text) {
        setAxis(brls::Axis::COLUMN);
        setWidth(88);
        setHeight(72);
        setMargins(4, 8, 4, 8);
        setShrink(0);
        setAlignItems(brls::AlignItems::CENTER);
        setJustifyContent(brls::JustifyContent::CENTER);
        setFocusable(true);
        setCornerRadius(10);
        setHighlightCornerRadius(14);
        iconView = new ui::Icon(glyph, 28, ui::t2());
        addView(iconView);
        textView = ui::label(text, 14, ui::t2());
        textView->setMarginTop(4);
        addView(textView);
    }

    void setSelected(bool selected) {
        setBackgroundColor(selected ? ui::accentSoft() : ui::clear());
        iconView->setTextColor(selected ? ui::accent() : ui::t2());
        textView->setTextColor(selected ? ui::accent() : ui::t2());
    }

    void onFocusGained() override {
        Box::onFocusGained();
        if (onFocused) onFocused();
    }

    std::function<void()> onFocused;

  private:
    ui::Icon* iconView;
    brls::Label* textView;
};

CatalogActivity::CatalogActivity(iptv::StoredAuth auth) : auth(std::move(auth)) {
    if (this->auth.mode == iptv::AuthMode::M3u)
        sections = {Section::Live, Section::Favorites, Section::History};
    else
        sections = {Section::Live, Section::Movies, Section::Series, Section::Favorites, Section::History};
}

CatalogActivity::~CatalogActivity() {
    *alive = false;
    // As seções fora da árvore não são liberadas junto com a tela.
    for (auto& entry : views) {
        if (!(attached && entry.first == active)) entry.second->freeView();
    }
}

std::function<void(iptv::CatalogItem, std::vector<iptv::CatalogItem>)> CatalogActivity::buildOnSelect() {
    iptv::StoredAuth authCopy = auth;
    return [authCopy](iptv::CatalogItem item, std::vector<iptv::CatalogItem> items) {
        if (item.kind == iptv::ContentKind::Series) {
            brls::Application::pushActivity(new SeriesEpisodesActivity(authCopy, item));
            return;
        }
        // Filme no modo Xtream mostra a ficha antes de tocar.
        if (item.kind == iptv::ContentKind::Vod && authCopy.mode == iptv::AuthMode::Xtream) {
            brls::Application::pushActivity(new MovieInfoActivity(authCopy, item));
            return;
        }
        std::vector<iptv::CatalogItem> channels;
        if (item.kind == iptv::ContentKind::Live) {
            std::copy_if(items.begin(), items.end(), std::back_inserter(channels),
                         [](const iptv::CatalogItem& c) { return c.kind == iptv::ContentKind::Live; });
        }
        brls::Application::pushActivity(new PlayerActivity(authCopy, item, channels));
    };
}

brls::View* CatalogActivity::createContentView() {
    root = ui::column();
    root->setBackgroundColor(ui::bg());

    auto* middle = new brls::Box();
    middle->setAxis(brls::Axis::ROW);
    middle->setGrow(1.0f);

    rail = ui::column();
    rail->setWidth(104);
    rail->setBackgroundColor(ui::rail());
    rail->setAlignItems(brls::AlignItems::CENTER);

    auto* logo = new brls::Image();
    logo->setWidth(88);
    logo->setHeight(32);
    logo->setMargins(20, 0, 20, 0);
    logo->setScalingType(brls::ImageScalingType::FIT);
    logo->setImageFromRes("img/logo_header.png");
    rail->addView(logo);

    bool m3u = auth.mode == iptv::AuthMode::M3u;
    for (Section section : sections) {
        const char* glyph = ui::icon::live;
        std::string text = m3u ? "Canais" : "Ao Vivo";
        if (section == Section::Movies) glyph = ui::icon::movie, text = "Filmes";
        if (section == Section::Series) glyph = ui::icon::series, text = "Séries";
        if (section == Section::Favorites) glyph = ui::icon::heart, text = "Favoritos";
        if (section == Section::History) glyph = ui::icon::history, text = "Histórico";
        auto* item = new RailItem(glyph, text);
        size_t index = railItems.size();
        item->onFocused = [this, index]() {
            // Espera o foco parar, para não buscar cada seção de passagem.
            unsigned token = ++switchToken;
            auto aliveFlag = alive;
            brls::delay(250, [this, aliveFlag, token, index]() {
                if (*aliveFlag && token == switchToken) show(sections[index]);
            });
        };
        ui::clickable(item, [this, index]() {
            ++switchToken;
            show(sections[index]);
            brls::Application::giveFocus(host->getDefaultFocus());
        });
        railItems.push_back(item);
        rail->addView(item);
    }
    rail->addView(ui::spacer());
    auto* menu = new RailItem(ui::icon::menu, "Menu");
    ui::clickable(menu, [this]() { openMenu(); });
    menu->onFocused = [this]() { ++switchToken; };
    rail->addView(menu);
    middle->addView(rail);

    host = ui::column();
    host->setGrow(1.0f);
    middle->addView(host);
    root->addView(middle);

    hints = new ui::HintBar();
    root->addView(hints);
    return root;
}

void CatalogActivity::onContentAvailable() {
    auto action = [this](const std::string& name, brls::ControllerButton button, std::function<void()> run) {
        root->registerAction(name, button, [run](brls::View*) {
            run();
            return true;
        });
    };
    action("Buscar", brls::BUTTON_Y, [this]() { openSearch(); });
    action("Menu", brls::BUTTON_START, [this]() { openMenu(); });
    action("Seção anterior", brls::BUTTON_LT, [this]() { cycle(-1); });
    action("Próxima seção", brls::BUTTON_RT, [this]() { cycle(1); });
    rail->registerAction("Sair", brls::BUTTON_B, [this](brls::View*) {
        confirmExit();
        return true;
    });
    host->registerAction("Voltar", brls::BUTTON_B, [this](brls::View*) {
        // Dentro do conteúdo: grade, categorias e então o trilho.
        auto* content = views.count(active) ? dynamic_cast<CatalogContentView*>(views[active]) : nullptr;
        if (content && content->back()) return true;
        size_t index = std::find(sections.begin(), sections.end(), active) - sections.begin();
        brls::Application::giveFocus(railItems[index]);
        return true;
    });
    show(Section::Live);
    brls::Application::giveFocus(railItems[0]);
}

void CatalogActivity::show(Section section) {
    if (attached && section == active) return;
    bool hadFocus = ui::focusInside(host);
    size_t index = std::find(sections.begin(), sections.end(), section) - sections.begin();
    if (hadFocus) brls::Application::giveFocus(railItems[index]);

    if (attached) {
        bool local = active == Section::Favorites || active == Section::History;
        host->removeView(views[active], local);
        if (local) views.erase(active);
    }
    active = section;
    attached = true;

    if (!views.count(section)) {
        auto onSelect = buildOnSelect();
        brls::Box* view = nullptr;
        if (section == Section::Favorites || section == Section::History) {
            view = new LocalListContentView(section == Section::History, onSelect);
        } else {
            iptv::ContentTab tab = section == Section::Movies   ? iptv::ContentTab::Vod
                                   : section == Section::Series ? iptv::ContentTab::Series
                                                                : iptv::ContentTab::Live;
            view = new CatalogContentView(auth, tab, onSelect, [this]() { openSearch(); });
        }
        view->setGrow(1.0f);
        views[section] = view;
    }
    host->addView(views[section]);
    for (size_t i = 0; i < railItems.size(); i++) railItems[i]->setSelected(sections[i] == section);
    rail->setLastFocusedView(railItems[index]);
    updateHints();
    if (hadFocus) brls::Application::giveFocus(host->getDefaultFocus());
}

void CatalogActivity::cycle(int step) {
    int count = static_cast<int>(sections.size());
    int index = static_cast<int>(std::find(sections.begin(), sections.end(), active) - sections.begin());
    bool inContent = ui::focusInside(host);
    index = (index + step + count) % count;
    brls::Application::giveFocus(railItems[index]);
    ++switchToken;
    show(sections[index]);
    if (inContent) brls::Application::giveFocus(host->getDefaultFocus());
}

void CatalogActivity::onResume() {
    if (!attached) return;
    if (auto* local = dynamic_cast<LocalListContentView*>(views[active])) local->reload();
    if (auto* content = dynamic_cast<CatalogContentView*>(views[active])) content->refresh();
}

void CatalogActivity::updateHints() {
    std::vector<ui::Hint> list = {{ui::key::a, "Abrir", nullptr}, {ui::key::x, "Favoritar", nullptr}};
    list.push_back({ui::key::y, "Buscar", [this]() { openSearch(); }});
    bool local = active == Section::Favorites || active == Section::History;
    list.push_back({std::string(ui::key::l) + ui::key::r, local ? "Filtro" : "Categoria", nullptr});
    if (active == Section::History) list.push_back({ui::key::minus, "Remover", nullptr});
    list.push_back({std::string(ui::key::zl) + ui::key::zr, "Seção", nullptr});
    list.push_back({ui::key::plus, "Menu", [this]() { openMenu(); }});
    hints->set(list);
}

void CatalogActivity::openSearch() {
    brls::Application::pushActivity(new SearchActivity(auth, buildOnSelect()));
}

void CatalogActivity::openMenu() {
    ui::showDialog("Menu", "",
                   {{"Verificar atualizações", []() { iptv::checkForUpdates(true); }, ui::ButtonKind::Secondary,
                     ui::icon::update},
                    {"Sobre", [this]() { showAbout(); }, ui::ButtonKind::Secondary, ui::icon::info},
                    {"Sair da conta", [this]() { confirmLogout(); }, ui::ButtonKind::Secondary, ui::icon::logout},
                    {"Fechar o app", []() { brls::Application::quit(); }, ui::ButtonKind::Secondary,
                     ui::icon::close}},
                   true);
}

void CatalogActivity::confirmExit() {
    ui::showDialog("Fechar o MGIPTV?", "",
                   {{"Cancelar", nullptr}, {"Fechar", []() { brls::Application::quit(); }, ui::ButtonKind::Primary}});
}

void CatalogActivity::confirmLogout() {
    iptv::StoredAuth authCopy = auth;
    ui::showDialog("Sair da sua conta?", "Favoritos e histórico continuam salvos.",
                   {{"Cancelar", nullptr},
                    {"Sair",
                     [authCopy]() {
                         // `clear()` destrói as telas; adia para o diálogo terminar.
                         brls::sync([authCopy]() {
                             iptv::clearAuth();
                             brls::Application::clear();
                             brls::Application::pushActivity(new LoginActivity(authCopy));
                         });
                     },
                     ui::ButtonKind::Danger}});
}

void CatalogActivity::showAbout() {
    auto* logo = new brls::Image();
    logo->setWidth(576);
    logo->setHeight(72);
    logo->setScalingType(brls::ImageScalingType::FIT);
    logo->setImageFromRes("img/logo_switch.png");
    ui::showDialog("MGIPTV " APP_VERSION,
                   "Fork do IPTV Player, de GomGeek (GPLv3).\nAgradecimentos: Aurelioeb e CostelaBR.",
                   {{"Fechar", nullptr, ui::ButtonKind::Primary}}, false, true, logo);
}
