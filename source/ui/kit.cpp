#include "ui/kit.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>

#include "data/http_client.hpp"
#include "data/task_queue.hpp"

namespace ui {

namespace {

double nowSeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace

void applyTheme() {
    brls::Theme& dark = brls::Theme::getDarkTheme();
    const std::pair<const char*, NVGcolor> colors[] = {
        {"brls/background", bg()},
        {"brls/clear", bg()},
        {"brls/text", t1()},
        {"brls/text_disabled", t3()},
        {"brls/accent", accent()},
        {"brls/click_pulse", accentSoft()},
        {"brls/highlight/background", s2()},
        {"brls/highlight/color1", accent()},
        {"brls/highlight/color2", nvgRGB(94, 207, 255)},
        {"brls/sidebar/separator", clear()},
        {"brls/applet_frame/separator", line()},
        {"brls/header/border", line()},
        {"brls/list/listItem_value_color", accent()},
        {"brls/slider/line_filled", accent()},
        {"brls/button/primary_enabled_background", accent()},
        {"brls/button/primary_enabled_text", onAccent()},
        {"brls/button/default_enabled_background", s2()},
        {"brls/spinner/bar_color", nvgRGBA(2, 177, 244, 70)},
    };
    for (const auto& color : colors) dark.addColor(color.first, color.second);
    brls::Application::getStyle().addMetric("brls/highlight/stroke_width", 4);
}

brls::Label* label(const std::string& text, float size, NVGcolor color) {
    auto* view = new brls::Label();
    view->setFontSize(size);
    view->setTextColor(color);
    view->setText(text);
    return view;
}

brls::Label* line1(const std::string& text, float size, NVGcolor color, float width) {
    auto* view = label(text, size, color);
    view->setSingleLine(true);
    if (width > 0) view->setWidth(width);
    return view;
}

brls::Box* row() {
    auto* box = new brls::Box();
    box->setAxis(brls::Axis::ROW);
    box->setAlignItems(brls::AlignItems::CENTER);
    return box;
}

brls::Box* column() {
    auto* box = new brls::Box();
    box->setAxis(brls::Axis::COLUMN);
    return box;
}

brls::Box* spacer() {
    auto* box = new brls::Box();
    box->setGrow(1.0f);
    return box;
}

void onTap(brls::View* view, std::function<void()> action) {
    view->addGestureRecognizer(new brls::TapGestureRecognizer(
        [action](brls::TapGestureStatus status, brls::Sound*) {
            if (status.state == brls::GestureState::END && action) action();
        }));
}

void clickable(brls::View* view, std::function<void()> action) {
    view->registerClickAction([action](brls::View*) {
        if (action) action();
        return true;
    });
    view->addGestureRecognizer(new brls::TapGestureRecognizer(view));
}

bool focusInside(brls::View* container) {
    for (brls::View* view = brls::Application::getCurrentFocus(); view; view = view->getParent()) {
        if (view == container) return true;
    }
    return false;
}

std::string minutesLeft(double seconds) {
    int minutes = std::max(1, static_cast<int>(std::ceil(seconds / 60.0)));
    if (minutes < 60) return "Restam " + std::to_string(minutes) + " min";
    return "Restam " + std::to_string(minutes / 60) + " h " + std::to_string(minutes % 60) + " min";
}

std::string clockTime(double seconds) {
    int total = seconds > 0 && seconds < 360000 ? static_cast<int>(seconds) : 0;
    char buffer[24];
    if (total >= 3600)
        snprintf(buffer, sizeof(buffer), "%d:%02d:%02d", total / 3600, total / 60 % 60, total % 60);
    else
        snprintf(buffer, sizeof(buffer), "%02d:%02d", total / 60, total % 60);
    return buffer;
}

std::string currentTime() {
    time_t now = time(nullptr);
    struct tm local{};
    if (!localtime_r(&now, &local)) return "";
    char buffer[8];
    strftime(buffer, sizeof(buffer), "%H:%M", &local);
    return buffer;
}

void loadImage(brls::Image* image, const std::string& url) {
    if (url.empty()) return;
    image->setImageAsync([url](std::function<void(const std::string&, size_t)> finish) {
        iptv::runImage([url, finish](bool cancelled) {
            if (cancelled) {
                finish("", 0);
                return;
            }
            iptv::HttpResponse response = iptv::httpGetWithTimeout(url, 6L);
            finish(response.body, response.ok ? response.body.size() : 0);
        });
    });
}

Icon::Icon(const std::string& glyph, float size, NVGcolor color) {
    // Vários códigos colidem com a fonte dos botões: fixa a dos ícones.
    font = brls::Application::getFont(brls::FONT_MATERIAL_ICONS);
    setFontSize(size);
    setTextColor(color);
    setText(glyph);
    setAutoAnimate(false);
}

Spinner::Spinner(float size) {
    setWidth(size);
    setHeight(size);
}

void Spinner::draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style,
                   brls::FrameContext*) {
    double now = nowSeconds();
    if (now - last > 0.2) since = now;
    last = now;
    if (now - since < 0.15) return;

    float stroke = std::max(2.5f, width / 11.0f);
    float radius = std::min(width, height) / 2 - stroke / 2;
    float cx = x + width / 2, cy = y + height / 2;
    float start = static_cast<float>(std::fmod(now, 0.9) / 0.9 * 2 * NVG_PI);

    nvgSave(vg);
    nvgStrokeWidth(vg, stroke);
    nvgBeginPath(vg);
    nvgCircle(vg, cx, cy, radius);
    nvgStrokeColor(vg, a(nvgRGBA(255, 255, 255, 26)));
    nvgStroke(vg);
    nvgBeginPath(vg);
    nvgArc(vg, cx, cy, radius, start, start + NVG_PI * 1.5f, NVG_CW);
    nvgLineCap(vg, NVG_ROUND);
    nvgStrokeColor(vg, a(accent()));
    nvgStroke(vg);
    nvgRestore(vg);
}

Button::Button(const std::string& glyph, const std::string& text, ButtonKind kind, std::function<void()> action)
    : kind(kind), action(std::move(action)) {
    bool chip = kind == ButtonKind::Chip;
    setAxis(brls::Axis::ROW);
    setFocusable(true);
    setHeight(chip ? 40 : 48);
    setShrink(0);
    setAlignItems(brls::AlignItems::CENTER);
    setJustifyContent(brls::JustifyContent::CENTER);
    setPadding(0, chip ? 16 : 20, 0, chip ? 16 : 20);
    setCornerRadius(10);
    setHighlightCornerRadius(14);
    setHideHighlightBackground(true);
    if (!glyph.empty()) {
        iconView = new Icon(glyph, 22, t1());
        if (!text.empty()) iconView->setMarginRight(8);
        addView(iconView);
    }
    textView = label(text, chip ? 16 : 18, t1());
    textView->setSingleLine(true);
    if (!text.empty()) addView(textView);
    clickable(this, [this]() {
        if (!busy && this->action) this->action();
    });
    paint();
}

void Button::setText(const std::string& text) { textView->setText(text); }

void Button::setGlyph(const std::string& glyph) {
    if (iconView) iconView->setText(glyph);
}

void Button::setSelected(bool value) {
    selected = value;
    paint();
}

void Button::setBusy(bool value) {
    busy = value;
    if (!spinner && value) {
        spinner = new Spinner(20);
        spinner->setMarginRight(8);
        addView(spinner, 0);
    }
    if (spinner) spinner->setVisibility(value ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    if (iconView) iconView->setVisibility(value ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
}

void Button::onFocusGained() {
    Box::onFocusGained();
    focused = true;
    paint();
    if (onFocused) onFocused();
}

void Button::onFocusLost() {
    Box::onFocusLost();
    focused = false;
    paint();
}

void Button::paint() {
    NVGcolor background = s2(), foreground = t1();
    if (kind == ButtonKind::Primary) {
        background = accent();
        foreground = onAccent();
    } else if (kind == ButtonKind::Danger) {
        foreground = danger();
    } else if (kind == ButtonKind::Chip) {
        background = selected ? accentSoft() : (focused ? s3() : s1());
        foreground = selected ? accent() : (focused ? t1() : t2());
    }
    if (focused && kind == ButtonKind::Secondary) background = s3();
    setBackgroundColor(background);
    textView->setTextColor(foreground);
    if (iconView) iconView->setTextColor(foreground);
}

StatusPane::StatusPane() {
    setAxis(brls::Axis::COLUMN);
    setPositionType(brls::PositionType::ABSOLUTE);
    setPositionTop(0);
    setPositionLeft(0);
    setPositionRight(0);
    setPositionBottom(0);
    setAlignItems(brls::AlignItems::CENTER);
    setJustifyContent(brls::JustifyContent::CENTER);

    // Algo focável mesmo sem botão: sem isso o B deixa de responder.
    anchor = new brls::Box();
    anchor->setWidth(56);
    anchor->setHeight(56);
    anchor->setFocusable(true);
    anchor->setHideHighlight(true);
    anchor->setAlignItems(brls::AlignItems::CENTER);
    anchor->setJustifyContent(brls::JustifyContent::CENTER);
    spinner = new Spinner(56);
    anchor->addView(spinner);
    iconView = new Icon(icon::info, 56, t3());
    anchor->addView(iconView);
    addView(anchor);

    title = label("", 20, t1());
    title->setMarginTop(12);
    title->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    addView(title);
    text = label("", 16, t2());
    text->setMarginTop(8);
    text->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    addView(text);
    buttonHolder = row();
    buttonHolder->setMarginTop(24);
    addView(buttonHolder);
    hide();
}

void StatusPane::prepare() {
    setVisibility(brls::Visibility::VISIBLE);
    if (button) {
        if (focusInside(button)) brls::Application::giveFocus(anchor);
        buttonHolder->clearViews();
        button = nullptr;
    }
}

void StatusPane::loading() {
    prepare();
    spinner->setVisibility(brls::Visibility::VISIBLE);
    iconView->setVisibility(brls::Visibility::GONE);
    title->setVisibility(brls::Visibility::GONE);
    text->setVisibility(brls::Visibility::GONE);
}

void StatusPane::message(const std::string& glyph, const std::string& titleText, const std::string& body,
                         const std::string& buttonText, std::function<void()> action, bool isError) {
    bool hadFocus = focusInside(this);
    prepare();
    spinner->setVisibility(brls::Visibility::GONE);
    iconView->setVisibility(brls::Visibility::VISIBLE);
    iconView->setText(glyph);
    iconView->setTextColor(isError ? danger() : t3());
    title->setVisibility(brls::Visibility::VISIBLE);
    title->setText(titleText);
    text->setVisibility(body.empty() ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
    text->setText(body);
    if (!buttonText.empty()) {
        button = new Button("", buttonText, ButtonKind::Primary, std::move(action));
        buttonHolder->addView(button);
        if (hadFocus) brls::Application::giveFocus(button);
    }
}

void StatusPane::hide() { setVisibility(brls::Visibility::GONE); }

bool StatusPane::isShown() { return getVisibility() == brls::Visibility::VISIBLE; }

brls::View* StatusPane::focusTarget() {
    if (button) return button;
    return anchor;
}

brls::View* StatusPane::getDefaultFocus() { return isShown() ? focusTarget() : nullptr; }

HintBar::HintBar() {
    setAxis(brls::Axis::ROW);
    setHeight(44);
    setShrink(0);
    setAlignItems(brls::AlignItems::CENTER);
    setJustifyContent(brls::JustifyContent::FLEX_END);
    setPadding(0, 24, 0, 24);
    setBackgroundColor(rail());
}

void HintBar::set(const std::vector<Hint>& hints) {
    clearViews();
    for (const auto& hint : hints) {
        auto* item = row();
        item->setMarginLeft(24);
        item->setHeight(44);
        auto* glyph = label(hint.glyph, 20, t1());
        glyph->setMarginRight(6);
        item->addView(glyph);
        item->addView(label(hint.text, 14, t2()));
        if (hint.action) onTap(item, hint.action);
        addView(item);
    }
}

Header::Header(const std::string& titleText) {
    setAxis(brls::Axis::ROW);
    setHeight(64);
    setShrink(0);
    setAlignItems(brls::AlignItems::CENTER);
    setPadding(0, 24, 0, 24);
    addView(label(titleText, 26, t1()));
    subtitle = line1("", 16, t2(), 360);
    subtitle->setMarginLeft(12);
    addView(subtitle);
    addView(spacer());
    actions = row();
    addView(actions);
    if (brls::Application::getPlatform()->canShowBatteryLevel()) {
        brls::View* battery = brls::BatteryWidget::create();
        battery->setMarginLeft(20);
        addView(battery);
    }
    if (brls::Application::getPlatform()->canShowWirelessLevel()) {
        brls::View* wireless = brls::WirelessWidget::create();
        wireless->setMarginLeft(20);
        addView(wireless);
    }
    clock = label(currentTime(), 16, t2());
    clock->setMarginLeft(20);
    addView(clock);
}

void Header::setSubtitle(const std::string& text) { subtitle->setText(text); }

void Header::addAction(brls::View* view) {
    view->setMarginLeft(12);
    actions->addView(view);
}

void Header::draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
                  brls::FrameContext* ctx) {
    std::string now = currentTime();
    if (now != lastClock) {
        lastClock = now;
        clock->setText(now);
    }
    Box::draw(vg, x, y, width, height, style, ctx);
}

brls::Dialog* showDialog(const std::string& title, const std::string& text, const std::vector<DialogAction>& actions,
                         bool vertical, bool cancelable, brls::View* extra) {
    auto* content = column();
    content->setWidth(vertical ? 480 : 640);
    content->setPadding(32);
    content->addView(label(title, 20, t1()));
    if (!text.empty()) {
        auto* body = label(text, 16, t2());
        body->setMarginTop(12);
        body->setWidth(vertical ? 416 : 576);
        body->setIsWrapping(true);
        body->setLineHeight(1.4f);
        content->addView(body);
    }
    if (extra) {
        extra->setMarginTop(20);
        content->addView(extra);
    }
    auto* dialog = new brls::Dialog(content);
    dialog->setCancelable(false);

    auto* buttons = vertical ? column() : row();
    if (!actions.empty()) buttons->setMarginTop(24);
    if (!vertical) buttons->setJustifyContent(brls::JustifyContent::FLEX_END);
    brls::View* first = nullptr;
    for (const auto& action : actions) {
        auto run = action.run;
        auto* button = new Button(action.glyph, action.text, action.kind, [dialog, run]() {
            dialog->close([run]() {
                if (run) run();
            });
        });
        if (vertical) {
            button->setMarginTop(8);
            button->setJustifyContent(brls::JustifyContent::FLEX_START);
        } else {
            button->setMarginLeft(12);
        }
        if (!first) first = button;
        buttons->addView(button);
    }
    content->addView(buttons);
    content->registerAction("Voltar", brls::BUTTON_B, [dialog, cancelable](brls::View*) {
        if (cancelable) dialog->close();
        return true;
    });
    dialog->getAppletFrame()->setWidth(vertical ? 480 : 640);
    dialog->getAppletFrame()->setBackgroundColor(s1());
    dialog->getAppletFrame()->setCornerRadius(16);
    dialog->open();
    if (first) brls::Application::giveFocus(first);
    return dialog;
}

void toast(const std::string& text) { brls::Application::notify(text); }

}  // namespace ui
