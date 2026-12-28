#include <borealis.hpp>
#include <curl/curl.h>

#include "activity/catalog_activity.hpp"
#include "activity/login_activity.hpp"
#include "data/auth_repository.hpp"
#include "data/updater.hpp"
#include "ui/kit.hpp"
#include "ui/update_prompt.hpp"

/**
 * Porta de IPTV Player pra homebrew de Nintendo Switch (borealis + mpv).
 * Fase 2: login + navegação/grade de conteúdo, com sessão salva localmente.
 */
int main(int argc, char* argv[]) {
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "-d") == 0) {
            brls::Logger::setLogLevel(brls::LogLevel::LOG_DEBUG);
        }
    }

    // Convenção do hbloader: argv[0] é o caminho absoluto do próprio .nro
    // em execução (ex.: "sdmc:/switch/MGIPTV.nro") — é isso
    // que o atualizador (data/updater.cpp) sobrescreve ao instalar uma
    // versão nova. Em plataformas sem esse argumento (build desktop), fica
    // vazio e o botão de atualizar simplesmente reporta erro.
    if (argc > 0 && argv[0] != nullptr) {
        iptv::setExecutablePath(argv[0]);
    }

    // Precisa rodar na thread principal, antes de qualquer chamada de rede —
    // curl_easy_init() faz essa inicialização sozinho se ninguém chamar antes,
    // mas a primeira chamada de rede do app (login) roda em thread de fundo
    // via brls::async(), e curl_global_init() não é thread-safe.
    curl_global_init(CURL_GLOBAL_DEFAULT);

    // O app é todo em português, qualquer que seja o idioma do console.
    brls::Platform::APP_LOCALE_DEFAULT = brls::LOCALE_PT_BR;

    if (!brls::Application::init()) {
        brls::Logger::error("Unable to init Borealis application");
        return EXIT_FAILURE;
    }

    brls::Application::createWindow("MGIPTV");
    brls::Application::getPlatform()->setThemeVariant(brls::ThemeVariant::DARK);
    brls::Application::setGlobalQuit(false);
    ui::applyTheme();

    iptv::StoredAuth restoredAuth;
    if (iptv::tryRestoreAuth(restoredAuth)) {
        brls::Application::pushActivity(new CatalogActivity(restoredAuth));
    } else {
        brls::Application::pushActivity(new LoginActivity());
    }

    // Uma vez por abertura, com ou sem sessão salva.
    iptv::checkForUpdates(false);

    while (brls::Application::mainLoop())
        ;

    curl_global_cleanup();

    return EXIT_SUCCESS;
}
