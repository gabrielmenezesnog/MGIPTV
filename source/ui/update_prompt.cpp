#include "ui/update_prompt.hpp"

#include <borealis.hpp>
#include <string>

#include "data/task_queue.hpp"
#include "data/updater.hpp"

namespace iptv {

namespace {

void performUpdateDownload(const std::string& downloadUrl, const std::string& latestVersion) {
    // A caixa do diálogo tem 720px de largura FIXA (definido na própria
    // borealis, `dialogXML`, compartilhado por todo diálogo do app —
    // erros, avisos, etc.) — não dá pra encolher isso por fora sem
    // patchear a lib inteira. Um conteúdo pequeno só deixa a caixa
    // parecendo vazia/grande por comparação; o jeito certo é preencher
    // bem o espaço disponível em vez de tentar encolher a caixa.
    constexpr float kContentWidth = 640;
    brls::Box* progressBox = new brls::Box();
    progressBox->setAxis(brls::Axis::COLUMN);
    progressBox->setAlignItems(brls::AlignItems::CENTER);
    progressBox->setJustifyContent(brls::JustifyContent::CENTER);
    progressBox->setPadding(40);
    progressBox->setWidth(kContentWidth);

    brls::Label* label = new brls::Label();
    label->setText("Baixando atualização...");
    label->setFontSize(22);
    label->setMarginBottom(20);
    progressBox->addView(label);

    constexpr float kBarWidth = kContentWidth - 80;
    brls::Box* barBox = new brls::Box();
    barBox->setWidth(kBarWidth);
    barBox->setHeight(10);
    barBox->setMarginBottom(14);

    brls::Rectangle* barBg = new brls::Rectangle(nvgRGBA(255, 255, 255, 60));
    barBg->setGrow(1.0f);
    barBg->setHeight(10);
    barBg->setCornerRadius(5);
    barBox->addView(barBg);

    brls::Rectangle* barFill = new brls::Rectangle(nvgRGB(2, 177, 244));
    barFill->setPositionType(brls::PositionType::ABSOLUTE);
    barFill->setPositionTop(0);
    barFill->setPositionLeft(0);
    barFill->setHeight(10);
    barFill->setWidth(0);
    barFill->setCornerRadius(5);
    barBox->addView(barFill);
    progressBox->addView(barBox);

    brls::Label* percentLabel = new brls::Label();
    percentLabel->setFontSize(18);
    percentLabel->setText("0%");
    progressBox->addView(percentLabel);

    brls::Dialog* progressDialog = new brls::Dialog(progressBox);
    progressDialog->setCancelable(false);
    progressDialog->open();

    runData([downloadUrl, latestVersion, progressDialog, barFill, percentLabel]() {
        auto onProgress = [barFill, percentLabel](double downloaded, double total) {
            if (total <= 0) return;
            float fraction = static_cast<float>(downloaded / total);
            if (fraction > 1.0f) fraction = 1.0f;
            brls::sync([barFill, percentLabel, fraction] {
                barFill->setWidth(kBarWidth * fraction);
                percentLabel->setText(std::to_string(static_cast<int>(fraction * 100 + 0.5f)) + "%");
            });
        };
        UpdateInstallResult result = downloadAndInstall(downloadUrl, onProgress);
        brls::sync([latestVersion, progressDialog, result]() {
            progressDialog->close([latestVersion, result] {
                if (!result.ok) {
                    brls::Dialog* errorDialog =
                        new brls::Dialog("Falha ao baixar a atualização.\n\n" + result.error);
                    errorDialog->addButton("Fechar", [] {});
                    errorDialog->open();
                    return;
                }

                // A troca do arquivo em si só acontece na próxima abertura
                // (ver updater.cpp/switch_wrapper.c) — o .nro atual não
                // pode se auto-substituir enquanto está rodando. Só um
                // botão de propósito: no Switch, apertar HOME apenas
                // SUSPENDE o app (não fecha de verdade) — se o usuário
                // escolhesse "depois" e voltasse pelo HOME, essa troca
                // nunca chegaria a rodar (confirmado com usuário real:
                // "não instalou" na primeira tentativa, exatamente por
                // isso). Forçar o fechamento de verdade aqui evita essa
                // armadilha.
                brls::Dialog* doneDialog = new brls::Dialog(
                    "Versão " + latestVersion +
                    " baixada!\n\nO app vai fechar agora pra instalar. Abra de novo pelo Homebrew Launcher "
                    "(não pelo botão HOME — ele só suspende, não conta como reabrir).");
                doneDialog->setCancelable(false);
                doneDialog->addButton("Fechar app agora", [] { brls::Application::quit(); });
                doneDialog->open();
            });
        });
    });
}

void promptInstallUpdate(const UpdateCheckResult& update) {
    brls::Dialog* dialog = new brls::Dialog(
        "Nova versão disponível: " + update.latestVersion + " (atual: " APP_VERSION ").\n\n"
        "Baixar e instalar agora? O app precisa ser fechado e reaberto depois.");
    std::string downloadUrl = update.downloadUrl;
    std::string latestVersion = update.latestVersion;
    dialog->addButton("Atualizar", [downloadUrl, latestVersion] {
        performUpdateDownload(downloadUrl, latestVersion);
    });
    dialog->addButton("Agora não", [] {});
    dialog->open();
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
                brls::Dialog* dialog = new brls::Dialog("Não foi possível verificar atualizações.\n\n" + result.error);
                dialog->addButton("Fechar", [] {});
                dialog->open();
                return;
            }

            if (!result.updateAvailable) {
                if (!manual) return;
                brls::Dialog* dialog =
                    new brls::Dialog("Você já está na versão mais recente (" APP_VERSION ").");
                dialog->addButton("Fechar", [] {});
                dialog->open();
                return;
            }

            promptInstallUpdate(result);
        });
    });
}

}  // namespace iptv
