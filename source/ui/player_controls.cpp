#include "ui/player_controls.hpp"

#include <algorithm>

namespace {

constexpr float kBarWidth = 1280 - 2 * 48 - 2 * 80;

NVGcolor white() { return nvgRGB(255, 255, 255); }

// Escurece o vídeo atrás dos textos, sem uma faixa dura.
class Gradient : public brls::Box {
  public:
    Gradient(int from, int to) : from(from), to(to) {}

    void draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
              brls::FrameContext* ctx) override {
        nvgBeginPath(vg);
        nvgRect(vg, x, y, width, height);
        nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x, y + height, a(nvgRGBA(0, 0, 0, from)),
                                           a(nvgRGBA(0, 0, 0, to))));
        nvgFill(vg);
        Box::draw(vg, x, y, width, height, style, ctx);
    }

  private:
    int from, to;
};

brls::Box* disc(float size, NVGcolor color) {
    auto* box = new brls::Box();
    box->setWidth(size);
    box->setHeight(size);
    box->setCornerRadius(size / 2);
    box->setBackgroundColor(color);
    box->setAlignItems(brls::AlignItems::CENTER);
    box->setJustifyContent(brls::JustifyContent::CENTER);
    return box;
}

void show_(brls::View* view, bool visible) {
    view->setVisibility(visible ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
}

}  // namespace

brls::Box* PlayerControls::makeButton(const char* glyph, const char* key, std::function<void()> action,
                                      ui::Icon** iconOut, bool primary) {
    auto* holder = ui::column();
    holder->setWidth(76);
    holder->setAlignItems(brls::AlignItems::CENTER);
    auto* circle = disc(primary ? 60 : 52, primary ? ui::accent() : nvgRGBA(255, 255, 255, 30));
    auto* icon = new ui::Icon(glyph, 28, primary ? ui::onAccent() : white());
    circle->addView(icon);
    // Mesma faixa para todos: o botão principal é maior, e sem isto o centro
    // dele (e o glifo embaixo) ficava mais baixo que o dos outros.
    auto* slot = ui::row();
    slot->setHeight(60);
    slot->setJustifyContent(brls::JustifyContent::CENTER);
    slot->addView(circle);
    holder->addView(slot);
    auto* hint = ui::label(key, 18, ui::t2());
    hint->setMarginTop(4);
    holder->addView(hint);
    if (iconOut) *iconOut = icon;
    ui::onTap(holder, [this, action]() {
        if (action) action();
        show();
    });
    return holder;
}

PlayerControls::PlayerControls(bool live, Actions callbacks) : live(live), actions(std::move(callbacks)) {
    setAxis(brls::Axis::COLUMN);
    setPositionType(brls::PositionType::ABSOLUTE);
    setPositionTop(0);
    setPositionLeft(0);
    setWidth(1280);
    setHeight(720);

    // Tocar no vídeo mostra ou esconde os controles.
    auto* touch = new brls::Box();
    touch->setPositionType(brls::PositionType::ABSOLUTE);
    touch->setPositionTop(112);
    touch->setPositionLeft(0);
    touch->setWidth(1280);
    touch->setHeight(720 - 112 - 200);
    ui::onTap(touch, [this]() {
        if (sticky && actions.playPause)
            actions.playPause();
        else
            toggle();
    });
    addView(touch);

    top = new Gradient(200, 0);
    top->setAxis(brls::Axis::ROW);
    top->setHeight(112);
    top->setPadding(20, 48, 0, 48);
    auto* names = ui::column();
    overline = ui::line1("", 14, ui::t2(), 900);
    names->addView(overline);
    title = ui::line1("", 20, white(), 900);
    title->setMarginTop(4);
    names->addView(title);
    top->addView(names);
    top->addView(ui::spacer());
    clock = ui::label(ui::currentTime(), 16, white());
    top->addView(clock);
    addView(top);

    auto* middle = new brls::Box();
    middle->setGrow(1.0f);
    middle->setAlignItems(brls::AlignItems::CENTER);
    middle->setJustifyContent(brls::JustifyContent::CENTER);
    stateBox = disc(96, ui::glass());
    stateIcon = new ui::Icon(ui::icon::pause, 48, white());
    stateBox->addView(stateIcon);
    middle->addView(stateBox);
    addView(middle);

    bottom = new Gradient(0, 220);
    bottom->setAxis(brls::Axis::COLUMN);
    bottom->setHeight(200);
    bottom->setJustifyContent(brls::JustifyContent::FLEX_END);
    bottom->setPadding(0, 48, 20, 48);

    if (live) {
        auto* info = ui::row();
        auto* badge = ui::row();
        badge->setHeight(24);
        badge->setPadding(0, 8, 0, 8);
        badge->setCornerRadius(6);
        badge->setBackgroundColor(ui::liveRed());
        badge->addView(ui::label("AO VIVO", 14, white()));
        info->addView(badge);
        nowLabel = ui::line1("", 16, white(), 1000);
        nowLabel->setMarginLeft(12);
        info->addView(nowLabel);
        bottom->addView(info);
        nextLabel = ui::line1(" ", 14, ui::t2(), 1100);
        nextLabel->setMarginTop(8);
        nextLabel->setMarginBottom(12);
        bottom->addView(nextLabel);
    } else {
        auto* seek = ui::row();
        seek->setHeight(32);
        seek->setMarginBottom(12);
        elapsed = ui::line1("--:--", 16, white(), 80);
        seek->addView(elapsed);
        auto* track = new brls::Box();
        track->setWidth(kBarWidth);
        track->setHeight(32);
        auto* background = new brls::Rectangle(nvgRGBA(255, 255, 255, 60));
        background->setPositionType(brls::PositionType::ABSOLUTE);
        background->setPositionTop(13);
        background->setPositionLeft(0);
        background->setWidth(kBarWidth);
        background->setHeight(6);
        background->setCornerRadius(3);
        track->addView(background);
        progressFill = new brls::Rectangle(ui::accent());
        progressFill->setPositionType(brls::PositionType::ABSOLUTE);
        progressFill->setPositionTop(13);
        progressFill->setPositionLeft(0);
        progressFill->setHeight(6);
        progressFill->setWidth(0);
        progressFill->setCornerRadius(3);
        track->addView(progressFill);
        knob = disc(14, white());
        knob->setPositionType(brls::PositionType::ABSOLUTE);
        knob->setPositionTop(9);
        knob->setPositionLeft(-7);
        track->addView(knob);
        // Arrastar: só busca de verdade ao soltar.
        track->addGestureRecognizer(new brls::PanGestureRecognizer(
            [this](brls::PanGestureStatus status, brls::Sound*) {
                if (duration <= 0) return;
                static float startFraction = 0;
                if (status.state == brls::GestureState::UNSURE) return;
                if (status.state == brls::GestureState::INTERRUPTED || status.state == brls::GestureState::FAILED) {
                    dragging = false;
                    return;
                }
                if (status.state == brls::GestureState::START) {
                    dragging = true;
                    startFraction = progressFill->getWidth() / kBarWidth;
                    show();
                }
                float delta = status.position.x - status.startPosition.x;
                float fraction = std::min(1.0f, std::max(0.0f, startFraction + delta / kBarWidth));
                setProgress(fraction);
                elapsed->setText(ui::clockTime(fraction * duration));
                if (status.state == brls::GestureState::END) {
                    dragging = false;
                    if (actions.seekTo) actions.seekTo(fraction);
                    show();
                }
            },
            brls::PanAxis::HORIZONTAL));
        seek->addView(track);
        total = ui::line1("--:--", 16, white(), 80);
        total->setHorizontalAlign(brls::HorizontalAlign::RIGHT);
        seek->addView(total);
        bottom->addView(seek);
    }

    auto* buttons = ui::row();
    buttons->setAlignItems(brls::AlignItems::FLEX_START);
    buttons->setJustifyContent(brls::JustifyContent::CENTER);
    previousButton = makeButton(ui::icon::previous, ui::key::l, actions.previous);
    buttons->addView(previousButton);
    if (!live) buttons->addView(makeButton(ui::icon::rewind, ui::key::left, actions.rewind));
    buttons->addView(makeButton(ui::icon::pause, ui::key::a, actions.playPause, &playIcon, true));
    if (!live) buttons->addView(makeButton(ui::icon::forward, ui::key::right, actions.forward));
    nextButton = makeButton(ui::icon::next, ui::key::r, actions.next);
    buttons->addView(nextButton);
    auto* volume = makeButton(ui::icon::volume, ui::key::minus, actions.mute, &muteIcon);
    volume->setMarginLeft(48);
    buttons->addView(volume);
    buttons->addView(makeButton(ui::icon::captions, ui::key::y, actions.options));
    buttons->addView(makeButton(ui::icon::heartEmpty, ui::key::x, actions.favorite, &favoriteIcon));
    bottom->addView(buttons);
    addView(bottom);

    toastLabel = ui::label("", 16, white());
    toastLabel->setPositionType(brls::PositionType::ABSOLUTE);
    toastLabel->setPositionTop(88);
    toastLabel->setPositionLeft(440);
    toastLabel->setWidth(400);
    toastLabel->setHeight(40);
    toastLabel->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    toastLabel->setBackgroundColor(ui::glass());
    toastLabel->setCornerRadius(20);
    toastLabel->setSingleLine(true);
    show_(toastLabel, false);
    addView(toastLabel);

    // Logo abaixo do spinner do centro.
    noticeLabel = ui::label("", 16, white());
    noticeLabel->setPositionType(brls::PositionType::ABSOLUTE);
    noticeLabel->setPositionTop(420);
    noticeLabel->setPositionLeft(440);
    noticeLabel->setWidth(400);
    noticeLabel->setHeight(40);
    noticeLabel->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    noticeLabel->setBackgroundColor(ui::glass());
    noticeLabel->setCornerRadius(20);
    noticeLabel->setSingleLine(true);
    show_(noticeLabel, false);
    addView(noticeLabel);

    nextCard = ui::column();
    nextCard->setPositionType(brls::PositionType::ABSOLUTE);
    nextCard->setPositionRight(48);
    nextCard->setPositionBottom(200);
    nextCard->setWidth(400);
    nextCard->setPadding(16, 20, 16, 20);
    nextCard->setCornerRadius(16);
    nextCard->setBackgroundColor(ui::glass());
    nextCountdown = ui::label("", 14, ui::t2());
    nextCard->addView(nextCountdown);
    nextTitle = ui::line1("", 18, white(), 360);
    nextTitle->setMarginTop(6);
    nextCard->addView(nextTitle);
    auto* choices = ui::row();
    choices->setMarginTop(10);
    auto* watch = ui::label(std::string(ui::key::a) + " Assistir agora", 16, ui::accent());
    ui::onTap(watch, [this]() {
        if (actions.next) actions.next();
    });
    choices->addView(watch);
    auto* cancel = ui::label(std::string(ui::key::b) + " Cancelar", 16, ui::t2());
    cancel->setMarginLeft(24);
    ui::onTap(cancel, [this]() {
        if (actions.cancelNext) actions.cancelNext();
    });
    choices->addView(cancel);
    nextCard->addView(choices);
    show_(nextCard, false);
    addView(nextCard);

    show_(stateBox, false);
    setBarVisible(false);
}

PlayerControls::~PlayerControls() {
    *alive = false;
}

void PlayerControls::setTitle(const std::string& over, const std::string& text) {
    overline->setText(over);
    title->setText(text);
}

void PlayerControls::setProgramme(const std::string& now, const std::string& next) {
    if (!nowLabel) return;
    nowLabel->setText(now);
    nextLabel->setText(next.empty() ? " " : next);
}

void PlayerControls::setNeighbors(bool any, bool hasPrevious, bool hasNext) {
    // Sem lista, os botões somem: nunca há botão que não faz nada.
    show_(previousButton, any);
    show_(nextButton, any);
    previousButton->setAlpha(hasPrevious ? 1.0f : 0.35f);
    nextButton->setAlpha(hasNext ? 1.0f : 0.35f);
}

void PlayerControls::setProgress(float fraction) {
    progressFill->setWidth(kBarWidth * fraction);
    knob->setPositionLeft(kBarWidth * fraction - 7);
}

void PlayerControls::setTime(double position, double length) {
    duration = length;
    if (!elapsed || dragging) return;
    elapsed->setText(ui::clockTime(position));
    total->setText(length > 0 ? ui::clockTime(length) : "--:--");
    double ratio = length > 0 ? std::min(1.0, std::max(0.0, position / length)) : 0.0;
    setProgress(static_cast<float>(ratio));
}

void PlayerControls::setState(bool paused, bool ended, bool muted) {
    bool wasSticky = sticky;
    sticky = paused || ended;
    playIcon->setText(ended ? ui::icon::restart : paused ? ui::icon::play : ui::icon::pause);
    stateIcon->setText(ended ? ui::icon::restart : ui::icon::pause);
    muteIcon->setText(muted ? ui::icon::mute : ui::icon::volume);
    show_(stateBox, sticky);
    if (sticky != wasSticky) show();
}

void PlayerControls::setFavorite(bool favorite) {
    favoriteIcon->setText(favorite ? ui::icon::heart : ui::icon::heartEmpty);
    favoriteIcon->setTextColor(favorite ? ui::danger() : white());
}

void PlayerControls::showNextCard(const std::string& name, int seconds) {
    nextCountdown->setText("A seguir em " + std::to_string(seconds) + " s");
    nextTitle->setText(name);
    show_(nextCard, true);
}

void PlayerControls::hideNextCard() { show_(nextCard, false); }

bool PlayerControls::isNextCardShown() { return nextCard->getVisibility() == brls::Visibility::VISIBLE; }

void PlayerControls::setBarVisible(bool visible) {
    auto visibility = visible ? brls::Visibility::VISIBLE : brls::Visibility::INVISIBLE;
    top->setVisibility(visibility);
    bottom->setVisibility(visibility);
    if (actions.barVisible) actions.barVisible(visible);
}

bool PlayerControls::isBarShown() { return bottom->getVisibility() == brls::Visibility::VISIBLE; }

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

void PlayerControls::toggle() {
    if (isBarShown())
        hide();
    else
        show();
}

void PlayerControls::toast(const std::string& message) {
    toastLabel->setText(message);
    show_(toastLabel, true);
    if (toastToken != 0) brls::cancelDelay(toastToken);
    auto aliveFlag = alive;
    toastToken = brls::delay(1800, [this, aliveFlag]() {
        if (!*aliveFlag) return;
        toastToken = 0;
        show_(toastLabel, false);
    });
}

void PlayerControls::setNotice(const std::string& message) {
    noticeLabel->setText(message);
    show_(noticeLabel, !message.empty());
}

void PlayerControls::draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
                          brls::FrameContext* ctx) {
    if (isBarShown()) {
        std::string now = ui::currentTime();
        if (now != clock->getFullText()) clock->setText(now);
    }
    Box::draw(vg, x, y, width, height, style, ctx);
}
