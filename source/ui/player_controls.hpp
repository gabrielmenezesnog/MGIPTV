#pragma once

#include <borealis.hpp>
#include <functional>
#include <memory>
#include <string>

#include "ui/kit.hpp"

// Camada de controles sobre o vídeo. Não conhece o mpv: quem usa informa o
// estado e recebe as ações. Os botões respondem a toque; no controle, cada um
// mostra o botão físico correspondente.
class PlayerControls : public brls::Box {
  public:
    struct Actions {
        std::function<void()> playPause;
        std::function<void()> rewind;
        std::function<void()> forward;
        std::function<void()> previous;
        std::function<void()> next;
        std::function<void()> mute;
        std::function<void()> options;
        std::function<void()> favorite;
        std::function<void()> cancelNext;
        std::function<void(double fraction)> seekTo;
        // Avisa quando a barra aparece ou some (a legenda sobe junto).
        std::function<void(bool)> barVisible;
    };

    PlayerControls(bool live, Actions actions);
    ~PlayerControls() override;

    void setTitle(const std::string& overline, const std::string& title);
    // Canal ao vivo: programa atual e o seguinte (vazio = sem programação).
    void setProgramme(const std::string& now, const std::string& next);
    void setNeighbors(bool any, bool hasPrevious, bool hasNext);
    void setTime(double position, double duration);
    void setState(bool paused, bool ended, bool muted);
    void setFavorite(bool favorite);
    void showNextCard(const std::string& title, int seconds);
    void hideNextCard();
    bool isNextCardShown();

    // Mostra a barra; some sozinha em 4 s, menos pausado.
    void show();
    void hide();
    bool isBarShown();
    void toggle();
    void toast(const std::string& message);
    // Aviso que fica até ser trocado; vazio esconde.
    void setNotice(const std::string& message);

    void draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
              brls::FrameContext* ctx) override;

  private:
    bool live;
    Actions actions;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    brls::Box* top = nullptr;
    brls::Box* bottom = nullptr;
    brls::Box* stateBox = nullptr;
    ui::Icon* stateIcon = nullptr;
    brls::Label* overline = nullptr;
    brls::Label* title = nullptr;
    brls::Label* clock = nullptr;
    brls::Label* nowLabel = nullptr;
    brls::Label* nextLabel = nullptr;
    brls::Label* toastLabel = nullptr;
    brls::Label* noticeLabel = nullptr;
    brls::Label* elapsed = nullptr;
    brls::Label* total = nullptr;
    brls::Rectangle* progressFill = nullptr;
    brls::Box* knob = nullptr;
    brls::Box* previousButton = nullptr;
    brls::Box* nextButton = nullptr;
    brls::Box* nextCard = nullptr;
    brls::Label* nextCountdown = nullptr;
    brls::Label* nextTitle = nullptr;
    ui::Icon* playIcon = nullptr;
    ui::Icon* muteIcon = nullptr;
    ui::Icon* favoriteIcon = nullptr;

    double duration = 0;
    bool dragging = false;
    bool sticky = false;  // pausado ou no fim: a barra não some
    size_t hideToken = 0;
    size_t toastToken = 0;

    brls::Box* makeButton(const char* glyph, const char* key, std::function<void()> action, ui::Icon** icon = nullptr,
                          bool primary = false);
    void setBarVisible(bool visible);
    void setProgress(float fraction);
};
