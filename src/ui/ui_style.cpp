#ifdef __SWITCH__
#include "ui_style.h"

#include <algorithm>
#include <utility>

namespace lunar::ui {
namespace {

const UiPalette kDarkPalette{
    .background = nvgRGB(7, 9, 15),
    .backdrop_top = nvgRGB(13, 20, 35),
    .backdrop_bottom = nvgRGB(4, 6, 12),
    .surface = nvgRGBA(17, 22, 34, 212),
    .surface_alt = nvgRGBA(255, 255, 255, 24),
    .card = nvgRGBA(255, 255, 255, 20),
    .card_muted = nvgRGBA(255, 255, 255, 13),
    .highlight = nvgRGB(36, 44, 62),
    .accent = nvgRGB(100, 210, 255),
    .accent_soft = nvgRGBA(100, 210, 255, 44),
    .primary = nvgRGB(10, 132, 255),
    .primary_soft = nvgRGBA(10, 132, 255, 70),
    .text = nvgRGB(245, 245, 247),
    .text_muted = nvgRGBA(235, 235, 245, 150),
    .border = nvgRGBA(255, 255, 255, 52),
    .success = nvgRGB(48, 209, 88),
    .warning = nvgRGB(255, 159, 10),
    .error = nvgRGB(255, 69, 58),
    .stream_overlay = nvgRGBA(8, 9, 13, 205),
    .xbox = nvgRGB(48, 209, 88),
    .playstation = nvgRGB(38, 132, 255),
    .glow_a = nvgRGBA(30, 116, 205, 86),
    .glow_b = nvgRGBA(106, 58, 170, 76),
    .glow_c = nvgRGBA(0, 122, 128, 46),
};

const UiPalette kLightPalette{
    .background = nvgRGB(242, 244, 248),
    .backdrop_top = nvgRGB(250, 251, 255),
    .backdrop_bottom = nvgRGB(225, 231, 242),
    .surface = nvgRGBA(255, 255, 255, 200),
    .surface_alt = nvgRGBA(0, 0, 0, 10),
    .card = nvgRGBA(255, 255, 255, 155),
    .card_muted = nvgRGBA(0, 0, 0, 8),
    .highlight = nvgRGB(216, 225, 241),
    .accent = nvgRGB(0, 122, 255),
    .accent_soft = nvgRGBA(0, 122, 255, 32),
    .primary = nvgRGB(0, 122, 255),
    .primary_soft = nvgRGBA(0, 122, 255, 42),
    .text = nvgRGB(28, 30, 34),
    .text_muted = nvgRGBA(60, 60, 67, 160),
    .border = nvgRGBA(60, 60, 67, 46),
    .success = nvgRGB(52, 199, 89),
    .warning = nvgRGB(255, 149, 0),
    .error = nvgRGB(255, 59, 48),
    .stream_overlay = nvgRGBA(15, 15, 18, 200),
    .xbox = nvgRGB(36, 160, 50),
    .playstation = nvgRGB(0, 102, 204),
    .glow_a = nvgRGBA(130, 185, 255, 120),
    .glow_b = nvgRGBA(196, 160, 255, 100),
    .glow_c = nvgRGBA(120, 230, 220, 80),
};

class SidebarButton final : public brls::Button {
public:
    explicit SidebarButton(UiIcon icon) : icon_(icon) {}
    void setActive(bool active) { active_ = active; }

    void draw(NVGcontext* vg, float x, float y, float width, float height,
              brls::Style style, brls::FrameContext* ctx) override {
        brls::Button::draw(vg, x, y, width, height, style, ctx);
        const auto color = active_ ? uiPalette().accent : uiPalette().text_muted;
        const float cx = x + 25.0f;
        const float cy = y + height * 0.5f;
        nvgSave(vg);
        nvgStrokeWidth(vg, 2.0f);
        nvgStrokeColor(vg, color);
        nvgFillColor(vg, color);
        nvgLineCap(vg, NVG_ROUND);
        nvgLineJoin(vg, NVG_ROUND);
        nvgBeginPath(vg);
        switch (icon_) {
            case UiIcon::Console:
                nvgRoundedRect(vg, cx - 10, cy - 7, 20, 14, 3);
                nvgMoveTo(vg, cx - 5, cy + 7);
                nvgLineTo(vg, cx - 8, cy + 11);
                nvgMoveTo(vg, cx + 5, cy + 7);
                nvgLineTo(vg, cx + 8, cy + 11);
                break;
            case UiIcon::Cloud:
                nvgMoveTo(vg, cx - 10, cy + 6);
                nvgBezierTo(vg, cx - 15, cy + 1, cx - 10, cy - 5, cx - 5, cy - 4);
                nvgBezierTo(vg, cx - 2, cy - 12, cx + 9, cy - 10, cx + 10, cy - 3);
                nvgBezierTo(vg, cx + 16, cy - 2, cx + 16, cy + 7, cx + 9, cy + 7);
                nvgClosePath(vg);
                break;
            case UiIcon::Settings:
                nvgCircle(vg, cx, cy, 9);
                nvgMoveTo(vg, cx - 13, cy); nvgLineTo(vg, cx - 9, cy);
                nvgMoveTo(vg, cx + 9, cy); nvgLineTo(vg, cx + 13, cy);
                nvgMoveTo(vg, cx, cy - 13); nvgLineTo(vg, cx, cy - 9);
                nvgMoveTo(vg, cx, cy + 9); nvgLineTo(vg, cx, cy + 13);
                nvgStroke(vg);
                nvgBeginPath(vg); nvgCircle(vg, cx, cy, 3); nvgStroke(vg);
                nvgRestore(vg);
                return;
            case UiIcon::Info:
                nvgCircle(vg, cx, cy, 10); nvgStroke(vg);
                nvgBeginPath(vg); nvgCircle(vg, cx, cy - 5, 1.5f); nvgFill(vg);
                nvgBeginPath(vg); nvgMoveTo(vg, cx, cy - 1); nvgLineTo(vg, cx, cy + 6);
                break;
            case UiIcon::Account:
                nvgCircle(vg, cx, cy - 5, 5);
                nvgMoveTo(vg, cx - 9, cy + 10);
                nvgBezierTo(vg, cx - 8, cy + 2, cx + 8, cy + 2, cx + 9, cy + 10);
                break;
            case UiIcon::Link:
                nvgRoundedRect(vg, cx - 11, cy - 6, 14, 12, 5);
                nvgRoundedRect(vg, cx - 3, cy - 6, 14, 12, 5);
                break;
            case UiIcon::SignOut:
                nvgMoveTo(vg, cx - 10, cy - 10); nvgLineTo(vg, cx - 10, cy + 10);
                nvgLineTo(vg, cx, cy + 10);
                nvgMoveTo(vg, cx - 2, cy); nvgLineTo(vg, cx + 11, cy);
                nvgMoveTo(vg, cx + 6, cy - 5); nvgLineTo(vg, cx + 11, cy);
                nvgLineTo(vg, cx + 6, cy + 5);
                break;
            case UiIcon::Search:
                nvgCircle(vg, cx - 2, cy - 2, 7);
                nvgMoveTo(vg, cx + 4, cy + 4); nvgLineTo(vg, cx + 11, cy + 11);
                break;
            case UiIcon::None:
                break;
        }
        nvgStroke(vg);
        nvgRestore(vg);
    }

private:
    bool active_ = false;
    UiIcon icon_ = UiIcon::None;
};

void installThemeVariant(brls::Theme& theme, const UiPalette& p, bool dark) {
    theme.addColor("brls/background", p.background);
    theme.addColor("brls/backdrop", dark ? nvgRGBA(0, 0, 0, 185)
                                          : nvgRGBA(0, 0, 0, 120));
    theme.addColor("brls/text", p.text);
    theme.addColor("brls/text_disabled", p.text_muted);
    theme.addColor("brls/accent", p.accent);
    theme.addColor("brls/click_pulse", p.accent_soft);
    // Borealis draws this color with its own focus alpha rather than the
    // color's alpha component, so it must be an opaque fill. A translucent
    // white here becomes an opaque white highlight and hides the label text.
    theme.addColor("brls/highlight/background", p.highlight);
    theme.addColor("brls/highlight/color1", p.accent);
    theme.addColor("brls/highlight/color2",
                   dark ? nvgRGB(94, 92, 230) : nvgRGB(88, 86, 214));
    theme.addColor("brls/applet_frame/separator", p.border);
    theme.addColor("brls/sidebar/background", p.surface);
    theme.addColor("brls/sidebar/active_item", p.accent);
    theme.addColor("brls/sidebar/separator", p.border);
    theme.addColor("brls/header/border", p.border);
    theme.addColor("brls/header/rectangle", p.accent);
    theme.addColor("brls/header/subtitle", p.text_muted);
    theme.addColor("brls/button/primary_enabled_background", p.primary);
    theme.addColor("brls/button/primary_disabled_background", p.card_muted);
    theme.addColor("brls/button/primary_enabled_text", nvgRGB(255, 255, 255));
    theme.addColor("brls/button/primary_disabled_text", p.text_muted);
    theme.addColor("brls/button/default_enabled_background", p.card);
    theme.addColor("brls/button/default_disabled_background", p.card_muted);
    theme.addColor("brls/button/default_enabled_text", p.text);
    theme.addColor("brls/button/default_disabled_text", p.text_muted);
    theme.addColor("brls/button/highlight_enabled_text", p.accent);
    theme.addColor("brls/button/highlight_disabled_text", p.text_muted);
    theme.addColor("brls/button/enabled_border_color", p.border);
    theme.addColor("brls/button/disabled_border_color", p.border);
    theme.addColor("brls/list/listItem_value_color", p.accent);
    theme.addColor("brls/slider/line_filled", p.accent);
    theme.addColor("brls/slider/line_empty", p.border);
    NVGcolor spinner = p.accent;
    spinner.a = 0.65f;
    theme.addColor("brls/spinner/bar_color", spinner);
}

void installStyleMetrics() {
    auto style = brls::getStyle();
    style.addMetric("brls/applet_frame/header_height", 72.0f);
    style.addMetric("brls/applet_frame/header_padding_top_bottom", 8.0f);
    style.addMetric("brls/applet_frame/header_title_font_size", 25.0f);
    style.addMetric("brls/applet_frame/header_title_top_offset", 4.0f);
    style.addMetric("brls/applet_frame/footer_height", 64.0f);
    style.addMetric("brls/applet_frame/footer_padding_top_bottom", 10.0f);
    style.addMetric("brls/highlight/stroke_width", 3.0f);
    style.addMetric("brls/highlight/corner_radius", 16.0f);
    style.addMetric("brls/highlight/shadow_width", 2.0f);
    style.addMetric("brls/highlight/shadow_offset", 6.0f);
    style.addMetric("brls/highlight/shadow_feather", 14.0f);
    style.addMetric("brls/highlight/shadow_opacity", 140.0f);
    style.addMetric("brls/button/corner_radius", 22.0f);
    style.addMetric("brls/button/text_size", 18.0f);
    style.addMetric("brls/button/border_thickness", 1.0f);
}

} // namespace

void installLunarTheme() {
    installThemeVariant(brls::Theme::getDarkTheme(), kDarkPalette, true);
    installThemeVariant(brls::Theme::getLightTheme(), kLightPalette, false);
    installStyleMetrics();
}

const UiPalette& uiPalette() {
    return brls::Application::getThemeVariant() == brls::ThemeVariant::DARK
        ? kDarkPalette
        : kLightPalette;
}

GlassAppFrame::GlassAppFrame(brls::View* content)
    : brls::AppletFrame(content) {
    setBackgroundColor(nvgRGBA(0, 0, 0, 0));
}

void GlassAppFrame::draw(NVGcontext* vg, float x, float y, float width,
                         float height, brls::Style style,
                         brls::FrameContext* ctx) {
    const auto& p = uiPalette();

    nvgSave(vg);
    nvgBeginPath(vg);
    nvgRect(vg, x, y, width, height);
    nvgFillPaint(vg, nvgLinearGradient(vg, x, y, x + width, y + height,
                                       p.backdrop_top, p.backdrop_bottom));
    nvgFill(vg);

    const auto glow = [&](float fx, float fy, float fr, NVGcolor color) {
        const float cx = x + width * fx;
        const float cy = y + height * fy;
        const float radius = std::max(width, height) * fr;
        nvgBeginPath(vg);
        nvgCircle(vg, cx, cy, radius);
        nvgFillPaint(vg, nvgRadialGradient(vg, cx, cy, 0.0f, radius, color,
                                           nvgRGBA(0, 0, 0, 0)));
        nvgFill(vg);
    };
    glow(0.16f, 0.10f, 0.68f, p.glow_a);
    glow(0.88f, 0.90f, 0.66f, p.glow_b);
    glow(0.58f, 0.45f, 0.50f, p.glow_c);
    nvgRestore(vg);

    brls::AppletFrame::draw(vg, x, y, width, height, style, ctx);
}

brls::Box* makeUiCard(brls::Axis axis) {
    const auto& p = uiPalette();
    auto* card = new brls::Box(axis);
    card->setBackgroundColor(p.card);
    card->setBorderThickness(1);
    card->setBorderColor(p.border);
    card->setCornerRadius(22);
    card->setHighlightCornerRadius(24);
    card->setPadding(18, 22, 18, 22);
    return card;
}

brls::Box* makeFlatSection(const std::string& title,
                           const std::string& subtitle) {
    const auto& p = uiPalette();
    auto* section = new brls::Box(brls::Axis::COLUMN);
    section->setCornerRadius(0);
    section->setMarginTop(16);
    auto* top_border = new brls::Box();
    top_border->setHeight(1);
    top_border->setBackgroundColor(p.border);
    section->addView(top_border);
    section->addView(makeSectionHeader(title, subtitle));
    return section;
}

void addFlatRow(brls::Box* section, brls::View* row) {
    if (!section || !row) return;
    const auto& p = uiPalette();
    row->setHeight(64);
    row->setBackgroundColor(nvgRGBA(0, 0, 0, 0));
    row->setHighlightCornerRadius(18);
    section->addView(row);
    auto* divider = new brls::Box();
    divider->setHeight(1);
    divider->setBackgroundColor(p.border);
    section->addView(divider);
}

brls::Box* makeSectionHeader(const std::string& title,
                             const std::string& subtitle) {
    const auto& p = uiPalette();
    auto* row = new brls::Box(brls::Axis::ROW);
    row->setHeight(subtitle.empty() ? 50 : 62);
    row->setAlignItems(brls::AlignItems::CENTER);

    auto* accent = new brls::Box();
    accent->setWidth(4);
    accent->setHeight(subtitle.empty() ? 26 : 34);
    accent->setCornerRadius(2);
    accent->setBackgroundColor(p.accent);
    row->addView(accent);

    auto* text = new brls::Box(brls::Axis::COLUMN);
    text->setGrow(1.0f);
    text->setPadding(0, 0, 0, 14);

    auto* title_label = new brls::Label();
    title_label->setText(title);
    title_label->setFontSize(24);
    title_label->setTextColor(p.text);
    text->addView(title_label);

    if (!subtitle.empty()) {
        auto* subtitle_label = new brls::Label();
        subtitle_label->setText(subtitle);
        subtitle_label->setFontSize(13);
        subtitle_label->setTextColor(p.text_muted);
        text->addView(subtitle_label);
    }
    row->addView(text);
    return row;
}

brls::Label* makeMutedLabel(const std::string& text, float font_size) {
    auto* label = new brls::Label();
    label->setText(text);
    label->setFontSize(font_size);
    label->setTextColor(uiPalette().text_muted);
    return label;
}

brls::Box* makeBrandWordmark(float font_size) {
    const auto& p = uiPalette();
    auto* row = new brls::Box(brls::Axis::ROW);
    row->setAlignItems(brls::AlignItems::CENTER);
    auto* xp = new brls::Label();
    xp->setText("xp");
    xp->setFontSize(font_size);
    xp->setTextColor(p.text);
    row->addView(xp);
    auto* go = new brls::Label();
    go->setText("go");
    go->setFontSize(font_size);
    go->setTextColor(p.accent);
    row->addView(go);
    return row;
}

void stylePrimaryButton(brls::Button* button) {
    if (!button) return;
    button->setStyle(&brls::BUTTONSTYLE_PRIMARY);
    button->setHeight(48);
    button->setCornerRadius(24);
    button->setHighlightCornerRadius(26);
}

void styleSecondaryButton(brls::Button* button) {
    if (!button) return;
    button->setStyle(&brls::BUTTONSTYLE_DEFAULT);
    button->setHeight(48);
    button->setCornerRadius(24);
    button->setHighlightCornerRadius(26);
    button->setBorderThickness(1);
    button->setBorderColor(uiPalette().border);
}

void styleQuietButton(brls::Button* button) {
    if (!button) return;
    button->setStyle(&brls::BUTTONSTYLE_BORDERLESS);
    button->setHeight(44);
    button->setCornerRadius(22);
    button->setHighlightCornerRadius(24);
}

brls::AppletFrame* makeAppFrame(const std::string& title,
                                brls::View* content) {
    auto* frame = new GlassAppFrame(content);
    frame->setTitle(title);
    return frame;
}

brls::Button* makeSidebarButton(const std::string& label, bool active, UiIcon icon) {
    auto* button = new SidebarButton(icon);
    button->setText(label);
    button->setStyle(&brls::BUTTONSTYLE_BORDERLESS);
    button->setHeight(50);
    button->setCornerRadius(16);
    button->setHighlightCornerRadius(18);
    button->setJustifyContent(brls::JustifyContent::FLEX_START);
    button->setPaddingLeft(icon == UiIcon::None ? 18 : 46);
    button->setFontSize(16);
    button->setMarginBottom(6);
    setSidebarButtonActive(button, active);
    return button;
}

void setSidebarButtonActive(brls::Button* button, bool active) {
    if (!button) return;
    const auto& p = uiPalette();
    button->setTextColor(active ? p.accent : p.text);
    button->setBackgroundColor(active ? p.accent_soft : nvgRGBA(0, 0, 0, 0));
    if (auto* sidebar = dynamic_cast<SidebarButton*>(button)) {
        sidebar->setActive(active);
    }
}

brls::Box* makePageHeading(const std::string& title,
                           const std::string& subtitle) {
    const auto& p = uiPalette();
    auto* heading = new brls::Box(brls::Axis::COLUMN);
    heading->setHeight(subtitle.empty() ? 64 : 92);
    auto* title_label = new brls::Label();
    title_label->setText(title);
    title_label->setFontSize(38);
    title_label->setTextColor(p.text);
    heading->addView(title_label);
    if (!subtitle.empty()) {
        heading->addView(makeMutedLabel(subtitle, 15));
    }
    return heading;
}

ConsoleGlyphView::ConsoleGlyphView(std::string console_type, bool online)
    : console_type_(std::move(console_type)), online_(online) {
    setWidth(112);
    setHeight(96);
}

void ConsoleGlyphView::draw(NVGcontext* vg, float x, float y,
                            float width, float height,
                            brls::Style style, brls::FrameContext* ctx) {
    (void)style;
    (void)ctx;
    const auto& p = uiPalette();
    const float alpha = online_ ? 1.0f : 0.52f;
    const bool series_s = console_type_.find("SeriesS") != std::string::npos;
    const bool series_x = console_type_.find("SeriesX") != std::string::npos;
    const bool is_ps4 = console_type_.find("PS4") != std::string::npos;
    const bool is_ps5 = console_type_.find("PS5") != std::string::npos;
    const bool is_ps  = is_ps4 || is_ps5;

    nvgSave(vg);
    nvgGlobalAlpha(vg, alpha);

    nvgBeginPath(vg);
    nvgRoundedRect(vg, x + 6, y + 6, width - 12, height - 12, 20);
    nvgFillColor(vg, p.surface_alt);
    nvgFill(vg);

    if (series_s) {
        const float tower_w = 35;
        const float tower_h = 68;
        const float tx = x + (width - tower_w) * 0.5f;
        const float ty = y + (height - tower_h) * 0.5f;
        nvgBeginPath(vg);
        nvgRoundedRect(vg, tx, ty, tower_w, tower_h, 5);
        nvgFillColor(vg, nvgRGB(238, 241, 237));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgCircle(vg, tx + tower_w * 0.5f, ty + 18, 11);
        nvgFillColor(vg, nvgRGB(35, 40, 36));
        nvgFill(vg);
    } else if (series_x) {
        const float tower_w = 42;
        const float tower_h = 70;
        const float tx = x + (width - tower_w) * 0.5f;
        const float ty = y + (height - tower_h) * 0.5f;
        nvgBeginPath(vg);
        nvgRoundedRect(vg, tx, ty, tower_w, tower_h, 5);
        nvgFillColor(vg, nvgRGB(31, 34, 32));
        nvgFill(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, tx + 5, ty + 5, tower_w - 10, 8, 4);
        nvgFillColor(vg, p.xbox);
        nvgFill(vg);
    } else if (is_ps) {
        // PlayStation hardware silhouettes, matching the console-tower
        // treatment used by the Xbox glyphs instead of a flat PS logo tile.
        const float cx = x + width * 0.5f;
        const float cy = y + height * 0.5f;
        if (is_ps5) {
            const float body_w = 38;
            const float body_h = 64;
            const float bx = cx - body_w * 0.5f;
            const float by = cy - body_h * 0.5f;

            nvgBeginPath(vg);
            nvgRoundedRect(vg, bx - 8, by + 4, 13, body_h - 8, 6);
            nvgFillColor(vg, nvgRGB(234, 237, 242));
            nvgFill(vg);
            nvgBeginPath(vg);
            nvgRoundedRect(vg, bx + body_w - 5, by + 4, 13, body_h - 8, 6);
            nvgFillColor(vg, nvgRGB(234, 237, 242));
            nvgFill(vg);

            nvgBeginPath(vg);
            nvgRoundedRect(vg, bx + 4, by + 6, body_w - 8, body_h - 12, 5);
            nvgFillColor(vg, nvgRGB(24, 26, 31));
            nvgFill(vg);

            nvgBeginPath(vg);
            nvgRoundedRect(vg, bx + 11, by + 14, body_w - 22, 5, 2.5f);
            nvgFillColor(vg, p.playstation);
            nvgFill(vg);
        } else {
            const float body_w = 58;
            const float body_h = 42;
            const float bx = cx - body_w * 0.5f;
            const float by = cy - body_h * 0.5f + 3;

            nvgBeginPath(vg);
            nvgRoundedRect(vg, bx, by + 10, body_w, body_h - 10, 4);
            nvgFillColor(vg, nvgRGB(24, 26, 31));
            nvgFill(vg);
            nvgBeginPath(vg);
            nvgRoundedRect(vg, bx + 4, by + 5, body_w - 8, 13, 3);
            nvgFillColor(vg, nvgRGB(42, 45, 52));
            nvgFill(vg);
            nvgBeginPath(vg);
            nvgRoundedRect(vg, bx + 11, by + 23, body_w - 22, 4, 2);
            nvgFillColor(vg, p.playstation);
            nvgFill(vg);
        }
    } else {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x + 25, y + 24, width - 50, height - 48, 8);
        nvgStrokeWidth(vg, 4);
        nvgStrokeColor(vg, p.text_muted);
        nvgStroke(vg);
        nvgBeginPath(vg);
        nvgCircle(vg, x + width * 0.5f, y + height * 0.5f, 8);
        nvgFillColor(vg, p.accent);
        nvgFill(vg);
    }

    nvgBeginPath(vg);
    nvgCircle(vg, x + width - 20, y + 20, 6);
    nvgFillColor(vg, online_ ? p.success : p.text_muted);
    nvgFill(vg);
    nvgRestore(vg);
}

} // namespace lunar::ui
#endif
