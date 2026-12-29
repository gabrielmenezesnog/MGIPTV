#include <borealis/core/assets.hpp>
#include <cstdlib>
#include "player/mpv_player.hpp"

#include <GLFW/glfw3.h>
#include <mpv/client.h>
#include <mpv/render_gl.h>

#include <borealis/core/thread.hpp>

namespace iptv {

namespace {

void* getProcAddress(void*, const char* name) {
    return reinterpret_cast<void*>(glfwGetProcAddress(name));
}

}  // namespace

MpvPlayer::MpvPlayer() = default;

MpvPlayer::~MpvPlayer() {
    if (renderContext) mpv_render_context_free(renderContext);
    // Encerrar espera a rede fechar; fora da thread da tela, voltar do player
    // não congela.
    if (handle) {
        mpv_handle* closing = handle;
        mpv_command_string(closing, "stop");
        brls::async([closing]() { mpv_terminate_destroy(closing); });
    }
}

bool MpvPlayer::init() {
    handle = mpv_create();
    if (!handle) {
        lastError = "Falha ao criar instância do mpv";
        return false;
    }

    // Sem VO próprio — a Render API cuida disso (composto na FBO que a gente
    // fornece em render()).
    mpv_set_option_string(handle, "vo", "libmpv");
    // Desligado por enquanto: primeiro teste no hardware real mostrou áudio
    // tocando mas vídeo em preto — suspeita de que o decode por hardware não
    // está conseguindo escrever na textura OpenGL nesse caminho específico.
    // Se isso resolver, dá pra investigar reativar com mais configuração.
    mpv_set_option_string(handle, "hwdec", "no");
    // Sem decodificação por hardware, um 1080p pesado passa do que o console
    // decodifica: sem descartar quadros o vídeo fica cada vez mais atrás do
    // áudio até congelar, depois de vários minutos.
    mpv_set_option_string(handle, "framedrop", "decoder+vo");
    mpv_set_option_string(handle, "vd-lavc-threads", "4");
    mpv_set_option_string(handle, "vd-lavc-fast", "yes");
    mpv_set_option_string(handle, "vd-lavc-skiploopfilter", "nonref");
    // O padrão (150 MB + 50 MB) pesa na memória de um homebrew.
    mpv_set_option_string(handle, "demuxer-max-bytes", "64MiB");
    mpv_set_option_string(handle, "demuxer-max-back-bytes", "16MiB");
    // Sem interface OSD/terminal — a UI é toda nossa (borealis).
    mpv_set_option_string(handle, "osc", "no");
    mpv_set_option_string(handle, "terminal", "no");
    mpv_set_option_string(handle, "keep-open", "yes");
    // Caminho de desenho mais simples do mpv (sem buffers intermediários): no
    // teste em desktop, sem isto parte das aberturas ficava com a tela preta.
    mpv_set_option_string(handle, "gpu-dumb-mode", "yes");
    mpv_set_option_string(handle, "network-timeout", "30");
    // Os avisos na tela são os do app; sem isso o mpv desenha a barra dele.
    mpv_set_option_string(handle, "osd-level", "0");
    // Áudio 5.1: a saída do Switch não faz a mixagem sozinha e o canal central
    // (as vozes) se perdia. O mpv entrega estéreo já com o central somado.
    mpv_set_option_string(handle, "audio-channels", "stereo");

    // No Switch a libass não enxerga fontes do sistema: sem uma própria, a
    // legenda é escolhida mas não aparece.
    mpv_set_option_string(handle, "sub-fonts-dir", BRLS_ASSET("subfont"));
    mpv_set_option_string(handle, "sub-font", "DejaVu Sans");

    if (mpv_initialize(handle) < 0) {
        lastError = "Falha ao inicializar o mpv";
        mpv_destroy(handle);
        handle = nullptr;
        return false;
    }

    mpv_opengl_init_params glInitParams{};
    glInitParams.get_proc_address = getProcAddress;

    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},
        {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glInitParams},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };

    if (mpv_render_context_create(&renderContext, handle, params) < 0) {
        lastError = "Falha ao criar contexto de render do mpv";
        mpv_terminate_destroy(handle);
        handle = nullptr;
        return false;
    }

    return true;
}

void MpvPlayer::loadUrl(const std::string& url, double startSeconds) {
    if (!handle) return;
    // Consome eventos do arquivo anterior antes de marcar o novo como não
    // carregado, e não herda a pausa dele.
    drainEvents();
    lastError.clear();
    fileLoaded = false;
    setPaused(false);
    if (startSeconds > 0) {
        std::string options = "start=" + std::to_string(startSeconds);
        const char* cmd[] = {"loadfile", url.c_str(), "replace", options.c_str(), nullptr};
        mpv_command(handle, cmd);
    } else {
        const char* cmd[] = {"loadfile", url.c_str(), nullptr};
        mpv_command(handle, cmd);
    }
}

double MpvPlayer::getPositionSeconds() const {
    // Antes de abrir, o mpv ainda informa a posição do arquivo anterior.
    if (!handle || !fileLoaded) return -1;
    double value = -1;
    if (mpv_get_property(handle, "time-pos", MPV_FORMAT_DOUBLE, &value) < 0) return -1;
    return value;
}

double MpvPlayer::getDurationSeconds() const {
    if (!handle) return -1;
    double value = -1;
    if (mpv_get_property(handle, "duration", MPV_FORMAT_DOUBLE, &value) < 0) return -1;
    return value;
}

double MpvPlayer::getAvSyncSeconds() const {
    if (!handle || !fileLoaded) return 0;
    double value = 0;
    return mpv_get_property(handle, "avsync", MPV_FORMAT_DOUBLE, &value) < 0 ? 0 : value;
}

void MpvPlayer::setPaused(bool nextPaused) {
    if (!handle) return;
    mpv_set_property_string(handle, "pause", nextPaused ? "yes" : "no");
}

bool MpvPlayer::isPaused() const {
    int value = 0;
    return handle && mpv_get_property(handle, "pause", MPV_FORMAT_FLAG, &value) >= 0 && value;
}

bool MpvPlayer::isEnded() const {
    int value = 0;
    return handle && fileLoaded && mpv_get_property(handle, "eof-reached", MPV_FORMAT_FLAG, &value) >= 0 && value;
}

void MpvPlayer::setVolume(int volume) {
    if (!handle) return;
    double value = volume;
    mpv_set_property(handle, "volume", MPV_FORMAT_DOUBLE, &value);
}

void MpvPlayer::setSubtitlesRaised(bool raised) {
    if (handle) mpv_set_property_string(handle, "sub-pos", raised ? "74" : "100");
}

void MpvPlayer::setMuted(bool muted) {
    if (handle) mpv_set_property_string(handle, "mute", muted ? "yes" : "no");
}

bool MpvPlayer::isMuted() const {
    int value = 0;
    return handle && mpv_get_property(handle, "mute", MPV_FORMAT_FLAG, &value) >= 0 && value;
}

std::vector<MediaTrack> MpvPlayer::tracks(const std::string& type) const {
    std::vector<MediaTrack> result;
    if (!handle || !fileLoaded) return result;
    int64_t count = 0;
    if (mpv_get_property(handle, "track-list/count", MPV_FORMAT_INT64, &count) < 0) return result;

    auto text = [this](const std::string& name) {
        char* raw = mpv_get_property_string(handle, name.c_str());
        std::string value = raw ? raw : "";
        if (raw) mpv_free(raw);
        return value;
    };
    for (int64_t i = 0; i < count; i++) {
        std::string prefix = "track-list/" + std::to_string(i) + "/";
        if (text(prefix + "type") != type) continue;
        MediaTrack track;
        track.id = std::atoi(text(prefix + "id").c_str());
        std::string lang = text(prefix + "lang");
        std::string title = text(prefix + "title");
        if (lang == "por" || lang == "pt") lang = "Português";
        else if (lang == "eng" || lang == "en") lang = "Inglês";
        else if (lang == "spa" || lang == "es") lang = "Espanhol";
        else if (lang == "und") lang = "";
        track.label = lang.empty() ? "Faixa " + std::to_string(track.id) : lang;
        if (!title.empty()) track.label += " (" + title + ")";
        track.selected = text(prefix + "selected") == "yes";
        result.push_back(std::move(track));
    }
    return result;
}

void MpvPlayer::selectTrack(const std::string& type, int id) {
    if (!handle) return;
    std::string value = id > 0 ? std::to_string(id) : "no";
    mpv_set_property_string(handle, type == "audio" ? "aid" : "sid", value.c_str());
}

bool MpvPlayer::isBuffering() const {
    if (!handle) return false;
    for (const char* property : {"paused-for-cache", "seeking"}) {
        int value = 0;
        if (mpv_get_property(handle, property, MPV_FORMAT_FLAG, &value) >= 0 && value) return true;
    }
    return false;
}

void MpvPlayer::stop() {
    if (!handle) return;
    // O `stop` é assíncrono: sem isto a posição do arquivo antigo ainda é lida.
    fileLoaded = false;
    mpv_command_string(handle, "stop");
}

void MpvPlayer::seek(double deltaSeconds) {
    if (!handle) return;
    std::string cmd = "seek " + std::to_string(deltaSeconds) + " relative";
    mpv_command_string(handle, cmd.c_str());
}

void MpvPlayer::seekAbsolute(double seconds) {
    if (!handle) return;
    if (seconds < 0) seconds = 0;
    std::string cmd = "seek " + std::to_string(seconds) + " absolute";
    mpv_command_string(handle, cmd.c_str());
}

void MpvPlayer::render(int fbo, int width, int height) {
    if (!renderContext) return;

    mpv_opengl_fbo mpvFbo{};
    mpvFbo.fbo = fbo;
    mpvFbo.w = width;
    mpvFbo.h = height;

    // Vídeo apareceu de ponta cabeça com flipY=1 no teste real — invertido.
    int flipY = 0;
    // Não segurar a thread da tela esperando a hora do quadro.
    int blockForTargetTime = 0;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &blockForTargetTime},
        {MPV_RENDER_PARAM_OPENGL_FBO, &mpvFbo},
        {MPV_RENDER_PARAM_FLIP_Y, &flipY},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    mpv_render_context_render(renderContext, params);
}

void MpvPlayer::drainEvents() {
    if (!handle) return;
    while (true) {
        mpv_event* event = mpv_wait_event(handle, 0);
        if (!event || event->event_id == MPV_EVENT_NONE) break;

        if (event->event_id == MPV_EVENT_FILE_LOADED) fileLoaded = true;

        if (event->event_id == MPV_EVENT_END_FILE) {
            auto* endFile = static_cast<mpv_event_end_file*>(event->data);
            if (endFile && endFile->reason == MPV_END_FILE_REASON_ERROR) {
                lastError = endFile->error == MPV_ERROR_LOADING_FAILED
                                ? "O servidor não respondeu ou o vídeo não existe."
                                : "Este vídeo não pôde ser aberto neste console.";
            }
        }
    }
}

std::string MpvPlayer::takeError() {
    std::string error = lastError;
    lastError.clear();
    return error;
}

}  // namespace iptv
