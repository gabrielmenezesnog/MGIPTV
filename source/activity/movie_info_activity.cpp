#include "activity/movie_info_activity.hpp"

#include "activity/player_activity.hpp"
#include "data/task_queue.hpp"

MovieInfoActivity::MovieInfoActivity(iptv::StoredAuth auth, iptv::CatalogItem item)
    : auth(std::move(auth)), item(std::move(item)) {}

MovieInfoActivity::~MovieInfoActivity() {
    *alive = false;
}

brls::View* MovieInfoActivity::createContentView() {
    rootBox = ui::column();
    rootBox->setBackgroundColor(ui::bg());

    auto* body = new brls::Box();
    body->setAxis(brls::Axis::ROW);
    body->setGrow(1.0f);
    body->setPadding(72, 64, 0, 64);

    auto* cover = new brls::Box();
    cover->setWidth(280);
    cover->setHeight(420);
    cover->setMarginRight(48);
    cover->setCornerRadius(10);
    cover->setBackgroundColor(ui::s1());
    cover->setClipsToBounds(true);
    cover->setAlignItems(brls::AlignItems::CENTER);
    cover->setJustifyContent(brls::JustifyContent::CENTER);
    cover->addView(new ui::Icon(ui::icon::movie, 56, ui::t3()));
    auto* image = new brls::Image();
    image->setPositionType(brls::PositionType::ABSOLUTE);
    image->setPositionTop(0);
    image->setPositionLeft(0);
    image->setWidth(280);
    image->setHeight(420);
    image->setScalingType(brls::ImageScalingType::FILL);
    image->setClipsToBounds(true);
    image->setCornerRadius(10);
    cover->addView(image);
    body->addView(cover);
    ui::loadImage(image, item.logo);

    auto* column = ui::column();
    column->setWidth(824);
    auto* title = ui::line1(item.name, 34, ui::t1(), 824);
    column->addView(title);
    meta = ui::line1(" ", 16, ui::t2(), 824);
    meta->setMarginTop(8);
    column->addView(meta);

    auto* buttons = ui::row();
    buttons->setMarginTop(20);
    playButton = new ui::Button(ui::icon::play, "Assistir", ui::ButtonKind::Primary, [this]() { play(false); });
    buttons->addView(playButton);
    restartButton =
        new ui::Button(ui::icon::restart, "Do início", ui::ButtonKind::Secondary, [this]() { play(true); });
    restartButton->setMarginLeft(12);
    buttons->addView(restartButton);
    favoriteButton =
        new ui::Button(ui::icon::heartEmpty, "Favoritar", ui::ButtonKind::Secondary, [this]() { toggleFavorite(); });
    favoriteButton->setMarginLeft(12);
    buttons->addView(favoriteButton);
    column->addView(buttons);

    progressRow = ui::row();
    progressRow->setMarginTop(16);
    auto* track = new brls::Box();
    track->setWidth(320);
    track->setHeight(4);
    track->setBackgroundColor(ui::s3());
    progressFill = new brls::Rectangle(ui::accent());
    progressFill->setHeight(4);
    track->addView(progressFill);
    progressRow->addView(track);
    progressLabel = ui::label("", 14, ui::t3());
    progressLabel->setMarginLeft(12);
    progressRow->addView(progressLabel);
    column->addView(progressRow);

    details = ui::column();
    details->setMarginTop(24);
    spinner = new ui::Spinner(36);
    details->addView(spinner);
    column->addView(details);
    body->addView(column);
    rootBox->addView(body);

    auto* hints = new ui::HintBar();
    hints->set({{ui::key::a, "Confirmar", nullptr},
                {ui::key::x, "Favoritar", [this]() { toggleFavorite(); }},
                {ui::key::b, "Voltar", []() { brls::Application::popActivity(); }}});
    rootBox->addView(hints);
    return rootBox;
}

void MovieInfoActivity::onContentAvailable() {
    rootBox->registerAction("Voltar", brls::BUTTON_B, [](brls::View*) {
        brls::Application::popActivity();
        return true;
    });
    rootBox->registerAction("Favoritar", brls::BUTTON_X, [this](brls::View*) {
        toggleFavorite();
        return true;
    });
    refresh();
    loadInfo();
}

void MovieInfoActivity::onResume() { refresh(); }

void MovieInfoActivity::refresh() {
    bool favorite = iptv::isFavorite(item.id);
    favoriteButton->setGlyph(favorite ? ui::icon::heart : ui::icon::heartEmpty);
    favoriteButton->setText(favorite ? "Favorito" : "Favoritar");

    auto progress = iptv::getProgress(item.id);
    bool partial = progress && progress->positionSeconds < progress->durationSeconds * 0.9 &&
                   progress->positionSeconds > 5;
    playButton->setText(partial ? "Continuar de " + ui::clockTime(progress->positionSeconds) : "Assistir");
    if (!partial && ui::focusInside(restartButton)) brls::Application::giveFocus(playButton);
    restartButton->setVisibility(partial ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    progressRow->setVisibility(partial ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    if (partial) {
        progressFill->setWidth(320 * static_cast<float>(progress->positionSeconds / progress->durationSeconds));
        progressLabel->setText(ui::minutesLeft(progress->durationSeconds - progress->positionSeconds));
    }
}

void MovieInfoActivity::toggleFavorite() {
    iptv::toggleFavorite(iptv::toFavoriteItem(item));
    refresh();
}

void MovieInfoActivity::loadInfo() {
    if (item.streamId == 0 || auth.mode != iptv::AuthMode::Xtream) {
        details->clearViews();
        return;
    }

    auto aliveFlag = alive;
    iptv::Credentials creds = auth.credentials;
    long vodId = item.streamId;
    iptv::runData([this, aliveFlag, creds, vodId]() {
        iptv::VodInfoResult result = iptv::getVodInfo(creds, vodId);
        brls::sync([this, aliveFlag, result]() {
            if (!*aliveFlag) return;
            details->clearViews();
            const iptv::VodInfo& info = result.info;

            std::string line;
            auto append = [&line](const std::string& part) {
                if (part.empty()) return;
                line += line.empty() ? part : "  ·  " + part;
            };
            if (info.releaseDate.size() >= 4) append(info.releaseDate.substr(0, 4));
            append(info.genre);
            if (!info.rating.empty() && info.rating != "0") append("Nota " + info.rating);
            if (!line.empty()) meta->setText(line);

            auto paragraph = [this](const std::string& text, float size, NVGcolor color) {
                auto* view = ui::label(text, size, color);
                view->setWidth(824);
                view->setIsWrapping(true);
                view->setLineHeight(1.4f);
                view->setMarginBottom(12);
                details->addView(view);
            };
            std::string plot = info.plot;
            if (plot.size() > 520) {
                size_t cut = plot.rfind(' ', 520);
                plot = plot.substr(0, cut == std::string::npos ? 0 : cut) + "…";
            }
            paragraph(plot.empty() ? "Sem sinopse disponível." : plot, 18, plot.empty() ? ui::t3() : ui::t1());
            if (!info.director.empty()) paragraph("Direção: " + info.director, 16, ui::t2());
            if (!info.cast.empty()) {
                auto* cast = ui::line1("Elenco: " + info.cast, 16, ui::t2(), 824);
                details->addView(cast);
            }
        });
    });
}

void MovieInfoActivity::play(bool fromStart) {
    brls::Application::pushActivity(new PlayerActivity(auth, item, {}, fromStart));
}
