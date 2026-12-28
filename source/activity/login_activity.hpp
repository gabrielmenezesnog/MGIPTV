#pragma once

#include <borealis.hpp>
#include <memory>
#include <optional>

#include "data/storage.hpp"
#include "ui/kit.hpp"

class LoginField;

// Tela de login (Xtream/M3U).
class LoginActivity : public brls::Activity {
  public:
    // `prefill` preenche os campos (ex.: ao sair da conta).
    explicit LoginActivity(std::optional<iptv::StoredAuth> prefill = std::nullopt);
    ~LoginActivity() override;

    brls::View* createContentView() override;
    void onContentAvailable() override;

  private:
    brls::Box* rootBox = nullptr;
    std::vector<ui::Button*> modeButtons;
    LoginField* serverField = nullptr;
    LoginField* userField = nullptr;
    LoginField* passwordField = nullptr;
    brls::Label* errorLabel = nullptr;
    ui::Button* loginButton = nullptr;

    int formModeIndex = 0;
    std::string serverUrl;
    std::string username;
    std::string password;
    bool busy = false;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    void submitLogin();
    void showError(const std::string& message);
    void setMode(int mode);
};
