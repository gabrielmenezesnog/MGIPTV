#pragma once

#include <borealis.hpp>
#include <functional>
#include <memory>
#include <string>

// Camada de controles sobre o vídeo: barra com tempo e botões, aviso de
// pausa/fim e mensagens curtas ("+30 s", "Volume 80%"). Não conhece o mpv:
// quem usa informa o estado e recebe as ações. Os botões respondem a toque;
// no controle, cada um mostra o botão físico correspondente.
class PlayerControls : public brls::Box {
  public:
    struct Actions {
        std::function<void()> playPause;
        std::function<void()> rewind;
        std::function<void()> forward;
        std::function<void()> previous;
        std::function<void()> next;
        std::function<void()> volumeDown;
        std::function<void()> volumeUp;
        std::function<void()> mute;
        std::function<void()> options;
        std::function<void(double fraction)> seekTo;
        // Avisa quando a barra aparece ou some (a legenda sobe junto).
        std::function<void(bool)> barVisible;
    };

    // `seekable` = filme/episódio; `hasNeighbors` = há canal/episódio
    // anterior e próximo.
    PlayerControls(bool seekable, bool hasNeighbors, Actions actions);
    ~PlayerControls() override;

    void setTime(double position, double duration);
    void setState(bool paused, bool ended, bool muted);
    // Mostra a barra; some sozinha em 4 s, menos pausado ou no fim.
    void show();
    void hide();
  private:
    void setBarVisible(bool visible);

  public:
    void toast(const std::string& message);

  private:
    brls::Box* makeButton(const std::string& text, const std::string& key, std::function<void()> action,
                          brls::Label** textLabel = nullptr);

    Actions actions;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    brls::Box* bar = nullptr;
    brls::Box* stateBox = nullptr;
    brls::Box* pauseIcon = nullptr;
    brls::Label* stateLabel = nullptr;
    brls::Label* toastLabel = nullptr;
    brls::Label* timeLabel = nullptr;
    brls::Label* playLabel = nullptr;
    brls::Label* muteLabel = nullptr;
    brls::Rectangle* progressFill = nullptr;
    float progressWidth = 0;

    double duration = 0;
    bool dragging = false;
    bool sticky = false;  // pausado ou no fim: a barra não some
    size_t hideToken = 0;
    size_t toastToken = 0;
};
