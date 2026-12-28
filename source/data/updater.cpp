#include "data/updater.hpp"

#include <cstdio>

#include <algorithm>
#include <sstream>
#include <vector>

#ifdef __SWITCH__
#include <switch.h>
#endif

#include "data/http_client.hpp"
#include "third_party/nlohmann/json.hpp"

namespace iptv {

// Marcador de atualização pendente: só o caminho (em texto puro) do .nro
// que deve ser substituído na próxima abertura. Mesma pasta usada por
// storage.cpp pros dados do app. Fora do namespace anônimo abaixo de
// propósito — precisa ser alcançável como `iptv::kPendingUpdateMarkerPath`
// pela ponte `extern "C"` no fim deste arquivo.
const char kPendingUpdateMarkerPath[] = "sdmc:/switch/mgiptv/pending_update.txt";

namespace {

std::string g_executablePath;

const char kLatestReleaseUrl[] = "https://api.github.com/repos/gabrielmenezesnog/MGIPTV/releases/latest";

// "v1.0.3" -> {1, 0, 3}. Também aceita sem o 'v' — usado tanto pra tag do
// GitHub quanto pra APP_VERSION (definido no CMakeLists, sem 'v').
std::vector<int> parseVersion(const std::string& raw) {
    std::string s = raw;
    if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) s = s.substr(1);
    std::vector<int> parts;
    std::stringstream ss(s);
    std::string segment;
    while (std::getline(ss, segment, '.')) {
        try {
            parts.push_back(std::stoi(segment));
        } catch (...) {
            parts.push_back(0);
        }
    }
    return parts;
}

// >0 se `a` é mais nova que `b`, 0 se igual, <0 se mais antiga.
int compareVersions(const std::vector<int>& a, const std::vector<int>& b) {
    size_t n = std::max(a.size(), b.size());
    for (size_t i = 0; i < n; i++) {
        int va = i < a.size() ? a[i] : 0;
        int vb = i < b.size() ? b[i] : 0;
        if (va != vb) return va - vb;
    }
    return 0;
}

}  // namespace

void setExecutablePath(const std::string& path) {
    g_executablePath = path;
}

bool canRestart() {
#ifdef __SWITCH__
    return !g_executablePath.empty() && envHasNextLoad();
#else
    return false;
#endif
}

void restartOnExit() {
#ifdef __SWITCH__
    if (!canRestart()) return;
    std::string arguments = "\"" + g_executablePath + "\"";
    envSetNextLoad(g_executablePath.c_str(), arguments.c_str());
#endif
}

UpdateCheckResult checkForUpdate() {
    UpdateCheckResult result;

    HttpResponse response = httpGetVerified(kLatestReleaseUrl, 10L);
    if (!response.ok) {
        result.error = response.error.empty() ? "Falha ao consultar atualizações" : response.error;
        return result;
    }

    nlohmann::json data;
    try {
        data = nlohmann::json::parse(response.body);
    } catch (const nlohmann::json::exception&) {
        result.error = "Resposta inválida do GitHub";
        return result;
    }

    if (!data.is_object()) {
        result.error = "Resposta inválida do GitHub";
        return result;
    }
    std::string tagName;
    if (data.contains("tag_name") && data["tag_name"].is_string()) tagName = data["tag_name"].get<std::string>();
    if (tagName.empty()) {
        result.error = "Release sem versão";
        return result;
    }

    std::string downloadUrl;
    auto assetsField = data.find("assets");
    if (assetsField != data.end() && assetsField->is_array()) {
        for (const auto& asset : *assetsField) {
            if (!asset.is_object() || !asset.contains("name") || !asset["name"].is_string() ||
                !asset.contains("browser_download_url") || !asset["browser_download_url"].is_string()) {
                continue;
            }
            std::string name = asset.value("name", "");
            if (name.size() >= 4 && name.compare(name.size() - 4, 4, ".nro") == 0) {
                downloadUrl = asset.value("browser_download_url", "");
                break;
            }
        }
    }
    if (downloadUrl.empty()) {
        result.error = "Release sem arquivo .nro";
        return result;
    }

    result.ok = true;
    result.latestVersion = tagName;
    result.downloadUrl = downloadUrl;
    result.updateAvailable = compareVersions(parseVersion(tagName), parseVersion(APP_VERSION)) > 0;
    return result;
}

UpdateInstallResult downloadAndInstall(const std::string& downloadUrl,
                                        std::function<void(double, double)> onProgress) {
    UpdateInstallResult result;

    if (g_executablePath.empty()) {
        result.error = "Não foi possível localizar o arquivo instalado";
        return result;
    }

    std::string tempPath = g_executablePath + ".update";
    std::string downloadError;
    if (!httpDownloadToFile(downloadUrl, tempPath, downloadError, std::move(onProgress))) {
        remove(tempPath.c_str());
        result.error = downloadError.empty() ? "Falha ao baixar a atualização" : downloadError;
        return result;
    }

    // Só aceita um .nro de verdade ("NRO0" no offset 0x10): instalar outra
    // coisa por cima deixaria o app sem abrir.
    char magic[4] = {0};
    FILE* downloaded = fopen(tempPath.c_str(), "rb");
    bool validNro = downloaded && fseek(downloaded, 0x10, SEEK_SET) == 0 &&
                    fread(magic, 1, sizeof(magic), downloaded) == sizeof(magic) &&
                    std::string(magic, sizeof(magic)) == "NRO0";
    if (downloaded) fclose(downloaded);
    if (!validNro) {
        remove(tempPath.c_str());
        result.error = "O arquivo baixado não é um .nro válido";
        return result;
    }

    // O .nro em uso fica aberto enquanto o romfs está montado, e o cartão SD
    // recusa renomear um arquivo aberto. Grava só um marcador: a troca é feita
    // em `userAppExit()`, depois do `romfsExit()` (patch na borealis), com
    // `userAppInit()` como reserva se o app não fechar normalmente.
    FILE* marker = fopen(kPendingUpdateMarkerPath, "wb");
    if (!marker) {
        remove(tempPath.c_str());
        result.error = "Não foi possível preparar a instalação";
        return result;
    }
    fwrite(g_executablePath.data(), 1, g_executablePath.size(), marker);
    fclose(marker);
    printf("[updater] marcador gravado: alvo=%s update=%s\n", g_executablePath.c_str(), tempPath.c_str());

    result.ok = true;
    return result;
}

}  // namespace iptv

// Chamado de `userAppInit()` (switch_wrapper.c, C puro) — precisa de
// linkagem C pra ser visível de lá sem incluir cabeçalho C++ nenhum. Prints
// aqui só aparecem no console do nxlink (build -DDEBUG) — ajudou a
// confirmar que o app estava sendo suspenso (botão HOME) em vez de
// realmente fechado, então esta função nunca chegava a rodar de novo.
extern "C" void iptv_apply_pending_update() {
    FILE* marker = fopen(iptv::kPendingUpdateMarkerPath, "rb");
    if (!marker) {
        printf("[updater] sem atualização pendente\n");
        return;
    }

    char targetPath[512] = {0};
    size_t n = fread(targetPath, 1, sizeof(targetPath) - 1, marker);
    fclose(marker);

    while (n > 0 && (targetPath[n - 1] == '\n' || targetPath[n - 1] == '\r')) {
        targetPath[--n] = '\0';
    }

    printf("[updater] atualização pendente encontrada, alvo=%s\n", targetPath);

    if (n > 0) {
        std::string target(targetPath);
        std::string updateFile = target + ".update";
        FILE* check = fopen(updateFile.c_str(), "rb");
        if (check) {
            fclose(check);
            // O antigo só é apagado depois que o novo está no lugar: se a
            // troca falhar, ele volta e o app continua abrindo.
            std::string backup = target + ".old";
            remove(backup.c_str());
            bool movedOld = rename(target.c_str(), backup.c_str()) == 0;
            int renameResult = rename(updateFile.c_str(), target.c_str());
            if (renameResult != 0 && movedOld) rename(backup.c_str(), target.c_str());
            if (renameResult == 0) remove(backup.c_str());
            printf("[updater] rename=%d\n", renameResult);
            if (renameResult != 0) return;  // tenta de novo na próxima oportunidade
        } else {
            printf("[updater] ERRO: arquivo baixado não encontrado em %s\n", updateFile.c_str());
        }
    }

    remove(iptv::kPendingUpdateMarkerPath);
}
