#include "ui/update_prompt.hpp"

#include <borealis.hpp>
#include <string>

#include "data/task_queue.hpp"
#include "data/updater.hpp"
#include "ui/kit.hpp"

namespace iptv {

namespace {

void performUpdateDownload(const std::string& downloadUrl, const std::string& latestVersion) {
    constexpr float kBarWidth = 576;
    auto* progress = ui::column();
    auto* track = new brls::Box();
    track->setWidth(kBarWidth);
    track->setHeight(6);
    track->setCornerRadius(3);
    track->setBackgroundColor(ui::s3());
    auto* fill = new brls::Rectangle(ui::accent());
    fill->setHeight(6);
    fill->setWidth(0);
    fill->setCornerRadius(3);
    track->addView(fill);
    progress->addView(track);
    auto* footer = ui::row();
    footer->setMarginTop(16);
    footer->addView(new ui::Spinner(20));
    auto* percent = ui::label("0%", 16, ui::t2());
    percent->setMarginLeft(12);
    footer->addView(percent);
    progress->addView(footer);
    // O diálogo não tem botões: algo precisa segurar o foco.
    progress->setFocusable(true);
    progress->setHideHighlight(true);

    brls::Dialog* dialog = ui::showDialog("Baixando a versão " + latestVersion, "", {}, false, false, progress);
    brls::Application::giveFocus(progress);

    runData([downloadUrl, latestVersion, dialog, fill, percent]() {
        auto onProgress = [fill, percent](double downloaded, double total) {
            if (total <= 0) return;
            float fraction = static_cast<float>(downloaded / total);
            if (fraction > 1.0f) fraction = 1.0f;
            brls::sync([fill, percent, fraction] {
                fill->setWidth(kBarWidth * fraction);
                percent->setText(std::to_string(static_cast<int>(fraction * 100 + 0.5f)) + "%");
            });
        };
        UpdateInstallResult result = downloadAndInstall(downloadUrl, onProgress);
        brls::sync([latestVersion, dialog, result]() {
            dialog->close([latestVersion, result] {
                if (!result.ok) {
                    ui::showDialog("Falha ao baixar a atualização", result.error,
                                   {{"Fechar", nullptr, ui::ButtonKind::Primary}});
                    return;
                }
                // A troca do arquivo acontece quando o app fecha. HOME só
                // suspende, por isso o botão fecha de verdade.
                bool restart = canRestart();
                ui::showDialog("Versão " + latestVersion + " baixada",
                               restart ? "O app vai reiniciar já na versão nova."
                                       : "O app vai fechar. Abra de novo pelo Homebrew Launcher.",
                               {{restart ? "Reiniciar agora" : "Fechar agora",
                                 [] {
                                     restartOnExit();
                                     brls::Application::quit();
                                 },
                                 ui::ButtonKind::Primary}},
                               false, false);
            });
        });
    });
}

void promptInstallUpdate(const UpdateCheckResult& update) {
    std::string downloadUrl = update.downloadUrl;
    std::string latestVersion = update.latestVersion;
    ui::showDialog("Nova versão " + update.latestVersion, "Você usa a " APP_VERSION ".",
                   {{"Atualizar", [downloadUrl, latestVersion] { performUpdateDownload(downloadUrl, latestVersion); },
                     ui::ButtonKind::Primary},
                    {"Agora não", nullptr}});
}

}  // namespace

void checkForUpdates(bool manual) {
    // Um clique repetido não pode empilhar duas janelas de atualização.
    static bool busy = false;
    if (busy) return;
    busy = true;

    runData([manual]() {
        UpdateCheckResult result = checkForUpdate();
        brls::sync([manual, result]() {
            busy = false;

            if (!result.ok) {
                if (!manual) return;  // checagem silenciosa: erro de rede não deve incomodar
                ui::showDialog("Não foi possível verificar atualizações", result.error,
                               {{"Fechar", nullptr, ui::ButtonKind::Primary}});
                return;
            }

            if (!result.updateAvailable) {
                if (!manual) return;
                ui::showDialog("Você já está na versão mais recente", "Versão " APP_VERSION,
                               {{"Fechar", nullptr, ui::ButtonKind::Primary}});
                return;
            }

            promptInstallUpdate(result);
        });
    });
}

}  // namespace iptv
