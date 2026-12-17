#ifdef __SWITCH__
#include "platform_activity.h"
#include "auth_activity.h"
#include "main_activity.h"
#include "ps_activity.h"
#include "about_activity.h"
#include "stream_settings_activity.h"
#include "grid_navigation.h"
#include "ui_style.h"
#include "../common.h"
#include "../diagnostics.h"

#include <chrono>
#include <cstdio>
#include <functional>
#include <string>

#ifndef LUNARNX_GIT_COMMIT
#define LUNARNX_GIT_COMMIT "unknown"
#endif

namespace lunar::ui {
namespace {

brls::Button* makePlatformTile(const std::string& title,
                               const std::string& detail,
                               const std::string& account_state,
                               const std::string& logo_resource,
                               bool signed_in,
                               NVGcolor tint,
                               const std::function<void()>& open) {
    const auto& p = uiPalette();
    auto* tile = new brls::Button();
    tile->setStyle(&brls::BUTTONSTYLE_BORDERLESS);
    tile->setAxis(brls::Axis::COLUMN);
    tile->setWidth(560);
    tile->setHeight(360);
    tile->setPadding(24, 28, 22, 28);
    tile->setCornerRadius(28);
    tile->setHighlightCornerRadius(32);
    tile->setHighlightPadding(4);
    tile->setBackgroundColor(nvgRGBA(
        static_cast<unsigned char>(tint.r * 255.0f),
        static_cast<unsigned char>(tint.g * 255.0f),
        static_cast<unsigned char>(tint.b * 255.0f),
        32));
    tile->setBorderThickness(1);
    tile->setBorderColor(p.border);
    tile->setShadowType(brls::ShadowType::GENERIC);
    tile->setShadowVisibility(true);

    auto* top = new brls::Box(brls::Axis::ROW);
    top->setGrow(1.0f);
    top->setAlignItems(brls::AlignItems::CENTER);

    auto* logo_surface = new brls::Box(brls::Axis::COLUMN);
    logo_surface->setWidth(160);
    logo_surface->setHeight(160);
    logo_surface->setAlignItems(brls::AlignItems::CENTER);
    logo_surface->setJustifyContent(brls::JustifyContent::CENTER);
    logo_surface->setBackgroundColor(nvgRGB(250, 250, 252));
    logo_surface->setBorderThickness(1);
    logo_surface->setBorderColor(nvgRGBA(
        static_cast<unsigned char>(tint.r * 255.0f),
        static_cast<unsigned char>(tint.g * 255.0f),
        static_cast<unsigned char>(tint.b * 255.0f),
        105));
    logo_surface->setCornerRadius(36);
    auto* logo = new brls::Image();
    logo->setWidth(104);
    logo->setHeight(104);
    logo->setScalingType(brls::ImageScalingType::FIT);
    logo->setImageFromRes(logo_resource);
    logo_surface->addView(logo);
    top->addView(logo_surface);

    auto* copy = new brls::Box(brls::Axis::COLUMN);
    copy->setGrow(1.0f);
    copy->setPadding(6, 0, 6, 22);
    auto* label = new brls::Label();
    label->setText(title);
    label->setFontSize(38);
    label->setTextColor(p.text);
    label->setHeight(52);
    label->setSingleLine(true);
    copy->addView(label);
    auto* description = makeMutedLabel(detail, 15);
    description->setHeight(56);
    description->setIsWrapping(true);
    copy->addView(description);
    top->addView(copy);
    tile->addView(top);

    auto* bottom = new brls::Box(brls::Axis::ROW);
    bottom->setHeight(40);
    bottom->setAlignItems(brls::AlignItems::CENTER);
    bottom->setJustifyContent(brls::JustifyContent::SPACE_BETWEEN);
    bottom->setMarginTop(14);

    auto* status_pill = new brls::Box(brls::Axis::ROW);
    status_pill->setHeight(32);
    status_pill->setAlignItems(brls::AlignItems::CENTER);
    status_pill->setPadding(0, 12, 0, 12);
    status_pill->setBackgroundColor(p.card_muted);
    status_pill->setCornerRadius(16);
    auto* status_dot = new brls::Box();
    status_dot->setWidth(8);
    status_dot->setHeight(8);
    status_dot->setCornerRadius(4);
    status_dot->setBackgroundColor(signed_in ? p.success : p.text_muted);
    status_pill->addView(status_dot);
    auto* state = new brls::Label();
    state->setText(account_state);
    state->setFontSize(12);
    state->setTextColor(signed_in ? p.text_muted : p.text_muted);
    state->setMarginLeft(8);
    state->setSingleLine(true);
    status_pill->addView(state);
    bottom->addView(status_pill);

    auto* open_pill = new brls::Box(brls::Axis::ROW);
    open_pill->setHeight(32);
    open_pill->setAlignItems(brls::AlignItems::CENTER);
    open_pill->setPadding(0, 13, 0, 13);
    open_pill->setBackgroundColor(p.card);
    open_pill->setBorderThickness(1);
    open_pill->setBorderColor(p.border);
    open_pill->setCornerRadius(16);
    auto* open_label = new brls::Label();
    open_label->setText(brls::getStr("lunarnx/platform/open") + "  ›");
    open_label->setFontSize(13);
    open_label->setTextColor(p.text);
    open_pill->addView(open_label);
    bottom->addView(open_pill);

    tile->addView(bottom);
    tile->registerClickAction([open](brls::View*) -> bool {
        open();
        return true;
    });
    return tile;
}

bool savedFileExists(const char* path) {
    FILE* file = std::fopen(path, "rb");
    if (!file) return false;
    std::fclose(file);
    return true;
}

} // namespace

PlatformActivity::PlatformActivity() = default;

brls::View* PlatformActivity::createContentView() {
    diagnosticLog("ui-platform", "createContentView begin");
    const auto& p = uiPalette();

    auto* workspace = new brls::Box(brls::Axis::COLUMN);
    workspace->setBackgroundColor(nvgRGBA(0, 0, 0, 0));
    workspace->setPadding(24, 48, 20, 48);
    workspace->registerAction(brls::getStr("lunarnx/common/settings"),
        brls::ControllerButton::BUTTON_X, [](brls::View*) -> bool {
        brls::Application::pushActivity(
            new StreamSettingsActivity(nullptr, loadStreamSettings(), {},
                StreamSettingsScope::Global),
            brls::TransitionAnimation::NONE);
        return true;
    });
    workspace->registerAction(brls::getStr("lunarnx/common/about"),
        brls::ControllerButton::BUTTON_Y, [](brls::View*) -> bool {
        brls::Application::pushActivity(
            new AboutActivity(), brls::TransitionAnimation::NONE);
        return true;
    });

    auto* content = new brls::Box(brls::Axis::COLUMN);
    content->setGrow(1.0f);
    content->setAlignItems(brls::AlignItems::STRETCH);

    auto* top_bar = new brls::Box(brls::Axis::ROW);
    top_bar->setHeight(52);
    top_bar->setAlignItems(brls::AlignItems::CENTER);
    top_bar->setJustifyContent(brls::JustifyContent::SPACE_BETWEEN);

    auto* brand = makeBrandWordmark(30);
    brand->setGrow(1.0f);
    top_bar->addView(brand);

    auto* version_pill = new brls::Box(brls::Axis::ROW);
    version_pill->setHeight(30);
    version_pill->setPadding(0, 12, 0, 12);
    version_pill->setAlignItems(brls::AlignItems::CENTER);
    version_pill->setBackgroundColor(p.card);
    version_pill->setCornerRadius(15);
    auto* version_label = new brls::Label();
    version_label->setText(std::string("v") + LUNARNX_VERSION + " · " + LUNARNX_GIT_COMMIT);
    version_label->setFontSize(12);
    version_label->setTextColor(p.text_muted);
    version_pill->addView(version_label);
    top_bar->addView(version_pill);
    content->addView(top_bar);

    auto* heading = makePageHeading(
        brls::getStr("lunarnx/platform/home_title"),
        brls::getStr("lunarnx/platform/subtitle"));
    heading->setMarginTop(18);
    content->addView(heading);

    auto* platforms = new brls::Box(brls::Axis::ROW);
    platforms->setHeight(360);
    platforms->setMarginTop(10);
    platforms->setAlignItems(brls::AlignItems::CENTER);
    platforms->setJustifyContent(brls::JustifyContent::CENTER);

    const bool xbox_saved = savedFileExists(lunar::get_token_path());
    auto* xbox_card = makePlatformTile(
        brls::getStr("lunarnx/platform/xbox_title"),
        brls::getStr("lunarnx/platform/xbox_desc"),
        brls::getStr(xbox_saved
            ? "lunarnx/common/signed_in_microsoft"
            : "lunarnx/common/not_signed_in"),
        "img/platform/xbox.png",
        xbox_saved,
        p.xbox,
        [this]() {
            diagnosticLog("ui-platform", "Xbox Open clicked");
            openXbox();
        });
    platforms->addView(xbox_card);

    const bool ps_saved = savedFileExists(lunar::get_ps_credentials_path()) ||
        savedFileExists(lunar::get_psn_token_path());
    auto* ps_card = makePlatformTile(
        brls::getStr("lunarnx/platform/ps_title"),
        brls::getStr("lunarnx/platform/ps_desc"),
        brls::getStr(ps_saved
            ? "lunarnx/ps/signed_in"
            : "lunarnx/common/not_signed_in"),
        "img/platform/playstation.png",
        ps_saved,
        p.playstation,
        [this]() {
            diagnosticLog("ui-platform", "PlayStation Open clicked");
            openPlayStation();
        });
    ps_card->setMarginLeft(24);
    platforms->addView(ps_card);
    wireVerticalGridNavigation({{xbox_card, ps_card}});
    content->addView(platforms);

    workspace->addView(content);

    workspace->registerAction(brls::getStr("lunarnx/common/exit"),
        brls::ControllerButton::BUTTON_B,
        [this](brls::View*) -> bool {
            const auto now = std::chrono::steady_clock::now();
            if (now < exit_navigation_ready_at_) return true;
            brls::Application::quit();
            return true;
        });

    auto* frame = makeAppFrame("xpgo", workspace);
    frame->setHeaderVisibility(brls::Visibility::GONE);
    diagnosticLog("ui-platform", "createContentView complete");
    return frame;
}

void PlatformActivity::onResume() {
    // Prevent a held Back press from closing a child activity and quitting the
    // whole application on the next controller-repeat frame.
    exit_navigation_ready_at_ = std::chrono::steady_clock::now() +
        std::chrono::milliseconds(750);
}

void PlatformActivity::openXbox() {
    diagnosticLog("ui-platform", "Xbox navigation begin");
    auto ctrl = AuthActivity::createConfiguredController();
    const bool saved = ctrl->isMockMode() ||
        (ctrl->loadTokens(lunar::get_token_path()) && ctrl->hasCredentials());
    if (saved) {
        ctrl->loadConsoleCache();
        brls::Application::pushActivity(
            new MainActivity(ctrl), brls::TransitionAnimation::NONE);
    } else {
        brls::Application::pushActivity(
            new AuthActivity(ctrl), brls::TransitionAnimation::NONE);
    }
    diagnosticLog("ui-platform", "Xbox navigation complete");
}

void PlatformActivity::openPlayStation() {
    diagnosticLog("ui-platform", "PlayStation navigation begin");
    auto* ps_activity = new PsActivity();
    diagnosticLog("ui-platform", "PsActivity constructed");
    brls::Application::pushActivity(
        ps_activity,
        brls::TransitionAnimation::NONE);
    diagnosticLog("ui-platform", "PlayStation navigation complete");
}

} // namespace lunar::ui
#endif
