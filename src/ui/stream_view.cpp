#ifdef __SWITCH__
#include "stream_view.h"
#include "button_mapping_activity.h"
#include "stream_overlay.h"
#include "perf_overlay.h"
#include "ps_settings_activity.h"
#include "stream_settings_activity.h"
#include "ui_style.h"
#include "../diagnostics.h"
#include "../platform/network_worker.h"
#include "../stream/media_pipeline.h"
#include "../stream/software_video_frame.h"
#include <switch.h>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <sstream>
#include <utility>

namespace lunar::ui {
namespace {

constexpr float kQuickMenuEdgeWidth = 96.0f;
constexpr float kQuickMenuSwipeDistance = 120.0f;
constexpr float kQualityMenuTopEdgeHeight = 96.0f;
constexpr float kQualityMenuSwipeDistance = 100.0f;
constexpr auto kQuickDisconnectConfirmWindow = std::chrono::seconds(3);
constexpr auto kSlowStreamStopThreshold = std::chrono::seconds(3);

class SoftwareVideoView : public brls::View {
public:
    ~SoftwareVideoView() override {
        if (nvg_image_ >= 0) {
            nvgDeleteImage(brls::Application::getNVGContext(), nvg_image_);
            nvg_image_ = -1;
        }
    }

    void draw(NVGcontext* vg,
              float x,
              float y,
              float width,
              float height,
              brls::Style style,
              brls::FrameContext* ctx) override {
        (void)style;
        (void)ctx;

        nvgBeginPath(vg);
        nvgRect(vg, x, y, width, height);
        nvgFillColor(vg, nvgRGBA(0, 0, 0, 255));
        nvgFill(vg);

        auto frame = stream::SoftwareVideoFrameSink::instance().snapshot();
        if (frame.empty()) return;

        if (nvg_image_ < 0 ||
            frame.width != image_width_ ||
            frame.height != image_height_) {
            if (nvg_image_ >= 0) {
                nvgDeleteImage(vg, nvg_image_);
            }
            nvg_image_ = nvgCreateImageRGBA(vg,
                                            frame.width,
                                            frame.height,
                                            0,
                                            frame.rgba.data());
            image_width_ = frame.width;
            image_height_ = frame.height;
            last_generation_ = frame.generation;
        } else if (last_generation_ != frame.generation) {
            nvgUpdateImage(vg, nvg_image_, frame.rgba.data());
            last_generation_ = frame.generation;
        }

        if (nvg_image_ < 0) return;

        const float scale = std::min(width / static_cast<float>(frame.width),
                                     height / static_cast<float>(frame.height));
        const float draw_w = static_cast<float>(frame.width) * scale;
        const float draw_h = static_cast<float>(frame.height) * scale;
        const float draw_x = x + (width - draw_w) * 0.5f;
        const float draw_y = y + (height - draw_h) * 0.5f;
        NVGpaint image = nvgImagePattern(vg,
                                         draw_x,
                                         draw_y,
                                         draw_w,
                                         draw_h,
                                         0.0f,
                                         nvg_image_,
                                         1.0f);
        nvgBeginPath(vg);
        nvgRect(vg, draw_x, draw_y, draw_w, draw_h);
        nvgFillPaint(vg, image);
        nvgFill(vg);
    }

private:
    int nvg_image_ = -1;
    int image_width_ = 0;
    int image_height_ = 0;
    uint64_t last_generation_ = 0;
};

class HardwareVideoView : public brls::View {
public:
    HardwareVideoView(std::shared_ptr<app::IStreamRuntime> runtime,
                      std::shared_ptr<std::atomic<bool>> terminal_stop)
        : runtime_(std::move(runtime)), terminal_stop_(std::move(terminal_stop)) {}

    void draw(NVGcontext*, float, float, float, float,
              brls::Style, brls::FrameContext*) override {
        // The stopping overlay leaves this view in the tree. Stop presenting
        // before its worker begins tearing down the runtime.
        if (terminal_stop_->load()) return;
        runtime_->presentVideoFrame();
    }

private:
    std::shared_ptr<app::IStreamRuntime> runtime_;
    std::shared_ptr<std::atomic<bool>> terminal_stop_;
};

class TouchpadFeedbackView : public brls::View {
public:
    explicit TouchpadFeedbackView(std::shared_ptr<app::IStreamRuntime> runtime)
        : runtime_(std::move(runtime)) {}

    void draw(NVGcontext* vg, float x, float y, float width, float height,
              brls::Style style, brls::FrameContext* ctx) override {
        (void)style;
        (void)ctx;
        if (!runtime_ || runtime_->getStreamPlatform() != app::StreamPlatform::PlayStation) return;
        const auto feedback = runtime_->getTouchpadFeedback();
        const bool has_points = std::any_of(feedback.points.begin(), feedback.points.end(),
            [](const app::TouchpadFeedbackPoint& point) { return point.active; });
        const auto now = std::chrono::steady_clock::now();
        if (feedback.gesture != app::TouchpadFeedbackGesture::None || has_points) {
            if (feedback.gesture == app::TouchpadFeedbackGesture::Touch &&
                last_feedback_.gesture != app::TouchpadFeedbackGesture::Touch) {
                trail_counts_.fill(0);
            }
            if (feedback.gesture == app::TouchpadFeedbackGesture::Pan) {
                for (size_t i = 0; i < feedback.points.size(); ++i) {
                    appendTrail(i, feedback.points[i]);
                }
            }
            last_feedback_ = feedback;
            last_feedback_at_ = now;
        }
        if (last_feedback_at_.time_since_epoch().count() == 0) return;
        const float age = std::chrono::duration<float>(now - last_feedback_at_).count();
        const bool current = feedback.gesture != app::TouchpadFeedbackGesture::None || has_points;
        const float alpha = current ? 0.82f : std::max(0.0f, 1.0f - age / 0.5f);
        if (alpha <= 0.0f) return;

        nvgSave(vg);
        nvgGlobalAlpha(vg, alpha);
        for (size_t i = 0; i < trails_.size(); ++i) {
            if (trail_counts_[i] < 2) continue;
            nvgBeginPath(vg);
            for (size_t j = 0; j < trail_counts_[i]; ++j) {
                const auto& point = trails_[i][j];
                const float px = x + width * static_cast<float>(point.screen_x) / 1279.0f;
                const float py = y + height * static_cast<float>(point.screen_y) / 719.0f;
                if (j == 0) nvgMoveTo(vg, px, py);
                else nvgLineTo(vg, px, py);
            }
            nvgStrokeColor(vg, nvgRGBA(115, 235, 180, 150));
            nvgStrokeWidth(vg, 5.0f);
            nvgStroke(vg);
        }
        for (const auto& point : last_feedback_.points) {
            if (!point.active) continue;
            const float px = x + width * static_cast<float>(point.screen_x) / 1279.0f;
            const float py = y + height * static_cast<float>(point.screen_y) / 719.0f;
            nvgBeginPath(vg);
            nvgCircle(vg, px, py, 24.0f);
            nvgStrokeColor(vg, nvgRGBA(115, 235, 180, 235));
            nvgStrokeWidth(vg, 3.0f);
            nvgStroke(vg);
            nvgBeginPath(vg);
            nvgCircle(vg, px, py, 7.0f);
            nvgFillColor(vg, nvgRGBA(115, 235, 180, 210));
            nvgFill(vg);
        }

        std::string label;
        switch (last_feedback_.gesture) {
            case app::TouchpadFeedbackGesture::Tap: label = brls::getStr("lunarnx/stream/touchpad_tap"); break;
            case app::TouchpadFeedbackGesture::Pan: label = brls::getStr("lunarnx/stream/touchpad_pan"); break;
            case app::TouchpadFeedbackGesture::LongPress: label = brls::getStr("lunarnx/stream/touchpad_long_press"); break;
            default: break;
        }
        if (!label.empty()) {
            nvgBeginPath(vg);
            nvgRoundedRect(vg, x + width * 0.5f - 86.0f, y + 58.0f, 172.0f, 38.0f, 12.0f);
            nvgFillColor(vg, nvgRGBA(10, 20, 16, 210));
            nvgFill(vg);
            nvgFontSize(vg, 16.0f);
            nvgFontFace(vg, "sans-bold");
            nvgFillColor(vg, nvgRGBA(240, 255, 246, 255));
            nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
            nvgText(vg, x + width * 0.5f, y + 77.0f, label.c_str(), nullptr);
        }
        nvgRestore(vg);
    }

private:
    static constexpr size_t kTrailPoints = 12;

    void appendTrail(size_t index, const app::TouchpadFeedbackPoint& point) {
        if (index >= trails_.size() || !point.active) return;
        auto& count = trail_counts_[index];
        auto& trail = trails_[index];
        if (count > 0 && trail[count - 1].screen_x == point.screen_x &&
            trail[count - 1].screen_y == point.screen_y) return;
        if (count < trail.size()) {
            trail[count++] = point;
            return;
        }
        std::move(trail.begin() + 1, trail.end(), trail.begin());
        trail.back() = point;
    }

    std::shared_ptr<app::IStreamRuntime> runtime_;
    app::TouchpadFeedback last_feedback_{};
    std::chrono::steady_clock::time_point last_feedback_at_{};
    std::array<std::array<app::TouchpadFeedbackPoint, kTrailPoints>, 2> trails_{};
    std::array<size_t, 2> trail_counts_{};
};

}

StreamView::StreamView(std::shared_ptr<app::IStreamRuntime> runtime)
    : runtime_(std::move(runtime)) {
    brls::Application::getPlatform()->disableScreenDimming(true);
    focus_subscription_ =
        brls::Application::getWindowFocusChangedEvent()->subscribe(
            [this](bool focused) { handleWindowFocusChanged(focused); });
}

StreamView::~StreamView() {
    alive_->store(false);
    terminal_stop_->store(true);
    lifecycle_generation_->invalidate();
    runtime_->setVideoPresentationSuspended(false);
    runtime_->requestStop();
    running_ = false;
    brls::Application::getWindowFocusChangedEvent()->unsubscribe(
        focus_subscription_);
    brls::Application::getPlatform()->disableScreenDimming(false);
    runtime_->inputRouter().setOwner(input::StreamInputOwner::Game);
    if (update_thread_.joinable()) update_thread_.join();
    if (!stop_started_.load()) {
        auto runtime = runtime_;
        lunar::platform::startNetworkWorker("stop-stream-fallback", [runtime]() {
            runtime->stopStream(false);
        });
    }
}

void StreamView::handleWindowFocusChanged(bool focused) {
    lunar::diagnosticLog("stream-view", "window focus changed focused=%s",
                         focused ? "true" : "false");
    if (!focused) {
        backgrounded_ = true;
        updateInputOwnership();
        return;
    }

    if (!backgrounded_.load()) return;
    if (terminal_stop_->load() || stop_started_.load()) return;
    if (foreground_recovery_running_.exchange(true)) return;
    backgrounded_ = false;

    auto runtime = runtime_;
    auto alive = alive_;
    auto terminal_stop = terminal_stop_;
    auto lifecycle_generation = lifecycle_generation_;
    const auto recovery_ticket = lifecycle_generation->capture();
    auto cancelled = [terminal_stop, lifecycle_generation, recovery_ticket]() {
        return terminal_stop->load() ||
            !lifecycle_generation->isCurrent(recovery_ticket);
    };
    const bool started = lunar::platform::startNetworkWorker(
        "resume-stream", [this, runtime, alive, cancelled]() {
            const bool recovered = !cancelled() &&
                runtime->resumeAfterForeground(cancelled);
            brls::sync([this, runtime, alive, cancelled, recovered]() {
                if (!alive->load() || cancelled()) return;
                foreground_recovery_running_ = false;
                if (recovered) {
                    updateInputOwnership();
                    brls::Application::notify(
                        brls::getStr("lunarnx/stream/resumed"));
                    return;
                }
                lunar::diagnosticLog("stream-view",
                                     "foreground stream recovery failed");
                brls::Application::notify(
                    brls::getStr("lunarnx/stream/resume_failed"));
                stopAndReturn();
            });
        });
    if (!started) {
        foreground_recovery_running_ = false;
        stopAndReturn();
    }
}

brls::View* StreamView::createContentView() {
    const auto& p = uiPalette();
    auto* root = new brls::Box(brls::Axis::COLUMN);
    content_root_ = root;
    root->setFocusable(true);
    root->setHideHighlight(true);

    // Touch shortcut inspired by XStreaming's in-stream options menu. A
    // leftward swipe beginning at the right edge opens it; a rightward swipe
    // closes it without consuming a controller button used by the game.
    root->addGestureRecognizer(new brls::PanGestureRecognizer(
        [this](brls::PanGestureStatus status, brls::Sound*) {
            if (status.state == brls::GestureState::UNSURE) {
                swipe_start_x_ = status.position.x;
                return;
            }
            if (status.state != brls::GestureState::END) return;
            const float distance = status.position.x - swipe_start_x_;
            if (!quick_menu_visible_ && !quality_menu_visible_ &&
                !quality_reconnect_running_.load() && !child_activity_visible_ &&
                !exit_pending_.load() &&
                swipe_start_x_ >= brls::Application::ORIGINAL_WINDOW_WIDTH - kQuickMenuEdgeWidth &&
                distance <= -kQuickMenuSwipeDistance) {
                setQuickMenuVisible(true);
            } else if (quick_menu_visible_ &&
                       distance >= kQuickMenuSwipeDistance) {
                setQuickMenuVisible(false);
            }
        },
        brls::PanAxis::HORIZONTAL));

    // Swipe down from the top edge for a compact quality panel (resolution
    // and bitrate). Choosing Apply rebuilds the current session with the new
    // profile, so it works for both Xbox and PlayStation streams.
    root->addGestureRecognizer(new brls::PanGestureRecognizer(
        [this](brls::PanGestureStatus status, brls::Sound*) {
            if (status.state == brls::GestureState::UNSURE) {
                swipe_start_y_ = status.position.y;
                return;
            }
            if (status.state != brls::GestureState::END) return;
            const float distance = status.position.y - swipe_start_y_;
            if (!quality_menu_visible_ && !quick_menu_visible_ &&
                !quality_reconnect_running_.load() && !child_activity_visible_ &&
                !exit_pending_.load() &&
                swipe_start_y_ <= kQualityMenuTopEdgeHeight &&
                distance >= kQualityMenuSwipeDistance) {
                setQualityMenuVisible(true);
            }
        },
        brls::PanAxis::VERTICAL));

    // The configured exit chord is detected in runLoop via a raw PadState.
    // Once the confirmation overlay is visible, A confirms and B cancels.
    root->registerAction(brls::getStr("lunarnx/stream/stop_action_confirm"),
        brls::ControllerButton::BUTTON_A,
        [this](brls::View*) -> bool {
            if (!exit_pending_.load()) return false;
            running_ = false;
            stopAndReturn();
            return true;
        });
    root->registerAction(brls::getStr("lunarnx/stream/stop_action_cancel"),
        brls::ControllerButton::BUTTON_B,
        [this](brls::View*) -> bool {
            if (!exit_pending_.load()) return false;
            cancelExitConfirmation();
            return true;
        });

    if (stream::usesZeroCopyRender(runtime_->getDefaultVideoBackend())) {
        auto* hardware_video = new HardwareVideoView(runtime_, terminal_stop_);
        hardware_video->setWidth(brls::Application::ORIGINAL_WINDOW_WIDTH);
        hardware_video->setHeight(brls::Application::ORIGINAL_WINDOW_HEIGHT);
        hardware_video->setDetachedPosition(0, 0);
        root->addView(hardware_video);
    } else {
        root->setBackgroundColor(nvgRGBA(0, 0, 0, 255));
        auto* software_video = new SoftwareVideoView();
        software_video->setWidth(brls::Application::ORIGINAL_WINDOW_WIDTH);
        software_video->setHeight(brls::Application::ORIGINAL_WINDOW_HEIGHT);
        software_video->setDetachedPosition(0, 0);
        root->addView(software_video);
    }

    // Top status bar
    overlay_ = new StreamOverlay(&runtime_->getPerfStats(), runtime_->getStreamPlatform());
    overlay_->detach();
    overlay_->setDetachedPosition(0, 0);
    root->addView(overlay_);

    // Detailed stats overlay (starts hidden)
    perf_overlay_ = new PerfOverlay(&runtime_->getPerfStats(), runtime_->getStreamPlatform());
    perf_overlay_->detach();
    perf_overlay_->setDetachedPosition(10, 76);
    root->addView(perf_overlay_);

    auto* touchpad_feedback = new TouchpadFeedbackView(runtime_);
    touchpad_feedback->setWidth(brls::Application::ORIGINAL_WINDOW_WIDTH);
    touchpad_feedback->setHeight(brls::Application::ORIGINAL_WINDOW_HEIGHT);
    touchpad_feedback->setDetachedPosition(0, 0);
    root->addView(touchpad_feedback);

    // The menu remains detached and hidden until the button chord is pressed.
    quick_menu_ = new brls::Box(brls::Axis::COLUMN);
    quick_menu_->setWidth(520);
    quick_menu_->setHeight(620);
    quick_menu_->setPadding(28, 32, 24, 32);
    quick_menu_->setBackgroundColor(nvgRGBA(14, 16, 24, 235));
    quick_menu_->setBorderThickness(1);
    quick_menu_->setBorderColor(p.border);
    quick_menu_->setCornerRadius(28);
    quick_menu_->setVisibility(brls::Visibility::GONE);
    quick_menu_->detach();
    quick_menu_->setDetachedPosition(
        (brls::Application::ORIGINAL_WINDOW_WIDTH - 520) / 2,
        (brls::Application::ORIGINAL_WINDOW_HEIGHT - 620) / 2);
    quick_menu_->registerAction(brls::getStr("lunarnx/stream/menu_close"),
        brls::ControllerButton::BUTTON_B,
        [this](brls::View*) -> bool {
            setQuickMenuVisible(false);
            return true;
        });

    auto* menu_title = new brls::Label();
    menu_title->setText(brls::getStr("lunarnx/stream/menu_title"));
    menu_title->setFontSize(25);
    menu_title->setTextColor(p.accent);
    menu_title->setHeight(52);
    quick_menu_->addView(menu_title);

    auto* menu_hint = new brls::Label();
    menu_hint->setText(brls::getStr("lunarnx/stream/menu_hint"));
    menu_hint->setFontSize(13);
    menu_hint->setTextColor(p.text_muted);
    menu_hint->setHeight(58);
    quick_menu_->addView(menu_hint);

    performance_button_ = new brls::Button();
    performance_button_->setHeight(52);
    performance_button_->setStyle(&brls::BUTTONSTYLE_DEFAULT);
    performance_button_->setCornerRadius(18);
    performance_button_->setHighlightCornerRadius(20);
    performance_button_->registerClickAction([this](brls::View*) -> bool {
        performance_visible_ = !performance_visible_;
        updatePerformanceVisibility();
        return true;
    });
    performance_button_->setMarginBottom(6);
    quick_menu_->addView(performance_button_);

    auto* settings_button = new brls::Button();
    settings_button->setHeight(52);
    settings_button->setStyle(&brls::BUTTONSTYLE_DEFAULT);
    settings_button->setCornerRadius(18);
    settings_button->setHighlightCornerRadius(20);
    settings_button->setText(
        brls::getStr("lunarnx/stream/menu_stream_settings"));
    settings_button->registerClickAction([this](brls::View*) -> bool {
        child_activity_visible_ = true;
        runtime_->setVideoPresentationSuspended(true);
        setQuickMenuVisible(false);
        if (runtime_->getStreamPlatform() == app::StreamPlatform::PlayStation) {
            brls::Application::pushActivity(
                new PsSettingsActivity(loadPsSettings()),
                brls::TransitionAnimation::NONE);
        } else {
            brls::Application::pushActivity(
                new StreamSettingsActivity(nullptr, loadStreamSettings(), {},
                    StreamSettingsScope::Xbox),
                brls::TransitionAnimation::NONE);
        }
        return true;
    });
    settings_button->setMarginBottom(6);
    quick_menu_->addView(settings_button);

    auto* mapping_button = new brls::Button();
    mapping_button->setHeight(52);
    mapping_button->setStyle(&brls::BUTTONSTYLE_DEFAULT);
    mapping_button->setCornerRadius(18);
    mapping_button->setHighlightCornerRadius(20);
    mapping_button->setText(brls::getStr("lunarnx/stream/menu_button_mapping"));
    mapping_button->registerClickAction([this](brls::View*) -> bool {
        child_activity_visible_ = true;
        runtime_->setVideoPresentationSuspended(true);
        setQuickMenuVisible(false);
        brls::Application::pushActivity(new ButtonMappingActivity(
            runtime_->getStreamPlatform() == app::StreamPlatform::PlayStation
                ? input::ButtonMappingProfile::PlayStation
                : input::ButtonMappingProfile::Xbox),
            brls::TransitionAnimation::NONE);
        return true;
    });
    mapping_button->setMarginBottom(6);
    quick_menu_->addView(mapping_button);

    auto* platform_button = new brls::Button();
    platform_button->setHeight(52);
    platform_button->setStyle(&brls::BUTTONSTYLE_DEFAULT);
    platform_button->setCornerRadius(18);
    platform_button->setHighlightCornerRadius(20);
    platform_button->setText(brls::getStr(
        runtime_->getStreamPlatform() == app::StreamPlatform::PlayStation
            ? "lunarnx/stream/menu_ps_button"
            : "lunarnx/stream/menu_xbox_button"));
    platform_button->registerClickAction([this](brls::View*) -> bool {
        setQuickMenuVisible(false);
        runtime_->requestPlatformHomeButton();
        return true;
    });
    platform_button->setMarginBottom(6);
    quick_menu_->addView(platform_button);

    resume_button_ = new brls::Button();
    resume_button_->setHeight(52);
    resume_button_->setStyle(&brls::BUTTONSTYLE_DEFAULT);
    resume_button_->setCornerRadius(18);
    resume_button_->setHighlightCornerRadius(20);
    resume_button_->setText(brls::getStr("lunarnx/stream/menu_resume"));
    resume_button_->registerClickAction([this](brls::View*) -> bool {
        setQuickMenuVisible(false);
        return true;
    });
    resume_button_->setMarginBottom(6);
    quick_menu_->addView(resume_button_);

    auto* spacer = new brls::Box(brls::Axis::COLUMN);
    spacer->setGrow(1.0f);
    quick_menu_->addView(spacer);

    disconnect_button_ = new brls::Button();
    disconnect_button_->setHeight(52);
    disconnect_button_->setStyle(&brls::BUTTONSTYLE_BORDERED);
    disconnect_button_->setCornerRadius(18);
    disconnect_button_->setHighlightCornerRadius(20);
    disconnect_button_->setTextColor(p.error);
    disconnect_button_->registerClickAction([this](brls::View*) -> bool {
        handleQuickDisconnect();
        return true;
    });
    disconnect_button_->setMarginBottom(6);
    quick_menu_->addView(disconnect_button_);

    auto* menu_footer = new brls::Box(brls::Axis::ROW);
    menu_footer->setHeight(36);
    menu_footer->setAlignItems(brls::AlignItems::CENTER);
    auto* close_hint = new brls::Label();
    close_hint->setText(brls::getStr("lunarnx/stream/menu_close_hint"));
    close_hint->setFontSize(12);
    close_hint->setTextColor(p.text_muted);
    close_hint->setGrow(1.0f);
    close_hint->setHorizontalAlign(brls::HorizontalAlign::LEFT);
    menu_footer->addView(close_hint);
    auto* exit_hint = new brls::Label();
    exit_hint->setText(brls::getStr("lunarnx/stream/menu_exit_hint",
        input::formatExitChord(input::currentExitChord())));
    exit_hint->setFontSize(12);
    exit_hint->setTextColor(p.text_muted);
    exit_hint->setHorizontalAlign(brls::HorizontalAlign::RIGHT);
    menu_footer->addView(exit_hint);
    quick_menu_->addView(menu_footer);
    root->addView(quick_menu_);
    updatePerformanceVisibility();

    quality_menu_ = new brls::Box(brls::Axis::COLUMN);
    quality_menu_->setWidth(560);
    quality_menu_->setHeight(400);
    quality_menu_->setPadding(24, 32, 20, 32);
    quality_menu_->setBackgroundColor(nvgRGBA(14, 16, 24, 240));
    quality_menu_->setBorderThickness(1);
    quality_menu_->setBorderColor(p.border);
    quality_menu_->setCornerRadius(30);
    quality_menu_->setVisibility(brls::Visibility::GONE);
    quality_menu_->detach();
    quality_menu_->setDetachedPosition(
        (brls::Application::ORIGINAL_WINDOW_WIDTH - 560) / 2,
        (brls::Application::ORIGINAL_WINDOW_HEIGHT - 400) / 2);
    quality_menu_->registerAction(brls::getStr("lunarnx/stream/quality_close"),
        brls::ControllerButton::BUTTON_B,
        [this](brls::View*) -> bool {
            setQualityMenuVisible(false);
            return true;
        });

    auto* quality_accent = new brls::Box();
    quality_accent->setWidth(64);
    quality_accent->setHeight(4);
    quality_accent->setCornerRadius(2);
    quality_accent->setBackgroundColor(p.accent);
    quality_accent->setMarginBottom(12);
    quality_menu_->addView(quality_accent);

    auto* quality_title = new brls::Label();
    quality_title->setText(brls::getStr("lunarnx/stream/quality_title"));
    quality_title->setFontSize(25);
    quality_title->setTextColor(p.accent);
    quality_title->setHeight(40);
    quality_menu_->addView(quality_title);

    auto* quality_hint = new brls::Label();
    quality_hint->setText(brls::getStr("lunarnx/stream/quality_hint"));
    quality_hint->setFontSize(13);
    quality_hint->setTextColor(p.text_muted);
    quality_hint->setHeight(42);
    quality_menu_->addView(quality_hint);

    quality_resolution_button_ = new brls::Button();
    quality_resolution_button_->setHeight(58);
    quality_resolution_button_->setStyle(&brls::BUTTONSTYLE_DEFAULT);
    quality_resolution_button_->setCornerRadius(18);
    quality_resolution_button_->setHighlightCornerRadius(20);
    quality_resolution_button_->setTextColor(p.text);
    quality_resolution_button_->registerClickAction([this](brls::View*) -> bool {
        quality_height_ = quality_height_ >= 1080 ? 720 : 1080;
        quality_width_ = quality_height_ >= 1080 ? 1920 : 1280;
        updateQualityButtons();
        return true;
    });
    quality_menu_->addView(quality_resolution_button_);

    quality_bitrate_button_ = new brls::Button();
    quality_bitrate_button_->setHeight(58);
    quality_bitrate_button_->setStyle(&brls::BUTTONSTYLE_DEFAULT);
    quality_bitrate_button_->setCornerRadius(18);
    quality_bitrate_button_->setHighlightCornerRadius(20);
    quality_bitrate_button_->setTextColor(p.text);
    quality_bitrate_button_->setMarginTop(8);
    quality_bitrate_button_->registerClickAction([this](brls::View*) -> bool {
        static constexpr int kBitrates[] = {10000, 20000, 30000};
        int nearest = 0;
        int best = 1 << 30;
        for (int i = 0; i < 3; ++i) {
            const int delta = std::abs(quality_bitrate_kbps_ - kBitrates[i]);
            if (delta < best) { best = delta; nearest = i; }
        }
        quality_bitrate_kbps_ = kBitrates[(nearest + 1) % 3];
        updateQualityButtons();
        return true;
    });
    quality_menu_->addView(quality_bitrate_button_);

    auto* quality_divider = new brls::Box();
    quality_divider->setHeight(1);
    quality_divider->setBackgroundColor(p.border);
    quality_divider->setMarginTop(14);
    quality_divider->setMarginBottom(12);
    quality_menu_->addView(quality_divider);

    auto* action_row = new brls::Box(brls::Axis::ROW);
    action_row->setHeight(54);
    action_row->setAlignItems(brls::AlignItems::CENTER);

    auto* apply_button = new brls::Button();
    stylePrimaryButton(apply_button);
    apply_button->setHeight(54);
    apply_button->setCornerRadius(20);
    apply_button->setHighlightCornerRadius(22);
    apply_button->setText(brls::getStr("lunarnx/stream/quality_apply"));
    apply_button->setGrow(1.0f);
    apply_button->registerClickAction([this](brls::View*) -> bool {
        applyQualitySettings();
        return true;
    });
    action_row->addView(apply_button);

    auto* exit_button = new brls::Button();
    exit_button->setHeight(54);
    exit_button->setStyle(&brls::BUTTONSTYLE_DEFAULT);
    exit_button->setCornerRadius(20);
    exit_button->setHighlightCornerRadius(22);
    exit_button->setBorderThickness(1);
    exit_button->setBorderColor(p.error);
    exit_button->setTextColor(p.error);
    exit_button->setText(brls::getStr("lunarnx/stream/quality_exit"));
    exit_button->setMarginLeft(12);
    exit_button->setGrow(1.0f);
    exit_button->registerClickAction([this](brls::View*) -> bool {
        setQualityMenuVisible(false);
        handleExitShortcut();
        return true;
    });
    action_row->addView(exit_button);
    quality_menu_->addView(action_row);

    auto* quality_close_hint = new brls::Label();
    quality_close_hint->setText(brls::getStr("lunarnx/stream/quality_close_hint"));
    quality_close_hint->setFontSize(12);
    quality_close_hint->setTextColor(p.text_muted);
    quality_close_hint->setHeight(32);
    quality_close_hint->setMarginTop(8);
    quality_close_hint->setHorizontalAlign(brls::HorizontalAlign::RIGHT);
    quality_menu_->addView(quality_close_hint);
    root->addView(quality_menu_);

    // Exit confirmation — a real two-button modal, shown both for the
    // quality-panel exit action and for the configured exit shortcut.
    confirm_box_ = new brls::Box(brls::Axis::COLUMN);
    confirm_box_->setBackgroundColor(p.stream_overlay);
    confirm_box_->setBorderThickness(1);
    confirm_box_->setBorderColor(p.accent);
    confirm_box_->setCornerRadius(24);
    confirm_box_->setPadding(22, 30, 18, 30);
    confirm_box_->setWidth(520);
    confirm_box_->setHeight(210);
    confirm_box_->setAlignItems(brls::AlignItems::CENTER);
    confirm_box_->setJustifyContent(brls::JustifyContent::CENTER);
    confirm_box_->setVisibility(brls::Visibility::GONE);
    confirm_box_->detach();
    int sw = brls::Application::ORIGINAL_WINDOW_WIDTH;
    int sh = brls::Application::ORIGINAL_WINDOW_HEIGHT;
    confirm_box_->setDetachedPosition(
        (sw - 520) / 2,
        (sh - 210) / 2);

    auto* confirm_title = new brls::Label();
    confirm_title->setText(brls::getStr("lunarnx/stream/stop_title"));
    confirm_title->setFontSize(13);
    confirm_title->setTextColor(p.accent);
    confirm_title->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    confirm_box_->addView(confirm_title);

    auto* confirm_text = new brls::Label();
    confirm_text_ = confirm_text;
    confirm_text->setText(brls::getStr("lunarnx/stream/stop_confirm"));
    confirm_text->setWidth(460);
    confirm_text->setHeight(48);
    confirm_text->setFontSize(22);
    confirm_text->setTextColor(nvgRGBA(255, 255, 255, 255));
    confirm_text->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    confirm_text->setVerticalAlign(brls::VerticalAlign::CENTER);
    confirm_box_->addView(confirm_text);

    auto* confirm_buttons = new brls::Box(brls::Axis::ROW);
    confirm_buttons->setWidth(460);
    confirm_buttons->setHeight(52);
    confirm_buttons->setMarginTop(16);
    confirm_buttons->setAlignItems(brls::AlignItems::CENTER);

    auto* cancel_button = new brls::Button();
    styleSecondaryButton(cancel_button);
    cancel_button->setHeight(52);
    cancel_button->setCornerRadius(20);
    cancel_button->setHighlightCornerRadius(22);
    cancel_button->setText(brls::getStr("lunarnx/common/cancel"));
    cancel_button->setGrow(1.0f);
    cancel_button->registerClickAction([this](brls::View*) -> bool {
        cancelExitConfirmation();
        return true;
    });
    confirm_buttons->addView(cancel_button);

    auto* modal_exit_button = new brls::Button();
    modal_exit_button->setHeight(52);
    modal_exit_button->setStyle(&brls::BUTTONSTYLE_DEFAULT);
    modal_exit_button->setCornerRadius(20);
    modal_exit_button->setHighlightCornerRadius(22);
    modal_exit_button->setBorderThickness(1);
    modal_exit_button->setBorderColor(p.error);
    modal_exit_button->setTextColor(p.error);
    modal_exit_button->setText(brls::getStr("lunarnx/stream/quality_exit"));
    modal_exit_button->setMarginLeft(12);
    modal_exit_button->setGrow(1.0f);
    modal_exit_button->registerClickAction([this](brls::View*) -> bool {
        if (!exit_pending_.load()) return true;
        running_ = false;
        stopAndReturn();
        return true;
    });
    confirm_buttons->addView(modal_exit_button);
    confirm_exit_button_ = modal_exit_button;
    confirm_box_->addView(confirm_buttons);

    auto* confirm_hint = new brls::Label();
    confirm_hint_ = confirm_hint;
    confirm_hint->setText(brls::getStr("lunarnx/stream/stop_cancel_hint"));
    confirm_hint->setFontSize(12);
    confirm_hint->setHeight(18);
    confirm_hint->setMarginTop(8);
    confirm_hint->setTextColor(nvgRGBA(140, 140, 140, 255));
    confirm_hint->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    confirm_box_->addView(confirm_hint);
    root->addView(confirm_box_);

    auto schedule_stop = [this]() noexcept {
        try {
            auto alive = alive_;
            brls::sync([this, alive]() {
                if (alive->load()) stopAndReturn();
            });
        } catch (...) {
            terminal_stop_->store(true);
            try { runtime_->requestStop(); } catch (...) {}
        }
    };
    running_ = true;
    bool thread_started = false;
    try {
        update_thread_ = std::thread([this, schedule_stop]() {
            try {
                runLoop();
            } catch (const std::exception& e) {
                lunar::diagnosticLog("stream-view", "update thread failed: %s", e.what());
                running_ = false;
                schedule_stop();
            } catch (...) {
                lunar::diagnosticLog("stream-view", "update thread failed: unknown exception");
                running_ = false;
                schedule_stop();
            }
        });
        thread_started = true;
    } catch (const std::exception& e) {
        running_ = false;
        lunar::diagnosticLog("stream-view", "update thread start failed: %s", e.what());
    } catch (...) {
        running_ = false;
        lunar::diagnosticLog("stream-view", "update thread start failed: unknown exception");
    }
    if (!thread_started) {
        schedule_stop();
    }

    return root;
}

void StreamView::handleExitShortcut() {
    if (!alive_->load() || terminal_stop_->load()) return;
    if (backgrounded_.load() || foreground_recovery_running_.load() ||
        quality_reconnect_running_.load() || quick_menu_visible_ ||
        quality_menu_visible_ || child_activity_visible_) {
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (exit_pending_.load() &&
        now - exit_press_time_ < std::chrono::seconds(3)) {
        running_ = false;
        stopAndReturn();
        return;
    }
    exit_pending_ = true;
    exit_press_time_ = now;
    updateInputOwnership();
    if (confirm_box_) {
        if (confirm_text_) {
            confirm_text_->setText(brls::getStr("lunarnx/stream/stop_confirm"));
        }
        if (confirm_hint_) {
            confirm_hint_->setText(brls::getStr("lunarnx/stream/stop_cancel_hint"));
        }
        confirm_box_->setVisibility(brls::Visibility::VISIBLE);
        if (confirm_exit_button_) {
            brls::Application::giveFocus(confirm_exit_button_);
        } else if (content_root_) {
            brls::Application::giveFocus(content_root_);
        }
    }
}

void StreamView::cancelExitConfirmation() {
    if (!exit_pending_.exchange(false)) return;
    updateInputOwnership();
    if (confirm_box_) confirm_box_->setVisibility(brls::Visibility::GONE);
    if (content_root_) brls::Application::giveFocus(content_root_);
}

void StreamView::showStoppingOverlay() {
    if (stopping_overlay_) {
        stopping_overlay_->setVisibility(brls::Visibility::VISIBLE);
        return;
    }
    if (!content_root_) return;

    const auto& p = uiPalette();
    stopping_overlay_ = new brls::Box(brls::Axis::COLUMN);
    stopping_overlay_->setWidth(brls::Application::ORIGINAL_WINDOW_WIDTH);
    stopping_overlay_->setHeight(brls::Application::ORIGINAL_WINDOW_HEIGHT);
    stopping_overlay_->setBackgroundColor(nvgRGBA(0, 0, 0, 176));
    stopping_overlay_->setAlignItems(brls::AlignItems::CENTER);
    stopping_overlay_->setJustifyContent(brls::JustifyContent::CENTER);
    stopping_overlay_->setVisibility(brls::Visibility::GONE);
    stopping_overlay_->detach();
    stopping_overlay_->setDetachedPosition(0, 0);

    auto* stopping_card = new brls::Box(brls::Axis::COLUMN);
    stopping_card->setWidth(480);
    stopping_card->setHeight(220);
    stopping_card->setPadding(28, 30, 28, 30);
    stopping_card->setBackgroundColor(p.card);
    stopping_card->setBorderThickness(1);
    stopping_card->setBorderColor(p.accent);
    stopping_card->setCornerRadius(22);
    stopping_card->setAlignItems(brls::AlignItems::CENTER);
    stopping_card->setJustifyContent(brls::JustifyContent::CENTER);

    auto* stopping_spinner =
        new brls::ProgressSpinner(brls::ProgressSpinnerSize::LARGE);
    stopping_spinner->setWidth(72);
    stopping_spinner->setHeight(72);
    stopping_spinner->setMarginBottom(20);
    stopping_card->addView(stopping_spinner);

    auto* stopping_label = new brls::Label();
    stopping_label->setWidth(420);
    stopping_label->setHeight(48);
    stopping_label->setText(brls::getStr("lunarnx/stream/stopping"));
    stopping_label->setFontSize(20);
    stopping_label->setTextColor(p.text);
    stopping_label->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    stopping_label->setVerticalAlign(brls::VerticalAlign::CENTER);
    stopping_card->addView(stopping_label);

    stopping_overlay_->addView(stopping_card);
    content_root_->addView(stopping_overlay_,
                           content_root_->getChildren().size());
    stopping_overlay_->setVisibility(brls::Visibility::VISIBLE);
}

void StreamView::stopAndReturn() {
    if (child_activity_visible_) {
        if (!deferred_stop_.exchange(true)) {
            lunar::diagnosticLog(
                "stream-view",
                "deferring stream exit until child activity closes");
        }
        terminal_stop_->store(true);
        lifecycle_generation_->invalidate();
        runtime_->requestStop();
        running_ = false;
        return;
    }
    if (stop_started_.exchange(true)) return;
    terminal_stop_->store(true);
    lifecycle_generation_->invalidate();
    runtime_->requestStop();
    if (confirm_box_) confirm_box_->setVisibility(brls::Visibility::GONE);
    showStoppingOverlay();
    brls::Application::blockInputs();
    running_ = false;
    runtime_->inputRouter().setOwner(input::StreamInputOwner::Game);
    auto runtime = runtime_;
    auto alive = alive_;
    const auto state = runtime_->getState();
    const bool report_disconnect =
        state != app::StreamState::Disconnected && state != app::StreamState::Error;
    const bool started = lunar::platform::startNetworkWorker(
        "stop-stream", [runtime, alive, report_disconnect]() {
            const auto stop_started_at = std::chrono::steady_clock::now();
            lunar::persistentEventLog("stream-view", "stop stream worker begin");
            runtime->stopStream(report_disconnect);
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - stop_started_at);
            lunar::persistentEventLog(
                "stream-view",
                "stop stream worker complete total_ms=%lld slow=%s",
                static_cast<long long>(elapsed.count()),
                elapsed >= kSlowStreamStopThreshold ? "true" : "false");
            brls::sync([alive]() {
                brls::Application::unblockInputs();
                if (!alive->load()) return;
                brls::Application::popActivity(
                    brls::TransitionAnimation::NONE);
            });
        });
    if (!started) {
        // requestStop() is terminal: once it has been issued the runtime
        // cannot safely be presented as live again. Thread creation failure is
        // exceptional, so finish cleanup synchronously instead of reviving a
        // half-cancelled stream.
        lunar::diagnosticLog(
            "stream-view", "stop worker unavailable; cleaning up inline");
        runtime->stopStream(report_disconnect);
        if (stopping_overlay_) {
            stopping_overlay_->setVisibility(brls::Visibility::GONE);
        }
        brls::Application::unblockInputs();
        if (alive_->load()) {
            brls::Application::popActivity(
                brls::TransitionAnimation::NONE);
        }
    }
}

void StreamView::setQualityMenuVisible(bool visible) {
    if (!quality_menu_ || quality_menu_visible_ == visible) return;
    if (visible) {
        if (quick_menu_visible_ || child_activity_visible_ ||
            exit_pending_.load() || backgrounded_.load() ||
            foreground_recovery_running_.load() ||
            quality_reconnect_running_.load()) {
            return;
        }
        refreshQualitySelection();
    }
    quality_menu_visible_ = visible;
    quality_menu_->setVisibility(
        visible ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    updateInputOwnership();
    if (visible && quality_resolution_button_) {
        brls::Application::giveFocus(quality_resolution_button_);
    } else if (!visible && content_root_) {
        brls::Application::giveFocus(content_root_);
    }
}

void StreamView::refreshQualitySelection() {
    if (runtime_->getStreamPlatform() == app::StreamPlatform::PlayStation) {
        const auto settings = loadPsSettings();
        quality_width_ = settings.width;
        quality_height_ = settings.height;
        quality_bitrate_kbps_ = settings.bitrate_kbps;
    } else {
        const auto settings = loadStreamSettings();
        quality_width_ = settings.width;
        quality_height_ = settings.height;
        quality_bitrate_kbps_ = settings.bitrate_kbps;
    }
    if (quality_height_ >= 1080) {
        quality_width_ = 1920;
        quality_height_ = 1080;
    } else {
        quality_width_ = 1280;
        quality_height_ = 720;
    }
    quality_initial_width_ = quality_width_;
    quality_initial_height_ = quality_height_;
    quality_initial_bitrate_kbps_ = quality_bitrate_kbps_;
    updateQualityButtons();
}

void StreamView::updateQualityButtons() {
    if (quality_resolution_button_) {
        quality_resolution_button_->setText(brls::getStr(
            "lunarnx/stream/quality_resolution",
            quality_height_ >= 1080 ? "1080p" : "720p"));
    }
    if (quality_bitrate_button_) {
        quality_bitrate_button_->setText(brls::getStr(
            "lunarnx/stream/quality_bitrate",
            quality_bitrate_kbps_ / 1000));
    }
}

void StreamView::applyQualitySettings() {
    if (!quality_menu_ || quality_reconnect_running_.load()) return;
    const bool changed = quality_width_ != quality_initial_width_ ||
        quality_height_ != quality_initial_height_ ||
        quality_bitrate_kbps_ != quality_initial_bitrate_kbps_;
    if (!changed) {
        setQualityMenuVisible(false);
        return;
    }

    bool saved = false;
    if (runtime_->getStreamPlatform() == app::StreamPlatform::PlayStation) {
        auto settings = loadPsSettings();
        settings.width = quality_width_;
        settings.height = quality_height_;
        settings.bitrate_kbps = quality_bitrate_kbps_;
        saved = savePsSettings(settings);
    } else {
        auto settings = loadStreamSettings();
        settings.width = quality_width_;
        settings.height = quality_height_;
        settings.bitrate_kbps = quality_bitrate_kbps_;
        saved = saveStreamSettings(settings);
    }
    if (!saved) {
        brls::Application::notify(
            brls::getStr("lunarnx/stream/quality_save_failed"));
        return;
    }

    setQualityMenuVisible(false);
    quality_reconnect_worker_done_ = false;
    quality_reconnect_running_ = true;
    updateInputOwnership();
    showQualityReconnectOverlay();

    auto runtime = runtime_;
    auto alive = alive_;
    auto terminal = terminal_stop_;
    const int width = quality_width_;
    const int height = quality_height_;
    const int bitrate_kbps = quality_bitrate_kbps_;
    auto cancelled = [alive, terminal]() {
        return !alive->load() || terminal->load();
    };
    const bool started = lunar::platform::startNetworkWorker(
        "quality-stream", [this, runtime, alive, terminal, width, height,
                           bitrate_kbps, cancelled]() {
            bool ok = false;
            try {
                ok = !cancelled() &&
                    runtime->restartWithQuality(width, height, bitrate_kbps,
                                                cancelled);
            } catch (const std::exception& e) {
                lunar::diagnosticLog("stream-view",
                                     "quality restart exception: %s", e.what());
            } catch (...) {
                lunar::diagnosticLog("stream-view",
                                     "quality restart unknown exception");
            }
            brls::sync([this, alive, terminal, ok]() {
                if (!alive->load() || terminal->load()) return;
                quality_reconnect_worker_done_ = true;
                if (!ok) {
                    quality_reconnect_running_ = false;
                    hideQualityReconnectOverlay();
                    updateInputOwnership();
                    brls::Application::notify(
                        brls::getStr("lunarnx/stream/quality_reconnect_failed"));
                    stopAndReturn();
                }
            });
        });
    if (!started) {
        quality_reconnect_running_ = false;
        quality_reconnect_worker_done_ = true;
        hideQualityReconnectOverlay();
        updateInputOwnership();
        brls::Application::notify(
            brls::getStr("lunarnx/stream/quality_reconnect_failed"));
    }
}

void StreamView::showQualityReconnectOverlay() {
    if (quality_reconnect_overlay_) {
        quality_reconnect_overlay_->setVisibility(brls::Visibility::VISIBLE);
        return;
    }
    if (!content_root_) return;
    const auto& p = uiPalette();
    quality_reconnect_overlay_ = new brls::Box(brls::Axis::COLUMN);
    quality_reconnect_overlay_->setWidth(brls::Application::ORIGINAL_WINDOW_WIDTH);
    quality_reconnect_overlay_->setHeight(brls::Application::ORIGINAL_WINDOW_HEIGHT);
    quality_reconnect_overlay_->setBackgroundColor(nvgRGBA(0, 0, 0, 176));
    quality_reconnect_overlay_->setAlignItems(brls::AlignItems::CENTER);
    quality_reconnect_overlay_->setJustifyContent(brls::JustifyContent::CENTER);
    quality_reconnect_overlay_->setVisibility(brls::Visibility::GONE);
    quality_reconnect_overlay_->detach();
    quality_reconnect_overlay_->setDetachedPosition(0, 0);

    auto* card = new brls::Box(brls::Axis::COLUMN);
    card->setWidth(480);
    card->setHeight(220);
    card->setPadding(28, 30, 28, 30);
    card->setBackgroundColor(p.card);
    card->setBorderThickness(1);
    card->setBorderColor(p.accent);
    card->setCornerRadius(22);
    card->setAlignItems(brls::AlignItems::CENTER);
    card->setJustifyContent(brls::JustifyContent::CENTER);

    auto* spinner = new brls::ProgressSpinner(brls::ProgressSpinnerSize::LARGE);
    spinner->setWidth(72);
    spinner->setHeight(72);
    spinner->setMarginBottom(20);
    card->addView(spinner);

    auto* label = new brls::Label();
    label->setWidth(420);
    label->setHeight(48);
    label->setText(brls::getStr("lunarnx/stream/quality_reconnecting"));
    label->setFontSize(20);
    label->setTextColor(p.text);
    label->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    label->setVerticalAlign(brls::VerticalAlign::CENTER);
    card->addView(label);

    quality_reconnect_overlay_->addView(card);
    content_root_->addView(quality_reconnect_overlay_,
                           content_root_->getChildren().size());
    quality_reconnect_overlay_->setVisibility(brls::Visibility::VISIBLE);
}

void StreamView::hideQualityReconnectOverlay() {
    if (quality_reconnect_overlay_) {
        quality_reconnect_overlay_->setVisibility(brls::Visibility::GONE);
    }
}

void StreamView::setQuickMenuVisible(bool visible) {
    if (!quick_menu_ || quick_menu_visible_ == visible) return;
    quick_menu_visible_ = visible;
    quick_menu_->setVisibility(
        visible ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    updateInputOwnership();

    disconnect_armed_ = false;
    if (disconnect_button_) {
        disconnect_button_->setText(brls::getStr("lunarnx/stream/menu_disconnect"));
    }
    if (visible && performance_button_) {
        brls::Application::giveFocus(performance_button_);
    } else if (!visible && content_root_) {
        brls::Application::giveFocus(content_root_);
    }
}

void StreamView::updateInputOwnership() {
    const bool ui_owns_input = quick_menu_visible_ || quality_menu_visible_ ||
        child_activity_visible_ || exit_pending_.load() || backgrounded_.load() ||
        foreground_recovery_running_.load() || quality_reconnect_running_.load();
    runtime_->inputRouter().setOwner(ui_owns_input
        ? input::StreamInputOwner::Ui
        : input::StreamInputOwner::Game);
}

void StreamView::onPause() {
    if (child_activity_visible_) {
        runtime_->setVideoPresentationSuspended(true);
        updateInputOwnership();
    }
}

void StreamView::onResume() {
    child_activity_visible_ = false;
    runtime_->setVideoPresentationSuspended(false);
    updateInputOwnership();
    if (deferred_stop_.exchange(false)) {
        auto alive = alive_;
        brls::sync([this, alive]() {
            if (alive->load()) stopAndReturn();
        });
        return;
    }
    if (content_root_) brls::Application::giveFocus(content_root_);
    if (!controls_hint_shown_) {
        controls_hint_shown_ = true;
        brls::Application::notify(brls::getStr(
            "lunarnx/stream/controls_hint",
            input::formatExitChord(input::currentExitChord())));
    }
}

void StreamView::updatePerformanceVisibility() {
    if (overlay_) {
        overlay_->setVisibility(performance_visible_
            ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    }
    if (!performance_visible_ && perf_overlay_) {
        perf_overlay_->setVisible(false);
    }
    if (performance_button_) {
        performance_button_->setText(brls::getStr(performance_visible_
            ? "lunarnx/stream/menu_hide_performance"
            : "lunarnx/stream/menu_show_performance"));
    }
}

void StreamView::handleQuickDisconnect() {
    const auto now = std::chrono::steady_clock::now();
    if (disconnect_armed_.load()) {
        const auto armed_at = std::chrono::steady_clock::time_point(
            std::chrono::steady_clock::duration(disconnect_arm_ticks_.load()));
        if (now - armed_at < kQuickDisconnectConfirmWindow) {
            stopAndReturn();
            return;
        }
    }

    disconnect_arm_ticks_ = now.time_since_epoch().count();
    disconnect_armed_ = true;
    if (disconnect_button_) {
        disconnect_button_->setText(
            brls::getStr("lunarnx/stream/menu_disconnect_confirm"));
    }
}

void StreamView::runLoop() {
    using namespace std::chrono;
    PadState exit_pad{};
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&exit_pad);
    bool exit_chord_down = false;
    auto last_stats = steady_clock::now();
    auto last_ui = last_stats;
    uint32_t last_frames = 0;
    while (running_) {
        std::this_thread::sleep_for(milliseconds(50));

        padUpdate(&exit_pad);
        const uint64_t raw_buttons = padGetButtons(&exit_pad);
        const uint64_t exit_chord = input::currentExitChord();
        const bool chord_down = exit_chord != 0 &&
            (raw_buttons & exit_chord) == exit_chord;
        if (chord_down && !exit_chord_down) {
            auto alive = alive_;
            brls::sync([this, alive]() {
                if (alive->load()) handleExitShortcut();
            });
        }
        exit_chord_down = chord_down;

        const auto now = steady_clock::now();
        if (now - last_ui < milliseconds(500)) continue;
        last_ui = now;

        auto& p = runtime_->getPerfStats();
        uint32_t frames = p.video_frames.load();
        float sec = duration<float>(now - last_stats).count();
        float fps = (frames - last_frames) / (sec > 0 ? sec : 1.0f);
        last_frames = frames;
        last_stats = now;

        if (disconnect_armed_.load()) {
            const auto disconnect_arm_ticks = disconnect_arm_ticks_.load();
            const auto disconnect_armed_at = steady_clock::time_point(
                steady_clock::duration(disconnect_arm_ticks));
            if (now - disconnect_armed_at >= kQuickDisconnectConfirmWindow) {
                auto alive = alive_;
                brls::sync([alive, this, disconnect_arm_ticks]() {
                    if (!alive->load() || !disconnect_armed_.load() ||
                        disconnect_arm_ticks_.load() != disconnect_arm_ticks) return;
                    disconnect_armed_ = false;
                    if (disconnect_button_) {
                        disconnect_button_->setText(
                            brls::getStr("lunarnx/stream/menu_disconnect"));
                    }
                });
            }
        }


        // Update overlays
        int w = runtime_->getStreamWidth();
        int h = runtime_->getStreamHeight();
        std::string res = std::to_string(w) + "x" + std::to_string(h);
        std::string video_backend = stream::videoBackendOverlayName(
            runtime_->getDefaultVideoBackend());
        std::string video_codec = stream::videoCodecOverlayName(
            runtime_->getVideoCodec());
        auto alive = alive_;
        brls::sync([alive, this, fps, res, video_backend, video_codec]() {
            if (!alive->load()) return;
            if (overlay_) overlay_->update(fps, res, video_codec);
            if (perf_overlay_) {
                perf_overlay_->update(fps, res, video_backend, video_codec);
            }
        });

        // Detect disconnect/error
        auto state = runtime_->getState();
        if (quality_reconnect_running_.load()) {
            if (state == app::StreamState::Streaming &&
                quality_reconnect_worker_done_.load()) {
                auto alive_check = alive_;
                brls::sync([this, alive_check]() {
                    if (!alive_check->load()) return;
                    quality_reconnect_running_ = false;
                    hideQualityReconnectOverlay();
                    updateInputOwnership();
                });
            } else if (quality_reconnect_worker_done_.load() &&
                       (state == app::StreamState::Disconnected ||
                        state == app::StreamState::Error)) {
                auto alive_check = alive_;
                brls::sync([this, alive_check]() {
                    if (!alive_check->load()) return;
                    quality_reconnect_running_ = false;
                    hideQualityReconnectOverlay();
                    updateInputOwnership();
                    brls::Application::notify(
                        brls::getStr("lunarnx/stream/quality_reconnect_failed"));
                    running_ = false;
                    stopAndReturn();
                });
                return;
            }
        }
        if (!backgrounded_.load() &&
            !foreground_recovery_running_.load() &&
            !quality_reconnect_running_.load() &&
            (state == app::StreamState::Disconnected ||
             state == app::StreamState::Error)) {
            running_ = false;
            auto alive = alive_;
            brls::sync([alive, this]() {
                if (!alive->load()) return;
                stopAndReturn();
            });
            return;
        }
    }
}

} // namespace lunar::ui
#endif
