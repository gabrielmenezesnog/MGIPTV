#include "ui/player_controls.hpp"

#include <algorithm>
#include <cstdio>

namespace {

std::string formatTime(double seconds) {
    int total = seconds > 0 && seconds < 360000 ? static_cast<int>(seconds) : 0;
    char buf[24];
    if (total >= 3600)
        snprintf(buf, sizeof(buf), "%d:%02d:%02d", total / 3600, total / 60 % 60, total % 60);
    else
        snprintf(buf, sizeof(buf), "%02d:%02d", total / 60, total % 60);
    return buf;
}

// Toque sem roubar o foco do player (o construtor simples da borealis daria
// o foco à view tocada, e os botões do controle parariam de responder).
void onTap(brls::View* view, std::function<void()> action) {
    view->addGestureRecognizer(new brls::TapGestureRecognizer(
        [action](brls::TapGestureStatus status, brls::Sound*) {
            if (status.state == brls::GestureState::END && action) action();
        }));
}

brls::Label* makeLabel(float size, const std::string& text) {
    brls::Label* label = new brls::Label();
    label->setFontSize(size);
    label->setTextColor(nvgRGB(255, 255, 255));
    label->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    label->setText(text);
    return label;
}

}  // namespace

brls::Box* PlayerControls::makeButton(const std::string& text, const std::string& key,
                                      std::function<void()> action, brls::Label** textLabel) {
    brls::Box* button = new brls::Box();
    button->setAxis(brls::Axis::COLUMN);
    button->setAlignItems(brls::AlignItems::CENTER);
    button->setJustifyContent(brls::JustifyContent::CENTER);
    button->setWidth(94);
    button->setHeight(52);
    button->setMarginLeft(3);
    button->setMarginRight(3);
    button->setCornerRadius(8);
    button->setBackgroundColor(nvgRGBA(255, 255, 255, 36));

    brls::Label* label = makeLabel(16, text);
    button->addView(label);
    brls::Label* keyLabel = makeLabel(11, key);
    keyLabel->setTextColor(nvgRGB(2, 177, 244));
    button->addView(keyLabel);
    if (textLabel) *textLabel = label;

    onTap(button, [this, action]() {
        if (action) action();
        show();
    });
    return button;
}

PlayerControls::PlayerControls(bool seekable, bool hasNeighbors, Actions callbacks)
    : actions(std::move(callbacks)) {
    setAxis(brls::Axis::COLUMN);
    setPositionType(brls::PositionType::ABSOLUTE);
    setPositionTop(0);
    setPositionLeft(0);
    setPositionRight(0);
    setPositionBottom(0);
    setAlignItems(brls::AlignItems::STRETCH);

    brls::Box* toastRow = new brls::Box();
    toastRow->setHeight(56);
    toastRow->setJustifyContent(brls::JustifyContent::CENTER);
    toastRow->setAlignItems(brls::AlignItems::CENTER);
    toastLabel = makeLabel(22, "");
    toastLabel->setBackgroundColor(nvgRGBA(0, 0, 0, 190));
    toastLabel->setCornerRadius(8);
    toastLabel->setVisibility(brls::Visibility::GONE);
    toastRow->addView(toastLabel);
    addView(toastRow);

    // Área central: tocar mostra/esconde a barra (ou continua, se pausado).
    brls::Box* middle = new brls::Box();
    middle->setGrow(1.0f);
    middle->setAxis(brls::Axis::COLUMN);
    middle->setAlignItems(brls::AlignItems::CENTER);
    middle->setJustifyContent(brls::JustifyContent::CENTER);
    onTap(middle, [this]() {
        if (sticky) {
            if (actions.playPause) actions.playPause();
        } else if (bar->getVisibility() == brls::Visibility::VISIBLE) {
            hide();
        } else {
            show();
        }
    });

    stateBox = new brls::Box();
    stateBox->setAxis(brls::Axis::COLUMN);
    stateBox->setAlignItems(brls::AlignItems::CENTER);
    stateBox->setPadding(18, 34, 18, 34);
    stateBox->setCornerRadius(14);
    stateBox->setBackgroundColor(nvgRGBA(0, 0, 0, 170));
    stateBox->setVisibility(brls::Visibility::GONE);
    // Ícone de pausa desenhado: a fonte do app não tem o símbolo.
    pauseIcon = new brls::Box();
    pauseIcon->setMarginBottom(10);
    for (int i = 0; i < 2; i++) {
        brls::Rectangle* stripe = new brls::Rectangle(nvgRGB(255, 255, 255));
        stripe->setWidth(16);
        stripe->setHeight(56);
        stripe->setMarginLeft(7);
        stripe->setMarginRight(7);
        pauseIcon->addView(stripe);
    }
    stateBox->addView(pauseIcon);
    stateLabel = makeLabel(22, "Pausado");
    stateBox->addView(stateLabel);
    middle->addView(stateBox);
    addView(middle);

    bar = new brls::Box();
    bar->setAxis(brls::Axis::COLUMN);
    bar->setAlignItems(brls::AlignItems::STRETCH);
    bar->setPadding(8, 20, 12, 20);
    bar->setBackgroundColor(nvgRGBA(0, 0, 0, 170));

    if (seekable) {
        timeLabel = makeLabel(16, "--:-- / --:--");
        timeLabel->setHorizontalAlign(brls::HorizontalAlign::RIGHT);
        bar->addView(timeLabel);

        // Faixa tocável mais alta que o traço, para o dedo acertar.
        brls::Box* track = new brls::Box();
        track->setHeight(24);
        track->setMarginBottom(6);
        track->setJustifyContent(brls::JustifyContent::CENTER);
        brls::Rectangle* background = new brls::Rectangle(nvgRGBA(255, 255, 255, 60));
        background->setGrow(1.0f);
        background->setHeight(6);
        background->setCornerRadius(3);
        track->addView(background);
        progressFill = new brls::Rectangle(nvgRGB(2, 177, 244));
        progressFill->setPositionType(brls::PositionType::ABSOLUTE);
        progressFill->setPositionTop(9);
        progressFill->setPositionLeft(0);
        progressFill->setHeight(6);
        progressFill->setWidth(0);
        progressFill->setCornerRadius(3);
        track->addView(progressFill);
        // Filme/episódio é sempre tela cheia: largura menos as margens.
        progressWidth = brls::Application::contentWidth - 40;

        // Arrastar: só busca de verdade ao soltar.
        track->addGestureRecognizer(new brls::PanGestureRecognizer(
            [this](brls::PanGestureStatus status, brls::Sound*) {
                if (progressWidth <= 0 || duration <= 0) return;
                static float startFraction = 0;
                if (status.state == brls::GestureState::UNSURE) return;
                if (status.state == brls::GestureState::INTERRUPTED || status.state == brls::GestureState::FAILED) {
                    dragging = false;
                    return;
                }
                if (status.state == brls::GestureState::START) {
                    dragging = true;
                    startFraction = progressFill->getWidth() / progressWidth;
                    show();
                }
                float delta = status.position.x - status.startPosition.x;
                float fraction = std::min(1.0f, std::max(0.0f, startFraction + delta / progressWidth));
                progressFill->setWidth(progressWidth * fraction);
                timeLabel->setText(formatTime(fraction * duration) + " / " + formatTime(duration));
                if (status.state == brls::GestureState::END) {
                    dragging = false;
                    if (actions.seekTo) actions.seekTo(fraction);
                    show();
                }
            },
            brls::PanAxis::HORIZONTAL));
        bar->addView(track);
    }

    brls::Box* row = new brls::Box();
    row->setJustifyContent(brls::JustifyContent::CENTER);
    if (hasNeighbors) row->addView(makeButton("Anterior", "L", actions.previous));
    if (seekable) row->addView(makeButton("-30 s", "Esquerda", actions.rewind));
    row->addView(makeButton("Pausar", "A", actions.playPause, &playLabel));
    if (seekable) row->addView(makeButton("+30 s", "Direita", actions.forward));
    if (hasNeighbors) row->addView(makeButton("Próximo", "R", actions.next));
    row->addView(makeButton("Vol -", "ZL", actions.volumeDown));
    row->addView(makeButton("Vol +", "ZR", actions.volumeUp));
    row->addView(makeButton("Mudo", "-", actions.mute, &muteLabel));
    row->addView(makeButton("Áudio/Leg.", "X", actions.options));
    bar->addView(row);

    bar->setVisibility(brls::Visibility::INVISIBLE);
    addView(bar);
}

PlayerControls::~PlayerControls() {
    *alive = false;
}

void PlayerControls::setTime(double position, double total) {
    duration = total;
    if (!timeLabel || dragging) return;
    timeLabel->setText(formatTime(position) + " / " + (total > 0 ? formatTime(total) : "--:--"));
    double ratio = total > 0 ? std::min(1.0, std::max(0.0, position / total)) : 0.0;
    progressFill->setWidth(progressWidth * static_cast<float>(ratio));
}

void PlayerControls::setState(bool paused, bool ended, bool muted) {
    bool wasSticky = sticky;
    sticky = paused || ended;
    playLabel->setText(ended ? "Rever" : paused ? "Continuar" : "Pausar");
    muteLabel->setText(muted ? "Com som" : "Mudo");
    pauseIcon->setVisibility(ended ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
    stateLabel->setText(ended ? "Fim do vídeo" : "Pausado");
    stateBox->setVisibility(sticky ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    if (sticky != wasSticky) show();
}

void PlayerControls::setBarVisible(bool visible) {
    bar->setVisibility(visible ? brls::Visibility::VISIBLE : brls::Visibility::INVISIBLE);
    if (actions.barVisible) actions.barVisible(visible);
}

void PlayerControls::show() {
    setBarVisible(true);
    if (hideToken != 0) {
        brls::cancelDelay(hideToken);
        hideToken = 0;
    }
    if (sticky) return;
    auto aliveFlag = alive;
    hideToken = brls::delay(4000, [this, aliveFlag]() {
        if (!*aliveFlag) return;
        hideToken = 0;
        if (!sticky && !dragging) setBarVisible(false);
    });
}

void PlayerControls::hide() {
    if (!sticky) setBarVisible(false);
}

void PlayerControls::toast(const std::string& message) {
    toastLabel->setText("  " + message + "  ");
    toastLabel->setVisibility(brls::Visibility::VISIBLE);
    if (toastToken != 0) brls::cancelDelay(toastToken);
    auto aliveFlag = alive;
    toastToken = brls::delay(1500, [this, aliveFlag]() {
        if (!*aliveFlag) return;
        toastToken = 0;
        toastLabel->setVisibility(brls::Visibility::GONE);
    });
}
