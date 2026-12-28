#pragma once

#include <string>
#include <vector>

struct mpv_handle;
struct mpv_render_context;

namespace iptv {

// Encapsula libmpv (handle + contexto de render OpenGL) — sem nenhuma
// dependência de nanovg/borealis aqui, só o motor de reprodução em si. Quem
// possui o FBO/textura (ver `ui/mpv_view.hpp`) chama `render()` passando o
// FBO já criado.
// Faixa de áudio ou legenda do arquivo em reprodução.
struct MediaTrack {
    int id = 0;
    std::string label;
    bool selected = false;
};

class MpvPlayer {
  public:
    MpvPlayer();
    ~MpvPlayer();

    MpvPlayer(const MpvPlayer&) = delete;
    MpvPlayer& operator=(const MpvPlayer&) = delete;

    bool init();
    bool isReady() const { return handle != nullptr && renderContext != nullptr; }
    // `startSeconds > 0` retoma de um ponto específico (porte da retomada
    // de progresso do `storage.ts`) — usa a opção `start=` do próprio mpv,
    // aplicada só a esse loadfile, em vez de carregar e dar seek depois.
    void loadUrl(const std::string& url, double startSeconds = 0);
    void setPaused(bool paused);
    bool isPaused() const;
    // Esperando dados: cache vazio no meio da reprodução ou após um salto.
    bool isBuffering() const;
    // Chegou ao fim (o arquivo continua aberto no último quadro).
    bool isEnded() const;
    // Volume do app, de 0 a 130 (acima de 100 amplifica).
    void setVolume(int volume);
    void setMuted(bool muted);
    // Tira a legenda de baixo da barra de controles.
    void setSubtitlesRaised(bool raised);
    bool isMuted() const;
    // `type` = "audio" ou "sub".
    std::vector<MediaTrack> tracks(const std::string& type) const;
    // id <= 0 desliga (usado nas legendas).
    void selectTrack(const std::string& type, int id);
    void stop();
    // Avança/volta em relação à posição atual (segundos negativos voltam).
    void seek(double deltaSeconds);
    // Vai direto pra um ponto absoluto — usado ao arrastar a barra de
    // progresso (soltar o dedo num ponto específico, não relativo à posição
    // atual como `seek()`).
    void seekAbsolute(double seconds);

    // -1 quando ainda não disponível (arquivo não carregado o suficiente).
    double getPositionSeconds() const;
    double getDurationSeconds() const;
    // Diferença entre áudio e vídeo; cresce quando o vídeo não acompanha.
    double getAvSyncSeconds() const;

    // Deve ser chamado com um contexto OpenGL corrente (mesma thread da UI).
    void render(int fbo, int width, int height);

    // Processa a fila de eventos internos do mpv — chamar todo frame.
    void drainEvents();

    bool hasError() const { return !lastError.empty(); }
    std::string takeError();

  private:
    mpv_handle* handle = nullptr;
    mpv_render_context* renderContext = nullptr;
    bool fileLoaded = false;  // o arquivo pedido por último já abriu
    std::string lastError;
};

}  // namespace iptv
