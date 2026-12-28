#include "activity/login_activity.hpp"

#include "activity/catalog_activity.hpp"
#include "data/auth_repository.hpp"
#include "data/task_queue.hpp"

namespace {
const std::string kSuggestedM3uUrl = "https://iptv-org.github.io/iptv/languages/por.m3u";
}

class LoginField : public brls::Box {
  public:
    LoginField(const std::string& name, std::string* value, bool secret, int maxLength)
        : value(value), secret(secret) {
        setAxis(brls::Axis::COLUMN);
        setFocusable(true);
        setHeight(60);
        setMarginBottom(12);
        setPadding(8, 16, 8, 16);
        setCornerRadius(10);
        setHighlightCornerRadius(14);
        setHideHighlightBackground(true);
        setBackgroundColor(ui::s1());
        caption = ui::label(name, 14, ui::t2());
        addView(caption);
        text = ui::line1("", 18, ui::t1(), 520);
        text->setMarginTop(4);
        addView(text);
        ui::clickable(this, [this, maxLength]() {
            brls::Application::getImeManager()->openForText(
                [this](std::string typed) {
                    *this->value = typed;
                    refresh();
                },
                caption->getFullText(), "", maxLength, *this->value);
        });
        refresh();
    }

    void setCaption(const std::string& name) { caption->setText(name); }

    void refresh() {
        std::string shown = *value;
        if (secret) {
            shown.clear();
            for (size_t i = 0; i < value->size(); i++) shown += "•";
        }
        text->setText(shown.empty() ? " " : shown);
    }

  private:
    std::string* value;
    bool secret;
    brls::Label* caption;
    brls::Label* text;
};

LoginActivity::LoginActivity(std::optional<iptv::StoredAuth> prefill) {
    if (!prefill) return;
    if (prefill->mode == iptv::AuthMode::M3u) {
        formModeIndex = 2;
        // No modo M3U o campo de URL do servidor é o próprio link da
        // playlist (ver `updateFieldsVisibility`).
        serverUrl = !prefill->m3uUrl.empty() ? prefill->m3uUrl : prefill->credentials.serverUrl;
        return;
    }
    formModeIndex = 1;
    serverUrl = prefill->credentials.serverUrl;
    username = prefill->credentials.username;
    password = prefill->credentials.password;
}

LoginActivity::~LoginActivity() {
    *alive = false;
}

brls::View* LoginActivity::createContentView() {
    rootBox = new brls::Box();
    rootBox->setAxis(brls::Axis::ROW);
    rootBox->setBackgroundColor(ui::bg());

    auto* brand = ui::column();
    brand->setWidth(480);
    brand->setBackgroundColor(ui::rail());
    brand->setAlignItems(brls::AlignItems::CENTER);
    brand->setJustifyContent(brls::JustifyContent::CENTER);
    auto* logo = new brls::Image();
    logo->setWidth(400);
    logo->setHeight(170);
    logo->setScalingType(brls::ImageScalingType::FIT);
    logo->setImageFromRes("img/logo_switch.png");
    brand->addView(logo);
    auto* slogan = ui::label("Seus canais, filmes e séries no Switch", 16, ui::t2());
    slogan->setMarginTop(24);
    brand->addView(slogan);
    auto* version = ui::label("Versão " APP_VERSION, 14, ui::t3());
    version->setMarginTop(12);
    brand->addView(version);
    rootBox->addView(brand);

    auto* form = ui::column();
    form->setWidth(800);
    form->setPadding(0, 120, 0, 120);
    form->setJustifyContent(brls::JustifyContent::CENTER);
    form->addView(ui::label("Entrar na sua conta", 26, ui::t1()));

    auto* modes = ui::row();
    modes->setMarginTop(24);
    modes->setMarginBottom(16);
    const char* names[] = {"Automático", "Xtream", "Link M3U"};
    for (int i = 0; i < 3; i++) {
        auto* chip = new ui::Button("", names[i], ui::ButtonKind::Chip, [this, i]() { setMode(i); });
        chip->setMarginRight(8);
        modeButtons.push_back(chip);
        modes->addView(chip);
    }
    form->addView(modes);

    serverField = new LoginField("Servidor", &serverUrl, false, 200);
    userField = new LoginField("Usuário", &username, false, 64);
    passwordField = new LoginField("Senha", &password, true, 64);
    form->addView(serverField);
    form->addView(userField);
    form->addView(passwordField);

    errorLabel = ui::label("", 16, ui::danger());
    errorLabel->setMarginBottom(12);
    errorLabel->setVisibility(brls::Visibility::GONE);
    form->addView(errorLabel);

    loginButton = new ui::Button("", "Entrar", ui::ButtonKind::Primary, [this]() { submitLogin(); });
    loginButton->setMarginTop(8);
    form->addView(loginButton);
    rootBox->addView(form);
    return rootBox;
}

void LoginActivity::onContentAvailable() {
    rootBox->registerAction("Fechar app", brls::BUTTON_START, [](brls::View*) {
        brls::Application::quit();
        return true;
    });
    setMode(formModeIndex);
}

void LoginActivity::setMode(int mode) {
    formModeIndex = mode;
    for (int i = 0; i < 3; i++) modeButtons[i]->setSelected(i == mode);
    // "Link M3U" só precisa do endereço.
    bool m3u = mode == 2;
    userField->setVisibility(m3u ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
    passwordField->setVisibility(m3u ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
    serverField->setCaption(m3u ? "Link da playlist M3U" : "Servidor");
    // Sugestão para testar rápido; nunca sobrescreve o que foi digitado.
    if (m3u && serverUrl.empty()) serverUrl = kSuggestedM3uUrl;
    serverField->refresh();
}

void LoginActivity::showError(const std::string& message) {
    errorLabel->setText(message);
    errorLabel->setVisibility(message.empty() ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
}

void LoginActivity::submitLogin() {
    if (busy) return;
    showError("");
    busy = true;
    loginButton->setBusy(true);

    iptv::LoginInput input;
    input.serverUrl = serverUrl;
    input.username = username;
    input.password = password;
    switch (formModeIndex) {
        case 1:
            input.formMode = iptv::LoginFormMode::Xtream;
            break;
        case 2:
            input.formMode = iptv::LoginFormMode::M3uDirect;
            break;
        default:
            input.formMode = iptv::LoginFormMode::Auto;
            break;
    }

    auto aliveFlag = alive;
    iptv::runData([this, aliveFlag, input]() {
        iptv::LoginOutcome outcome;
        try {
            outcome = iptv::performLogin(input);
        } catch (const std::exception&) {
            outcome.error = "Resposta inesperada do servidor";
        }
        brls::sync([this, aliveFlag, outcome]() {
            if (!*aliveFlag) return;
            busy = false;
            loginButton->setBusy(false);
            if (!outcome.ok) {
                showError(outcome.error);
                brls::Application::giveFocus(formModeIndex == 2 || username.empty() ? (brls::View*)serverField
                                                                                    : (brls::View*)passwordField);
                return;
            }
            brls::Application::clear();
            brls::Application::pushActivity(new CatalogActivity(outcome.auth));
        });
    });
}
