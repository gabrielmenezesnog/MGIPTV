#pragma once

// Sistema visual do app: cores, ícones e os componentes usados pelas telas.
#include <borealis.hpp>
#include <functional>
#include <string>
#include <vector>

namespace ui {

inline NVGcolor bg() { return nvgRGB(14, 17, 22); }
inline NVGcolor rail() { return nvgRGB(10, 12, 16); }
inline NVGcolor s1() { return nvgRGB(23, 27, 34); }
inline NVGcolor s2() { return nvgRGB(33, 39, 51); }
inline NVGcolor s3() { return nvgRGB(44, 52, 66); }
inline NVGcolor line() { return nvgRGBA(255, 255, 255, 20); }
inline NVGcolor t1() { return nvgRGB(244, 246, 248); }
inline NVGcolor t2() { return nvgRGB(169, 179, 193); }
inline NVGcolor t3() { return nvgRGB(124, 135, 151); }
inline NVGcolor accent() { return nvgRGB(2, 177, 244); }
inline NVGcolor accentSoft() { return nvgRGBA(2, 177, 244, 36); }
inline NVGcolor onAccent() { return nvgRGB(6, 20, 28); }
inline NVGcolor liveRed() { return nvgRGB(200, 24, 32); }
inline NVGcolor danger() { return nvgRGB(255, 92, 100); }
inline NVGcolor ok() { return nvgRGB(61, 214, 140); }
inline NVGcolor glass() { return nvgRGBA(10, 12, 16, 215); }
inline NVGcolor clear() { return nvgRGBA(0, 0, 0, 0); }

// Códigos da Material Icons (resources/material).
namespace icon {
constexpr const char* live = "\uE639";
constexpr const char* movie = "\uE02C";
constexpr const char* series = "\uE04A";
constexpr const char* heart = "\uE87D";
constexpr const char* heartEmpty = "\uE87E";
constexpr const char* history = "\uE889";
constexpr const char* check = "\uE5CA";
constexpr const char* folder = "\uE2C7";
constexpr const char* search = "\uE8B6";
constexpr const char* menu = "\uE429";
constexpr const char* dice = "\uEB40";
constexpr const char* trash = "\uE872";
constexpr const char* error = "\uE001";
constexpr const char* offline = "\uE2C1";
constexpr const char* info = "\uE88E";
constexpr const char* update = "\uE62A";
constexpr const char* logout = "\uE879";
constexpr const char* close = "\uE5CD";
constexpr const char* play = "\uE037";
constexpr const char* pause = "\uE034";
constexpr const char* next = "\uE044";
constexpr const char* previous = "\uE045";
constexpr const char* rewind = "\uE05A";
constexpr const char* forward = "\uE057";
constexpr const char* restart = "\uE042";
constexpr const char* volume = "\uE050";
constexpr const char* mute = "\uE04F";
constexpr const char* captions = "\uE048";
}  // namespace icon

// Glifos dos botões do controle (fonte de botões da borealis).
namespace key {
constexpr const char* a = "\uE0E0";
constexpr const char* b = "\uE0E1";
constexpr const char* x = "\uE0E2";
constexpr const char* y = "\uE0E3";
constexpr const char* l = "\uE0E4";
constexpr const char* r = "\uE0E5";
constexpr const char* zl = "\uE0E6";
constexpr const char* zr = "\uE0E7";
constexpr const char* plus = "\uE0EF";
constexpr const char* minus = "\uE0F0";
constexpr const char* left = "\uE0ED";
constexpr const char* right = "\uE0EE";
}  // namespace key

void applyTheme();

brls::Label* label(const std::string& text, float size, NVGcolor color);
// Uma linha só, cortada com reticências (rola quando focada).
brls::Label* line1(const std::string& text, float size, NVGcolor color, float width);
brls::Box* row();
brls::Box* column();
brls::Box* spacer();
// Toque sem transferir o foco para a view tocada.
void onTap(brls::View* view, std::function<void()> action);
// Toque que foca e aciona a view (botões).
void clickable(brls::View* view, std::function<void()> action);
bool focusInside(brls::View* container);
std::string minutesLeft(double seconds);
std::string clockTime(double seconds);
std::string currentTime();

// Imagem remota pela fila de downloads.
void loadImage(brls::Image* image, const std::string& url);

class Icon : public brls::Label {
  public:
    Icon(const std::string& glyph, float size, NVGcolor color);
};

// Arco girando; aparece 150 ms depois de entrar na tela, para não piscar.
class Spinner : public brls::View {
  public:
    explicit Spinner(float size = 56);
    void draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
              brls::FrameContext* ctx) override;

  private:
    double since = 0, last = 0;
};

enum class ButtonKind { Primary, Secondary, Chip, Danger };

class Button : public brls::Box {
  public:
    Button(const std::string& glyph, const std::string& text, ButtonKind kind, std::function<void()> action);
    void setText(const std::string& text);
    void setGlyph(const std::string& glyph);
    void setSelected(bool selected);
    void setBusy(bool busy);
    void onFocusGained() override;
    void onFocusLost() override;
    std::function<void()> onFocused;

  private:
    ButtonKind kind;
    bool selected = false, focused = false, busy = false;
    Icon* iconView = nullptr;
    Spinner* spinner = nullptr;
    brls::Label* textView = nullptr;
    std::function<void()> action;
    void paint();
};

// Área de carregamento, vazio ou erro, sobreposta ao conteúdo.
class StatusPane : public brls::Box {
  public:
    StatusPane();
    void loading();
    void message(const std::string& glyph, const std::string& title, const std::string& text,
                 const std::string& button = "", std::function<void()> action = nullptr, bool isError = false);
    void hide();
    bool isShown();
    // Para onde o foco vai enquanto o conteúdo é trocado.
    brls::View* focusTarget();
    brls::View* getDefaultFocus() override;

  private:
    Spinner* spinner;
    Icon* iconView;
    brls::Label* title;
    brls::Label* text;
    brls::Box* buttonHolder;
    brls::Box* anchor;
    Button* button = nullptr;
    void prepare();
};

struct Hint {
    std::string glyph, text;
    std::function<void()> action;
};

class HintBar : public brls::Box {
  public:
    HintBar();
    void set(const std::vector<Hint>& hints);
};

// Título da tela, subtítulo, ações e relógio.
class Header : public brls::Box {
  public:
    explicit Header(const std::string& title);
    void setSubtitle(const std::string& text);
    void addAction(brls::View* view);
    void draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
              brls::FrameContext* ctx) override;

  private:
    brls::Label* subtitle;
    brls::Box* actions;
    brls::Label* clock;
    std::string lastClock;
};

struct DialogAction {
    std::string text;
    std::function<void()> run;  // roda depois que o diálogo sai
    ButtonKind kind = ButtonKind::Secondary;
    std::string glyph;
};

// O primeiro botão recebe o foco; B cancela quando `cancelable`.
brls::Dialog* showDialog(const std::string& title, const std::string& text, const std::vector<DialogAction>& actions,
                         bool vertical = false, bool cancelable = true, brls::View* extra = nullptr);

void toast(const std::string& text);

}  // namespace ui
