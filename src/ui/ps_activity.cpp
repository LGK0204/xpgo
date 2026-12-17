#ifdef __SWITCH__
#include "ps_activity.h"
#include "ps_registration_activity.h"
#include "psn_login_activity.h"
#include "about_activity.h"
#include "ps_settings_activity.h"
#include "stream_view.h"
#include "grid_navigation.h"
#include "ui_style.h"
#include "../common.h"
#include "../diagnostics.h"
#include "../platform/network_worker.h"
#include "../ps/ps_stream_controller.h"
#include "../ps/psn_auth_manager.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <thread>

namespace lunar::ui {
namespace {

void appendMockReplayConsole(std::vector<ps::PsConsole>& hosts) {
    if (!ps::psMockReplayEnabled()) return;
    const auto existing = std::find_if(hosts.begin(), hosts.end(),
        [](const ps::PsConsole& host) { return host.stable_id == "mock-replay"; });
    if (existing != hosts.end()) return;

    ps::PsConsole mock;
    mock.stable_id = "mock-replay";
    mock.server_mac = "000000000000";
    mock.nickname = "xpgo Mock PS5";
    mock.target = 1000100;
    mock.local = ps::PsLocalEndpoint{
        "mock-replay", 0, ps::PsConsoleState::Ready, true};
    mock.credentials = ps::RegisteredCredential{};
    mock.credentials->server_mac = mock.server_mac;
    mock.credentials->nickname = mock.nickname;
    mock.credentials->target = mock.target;
    hosts.push_back(std::move(mock));
}

struct PsConnectContext {
    std::atomic<bool> alive{true};
    std::atomic<bool> cancel_requested{false};
    std::atomic<bool> connect_worker_started{false};
    std::atomic<bool> connect_worker_done{false};
    std::atomic<bool> cancel_cleanup_started{false};
};

bool isTransientPsSessionError(const std::string& error) {
    return error.find("Connection Refused in Session Request") != std::string::npos ||
           error.find("Unknown Session Request Error") != std::string::npos;
}

bool psConnectCancelled(const std::shared_ptr<PsConnectContext>& context) {
    return !context->alive.load() || context->cancel_requested.load();
}

void runPsConnectCleanup(
    const std::shared_ptr<PsConnectContext>& context,
    const std::shared_ptr<ps::PsStreamController>& controller) noexcept {
    diagnosticLog("ui-ps-connect", "cancel cleanup begin");
    try {
        controller->setLaunchCallback({});
        controller->setLoginPinCallback({});
        controller->stopStream(false);
        diagnosticLog("ui-ps-connect", "cancel cleanup stream stopped");
    } catch (const std::exception& e) {
        diagnosticLog("ui-ps-connect", "cancel cleanup exception: %s", e.what());
    } catch (...) {
        diagnosticLog("ui-ps-connect", "cancel cleanup unknown exception");
    }
    brls::sync([context]() {
        if (!context->alive.load()) return;
        diagnosticLog("ui-ps-connect", "cancel cleanup pop activity");
        brls::Application::popActivity(brls::TransitionAnimation::NONE);
    });
}

bool schedulePsConnectCleanup(
    const std::shared_ptr<PsConnectContext>& context,
    const std::shared_ptr<ps::PsStreamController>& controller) {
    if (!context->cancel_requested.load() ||
        !context->connect_worker_done.load()) {
        return true;
    }
    if (context->cancel_cleanup_started.exchange(true)) return true;

    diagnosticLog("ui-ps-connect", "cancel cleanup scheduled");
    bool started = lunar::platform::startNetworkWorker(
        "cancel-ps-connect", [context, controller]() {
            runPsConnectCleanup(context, controller);
        });
    if (!started) {
        context->cancel_cleanup_started = false;
        diagnosticLog("ui-ps-connect", "cancel cleanup worker failed");
        return false;
    }
    return true;
}

void finalizePsConnectWorker(
    const std::shared_ptr<PsConnectContext>& context,
    const std::shared_ptr<ps::PsStreamController>& controller) noexcept {
    context->connect_worker_done = true;
    diagnosticLog("ui-ps-connect", "connect worker finalized cancelled=%d",
                  context->cancel_requested.load() ? 1 : 0);
    if (!context->cancel_requested.load() ||
        context->cancel_cleanup_started.exchange(true)) {
        return;
    }

    // The connection worker already owns a large stack and startStream() has
    // returned or unwound. Clean up on this same worker instead of requiring a
    // second thread slot at the exact point resource pressure may be highest.
    runPsConnectCleanup(context, controller);
}

class PsConnectWorkerFinalizer {
public:
    PsConnectWorkerFinalizer(
        std::shared_ptr<PsConnectContext> context,
        std::shared_ptr<ps::PsStreamController> controller)
        : context_(std::move(context)), controller_(std::move(controller)) {}

    ~PsConnectWorkerFinalizer() {
        finalizePsConnectWorker(context_, controller_);
    }

private:
    std::shared_ptr<PsConnectContext> context_;
    std::shared_ptr<ps::PsStreamController> controller_;
};

class PsConnectActivity : public brls::Activity {
public:
    PsConnectActivity(std::shared_ptr<ps::PsStreamController> controller,
                      std::shared_ptr<ps::PsManager> manager,
                      bool remote,
                      std::string console_name,
                      bool after_wake = false)
        : controller_(std::move(controller))
        , manager_(std::move(manager))
        , remote_(remote)
        , console_name_(std::move(console_name))
        , after_wake_(after_wake) {
        diagnosticLog("ui-ps-connect", "constructor name=%s after_wake=%d",
                      console_name_.c_str(), after_wake_ ? 1 : 0);
    }

    ~PsConnectActivity() override {
        context_->alive = false;
        controller_->setLaunchCallback({});
        controller_->setLoginPinCallback({});
        diagnosticLog("ui-ps-connect", "destructor callbacks cleared");
    }

    brls::View* createContentView() override {
        diagnosticLog("ui-ps-connect", "createContentView begin");
        const auto& p = uiPalette();
        auto* root = new brls::Box(brls::Axis::COLUMN);
        root->setWidth(brls::Application::ORIGINAL_WINDOW_WIDTH);
        root->setHeight(brls::Application::ORIGINAL_WINDOW_HEIGHT);
        root->setPadding(30, 48, 24, 48);
        root->setBackgroundColor(nvgRGBA(0, 0, 0, 0));
        root->setFocusable(true);
        root->setHideHighlight(true);
        root->registerAction(brls::getStr("lunarnx/common/cancel"),
            brls::ControllerButton::BUTTON_B,
            [this](brls::View*) -> bool {
                cancel();
                return true;
            });

        // Keep the PS connect screen visually aligned with StreamLoadingActivity
        // (the Xbox loading screen): same header, card, status, detail and footer.
        auto* header = new brls::Box(brls::Axis::ROW);
        header->setHeight(58);
        header->setAlignItems(brls::AlignItems::CENTER);
        auto* brand = makeBrandWordmark(26);
        header->addView(brand);
        auto* product = new brls::Label();
        product->setText(brls::getStr("lunarnx/ps/title"));
        product->setFontSize(15);
        product->setTextColor(p.text_muted);
        product->setHorizontalAlign(brls::HorizontalAlign::RIGHT);
        product->setVerticalAlign(brls::VerticalAlign::CENTER);
        product->setGrow(1.0f);
        header->addView(product);
        root->addView(header);

        auto* stage = new brls::Box(brls::Axis::COLUMN);
        stage->setGrow(1.0f);
        stage->setJustifyContent(brls::JustifyContent::CENTER);
        stage->setAlignItems(brls::AlignItems::CENTER);

        auto* card = new brls::Box(brls::Axis::COLUMN);
        card->setWidth(780);
        card->setHeight(430);
        card->setPadding(34, 46, 30, 46);
        card->setBackgroundColor(p.card);
        card->setBorderThickness(1);
        card->setBorderColor(p.border);
        card->setCornerRadius(22);
        card->setAlignItems(brls::AlignItems::CENTER);

        auto* eyebrow = new brls::Label();
        eyebrow->setText(brls::getStr("lunarnx/loading/starting"));
        eyebrow->setFontSize(14);
        eyebrow->setTextColor(p.accent);
        eyebrow->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        card->addView(eyebrow);

        auto* title = new brls::Label();
        title->setWidth(688);
        title->setHeight(52);
        title->setText(brls::getStr("lunarnx/ps/connect_title", console_name_));
        title->setFontSize(30);
        title->setTextColor(p.text);
        title->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        title->setVerticalAlign(brls::VerticalAlign::CENTER);
        card->addView(title);

        auto* target = new brls::Label();
        target->setWidth(688);
        target->setHeight(30);
        target->setText(brls::getStr("lunarnx/ps/connect_target"));
        target->setFontSize(16);
        target->setTextColor(p.text_muted);
        target->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        target->setVerticalAlign(brls::VerticalAlign::CENTER);
        card->addView(target);

        auto* spinner = new brls::ProgressSpinner(brls::ProgressSpinnerSize::LARGE);
        spinner->setWidth(88);
        spinner->setHeight(88);
        card->addView(spinner);

        status_ = new brls::Label();
        status_->setWidth(688);
        status_->setHeight(60);
        status_->setIsWrapping(true);
        status_->setText(brls::getStr("lunarnx/ps/connect_preparing"));
        status_->setFontSize(19);
        status_->setTextColor(p.text);
        status_->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        status_->setVerticalAlign(brls::VerticalAlign::CENTER);
        card->addView(status_);

        auto* detail = new brls::Label();
        detail->setWidth(688);
        detail->setHeight(44);
        detail->setText(brls::getStr("lunarnx/ps/connect_pipeline"));
        detail->setFontSize(14);
        detail->setTextColor(p.accent);
        detail->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        detail->setVerticalAlign(brls::VerticalAlign::CENTER);
        card->addView(detail);

        auto* wait_hint = new brls::Label();
        wait_hint->setWidth(688);
        wait_hint->setText(brls::getStr("lunarnx/ps/connect_wait_hint"));
        wait_hint->setFontSize(13);
        wait_hint->setTextColor(p.text_muted);
        wait_hint->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        card->addView(wait_hint);

        stage->addView(card);
        root->addView(stage);

        auto* footer = new brls::Label();
        footer->setHeight(34);
        footer->setText(brls::getStr("lunarnx/loading/footer_cancel"));
        footer->setFontSize(14);
        footer->setTextColor(p.text_muted);
        footer->setHorizontalAlign(brls::HorizontalAlign::RIGHT);
        footer->setVerticalAlign(brls::VerticalAlign::CENTER);
        root->addView(footer);

        auto* frame = makeAppFrame("xpgo", root);
        frame->setHeaderVisibility(brls::Visibility::GONE);
        frame->setFooterVisibility(brls::Visibility::GONE);
        diagnosticLog("ui-ps-connect", "createContentView complete");
        return frame;
    }

    void onContentAvailable() override {
        diagnosticLog("ui-ps-connect", "onContentAvailable begin");
        auto context = context_;
        auto controller = controller_;
        auto manager = manager_;
        const bool remote = remote_;
        controller_->setLoginPinCallback([this, context](bool incorrect) {
            brls::sync([this, context, incorrect]() {
                if (!context->alive.load()) return;
                requestLoginPin(incorrect);
            });
        });
        controller_->setLaunchCallback([this, context](app::StreamState state,
                                                      const std::string& info) {
            brls::sync([this, context, state, info]() {
                if (!context->alive.load()) return;
                if (status_ && !info.empty()) status_->setText(info);
                if (state == app::StreamState::Streaming) openStream();
            });
        });
        brls::sync([this, context, controller, manager, remote]() {
            if (!context->alive.load() || started_.exchange(true)) return;
            if (context->cancel_requested.load()) {
                context->connect_worker_done = true;
                schedulePsConnectCleanup(context, controller);
                return;
            }
            auto* status = status_;
            bool worker = lunar::platform::startNetworkWorker("ps-connect",
                [context, controller, manager, remote, status]() {
                    PsConnectWorkerFinalizer finalizer(context, controller);
                    bool ok = true;
                    std::string error;
                    ps::PsnAuthErrorKind auth_error_kind = ps::PsnAuthErrorKind::None;
                    try {
                        if (remote) {
                            bool token_refreshed = false;
                            ok = manager->psnAuth().ensureValidToken(
                                {}, &token_refreshed,
                                [context]() {
                                    return context->cancel_requested.load();
                                });
                            if (!ok) {
                                error = manager->psnAuth().getAuthError();
                                auth_error_kind = manager->psnAuth().getAuthErrorKind();
                                lunar::persistentEventLog("ps-connect-preflight",
                                    "stage=token-validation outcome=failed route=remote auth_kind=%d detail=%s",
                                    static_cast<int>(auth_error_kind),
                                    error.empty() ? "unspecified" : error.c_str());
                                if (auth_error_kind ==
                                    ps::PsnAuthErrorKind::SessionExpired) {
                                    manager->psnAuth().signOut();
                                    std::remove(lunar::get_psn_token_path());
                                    manager->clearPsnDeviceCache();
                                }
                            } else if (token_refreshed &&
                                       !manager->psnAuth().saveToken(
                                           lunar::get_psn_token_path())) {
                                ok = false;
                                error =
                                    "PSN session refreshed but could not be saved";
                                lunar::persistentEventLog("ps-connect-preflight",
                                    "stage=credential-save outcome=failed route=remote auth_kind=%d",
                                    static_cast<int>(auth_error_kind));
                            } else if (!controller->setPsnCredentials(
                                           manager->getPsnAccessToken(),
                                           manager->getPsnAccountId())) {
                                ok = false;
                                error = "PSN credentials could not be applied";
                                lunar::persistentEventLog("ps-connect-preflight",
                                    "stage=credential-apply outcome=failed route=remote auth_kind=%d",
                                    static_cast<int>(auth_error_kind));
                            } else {
                                controller->setPsnRefreshCallback(
                                    [manager](
                                        std::string& access_token,
                                        std::string& account_id,
                                        std::string& refresh_error,
                                        bool& session_expired,
                                        const std::function<bool()>& cancel) {
                                        if (!manager->psnAuth().refreshToken(
                                                {}, cancel)) {
                                            refresh_error =
                                                manager->psnAuth().getAuthError();
                                            session_expired =
                                                manager->psnAuth().getAuthErrorKind() ==
                                                ps::PsnAuthErrorKind::SessionExpired;
                                            if (session_expired) {
                                                manager->psnAuth().signOut();
                                                std::remove(
                                                    lunar::get_psn_token_path());
                                                manager->clearPsnDeviceCache();
                                            }
                                            return false;
                                        }
                                        if (!manager->psnAuth().saveToken(
                                                lunar::get_psn_token_path())) {
                                            refresh_error =
                                                "PSN session refreshed but could not be saved";
                                            return false;
                                        }
                                        access_token =
                                            manager->getPsnAccessToken();
                                        account_id = manager->getPsnAccountId();
                                        return !access_token.empty() &&
                                            !account_id.empty();
                                    });
                            }
                        }

                        if (ok && !context->cancel_requested.load()) {
                            ok = controller->startStream();
                            if (!ok) {
                                error = controller->lastError();
                                if (remote &&
                                    controller->lastPsnRefreshSessionExpired()) {
                                    auth_error_kind =
                                        ps::PsnAuthErrorKind::SessionExpired;
                                }
                            }

                            // A PS5 that was just woken (or whose cached local
                            // entry is stale) can report ready before Remote
                            // Play starts listening. Retry transient session
                            // refusals for a bounded time instead of treating
                            // the first attempt as fatal.
                            if (ok || isTransientPsSessionError(error)) {
                                static constexpr int kRetryDelaysMs[] = {
                                    3000, 5000, 8000, 13000, 20000,
                                    30000, 45000, 60000, 60000};
                                // A PS5 woken from rest can take minutes before
                                // Remote Play starts listening. Remote PSN
                                // connections get the shorter window.
                                const int kMaxRetries = remote ? 4 : static_cast<int>(
                                    sizeof(kRetryDelaysMs) / sizeof(kRetryDelaysMs[0]));
                                for (int retry = 0;; ++retry) {
                                    bool errored = false;
                                    bool streaming = false;
                                    const auto deadline =
                                        std::chrono::steady_clock::now() +
                                        std::chrono::seconds(12);
                                    while (!psConnectCancelled(context)) {
                                        const auto state = controller->getState();
                                        if (state == app::StreamState::Streaming) {
                                            streaming = true;
                                            break;
                                        }
                                        if (state == app::StreamState::Error ||
                                            state == app::StreamState::Disconnected) {
                                            errored = true;
                                            break;
                                        }
                                        if (std::chrono::steady_clock::now() >= deadline) {
                                            break;
                                        }
                                        std::this_thread::sleep_for(
                                            std::chrono::milliseconds(50));
                                    }
                                    if (streaming) {
                                        ok = true;
                                        break;
                                    }
                                    if (psConnectCancelled(context)) {
                                        ok = false;
                                        break;
                                    }
                                    if (!errored) break; // still connecting: let the UI own it
                                    error = controller->lastError();
                                    if (!isTransientPsSessionError(error) ||
                                        retry >= kMaxRetries) {
                                        ok = false;
                                        break;
                                    }
                                    diagnosticLog("ui-ps-connect",
                                        "retrying transient session error attempt=%d detail=%s",
                                        retry + 1, error.c_str());
                                    lunar::persistentEventLog("ps-connect-retry",
                                        "attempt=%d delay_ms=%d detail=%s",
                                        retry + 1,
                                        kRetryDelaysMs[retry], error.c_str());
                                    const int max_retries = kMaxRetries;
                                    brls::sync([context, status, retry, max_retries]() {
                                        if (!context->alive.load() || !status) return;
                                        status->setText(brls::getStr(
                                            "lunarnx/ps/connect_retrying",
                                            retry + 1, max_retries));
                                    });
                                    const int delay_ms = kRetryDelaysMs[retry];
                                    for (int waited = 0; waited < delay_ms &&
                                         !psConnectCancelled(context); waited += 50) {
                                        std::this_thread::sleep_for(
                                            std::chrono::milliseconds(50));
                                    }
                                    if (psConnectCancelled(context)) {
                                        ok = false;
                                        break;
                                    }
                                    ok = controller->resumeAfterForeground(
                                        [context]() {
                                            return psConnectCancelled(context);
                                        });
                                    if (!ok) {
                                        error = controller->lastError();
                                        if (!isTransientPsSessionError(error)) break;
                                    }
                                }
                            }
                        } else if (context->cancel_requested.load()) {
                            ok = false;
                        }
                    } catch (const std::exception& e) {
                        ok = false;
                        error = std::string("Unexpected connection failure: ") + e.what();
                        lunar::persistentEventLog("ps-connect-preflight",
                            "stage=worker outcome=exception route=%s detail=%s",
                            remote ? "remote" : "lan", e.what());
                        diagnosticLog("ui-ps-connect", "connect exception: %s", e.what());
                    } catch (...) {
                        ok = false;
                        error = "Unexpected connection failure";
                        lunar::persistentEventLog("ps-connect-preflight",
                            "stage=worker outcome=unknown-exception route=%s",
                            remote ? "remote" : "lan");
                        diagnosticLog("ui-ps-connect", "connect unknown exception");
                    }
                    diagnosticLog("ui-ps-connect",
                                  "connect worker done ok=%d cancelled=%d",
                                  ok ? 1 : 0,
                                  context->cancel_requested.load() ? 1 : 0);
                    if (!ok) {
                        brls::sync([context, manager, remote, status, auth_error_kind,
                                    error = std::move(error)]() {
                            if (!context->alive.load() ||
                                context->cancel_requested.load()) return;
                            if (status) status->setText(
                                brls::getStr("lunarnx/ps/connect_failed", error));
                            if (remote &&
                                auth_error_kind == ps::PsnAuthErrorKind::SessionExpired) {
                                brls::Application::pushActivity(
                                    new PsnLoginActivity(manager),
                                    brls::TransitionAnimation::NONE);
                            }
                        });
                    }
                }, 8 * 1024 * 1024);
            context->connect_worker_started = worker;
            if (!worker) {
                context->connect_worker_done = true;
                lunar::persistentEventLog("ps-connect-preflight",
                    "stage=worker-start outcome=failed route=%s",
                    remote ? "remote" : "lan");
                diagnosticLog("ui-ps-connect", "connect worker failed to start");
                if (status_) {
                    status_->setText(brls::getStr("lunarnx/ps/connect_worker_failed"));
                }
            }
        });
    }

private:
    void requestLoginPin(bool incorrect) {
        if (finished_.load()) return;
        auto* input = new brls::InputCell();
        input->init(
            incorrect ? brls::getStr("lunarnx/ps/pin_title_retry") : brls::getStr("lunarnx/ps/pin_title"),
            "",
            [controller = controller_](std::string pin) {
                if (pin.size() == 4) {
                    controller->submitLoginPin(pin);
                    brls::Application::popActivity(brls::TransitionAnimation::NONE);
                }
            },
            brls::getStr("lunarnx/ps/pin_subtitle"),
            brls::getStr("lunarnx/ps/pin_hint"),
            4,
            0);
        brls::Application::pushActivity(
            new brls::Activity(input), brls::TransitionAnimation::NONE);
    }

    void cancel() {
        if (context_->cancel_requested.load()) {
            diagnosticLog("ui-ps-connect", "cancel retry worker_done=%d cleanup=%d",
                          context_->connect_worker_done.load() ? 1 : 0,
                          context_->cancel_cleanup_started.load() ? 1 : 0);
            if (!schedulePsConnectCleanup(context_, controller_) && status_) {
                status_->setText(brls::getStr("lunarnx/ps/connect_cancelling"));
            }
            return;
        }
        if (finished_.exchange(true)) return;
        context_->cancel_requested = true;
        diagnosticLog("ui-ps-connect", "cancel requested worker_done=%d",
                      context_->connect_worker_done.load() ? 1 : 0);
        if (status_) status_->setText(brls::getStr("lunarnx/ps/connect_cancelling"));
        controller_->requestCancel();
        if (!context_->connect_worker_started.load()) {
            context_->cancel_cleanup_started = true;
            controller_->setLaunchCallback({});
            controller_->setLoginPinCallback({});
            brls::Application::popActivity(brls::TransitionAnimation::NONE);
            return;
        }
        if (!schedulePsConnectCleanup(context_, controller_)) {
            diagnosticLog("ui-ps-connect", "cancel cleanup can be retried with B");
        }
    }

    void openStream() {
        if (finished_.exchange(true)) return;
        auto controller = controller_;
        auto open = [controller]() {
            brls::Application::pushActivity(
                new StreamView(controller), brls::TransitionAnimation::NONE);
        };
        if (!brls::Application::popActivity(brls::TransitionAnimation::NONE, open)) open();
    }

    std::shared_ptr<ps::PsStreamController> controller_;
    std::shared_ptr<ps::PsManager> manager_;
    bool remote_ = false;
    std::string console_name_;
    brls::Label* status_ = nullptr;
    std::shared_ptr<PsConnectContext> context_ =
        std::make_shared<PsConnectContext>();
    bool after_wake_ = false;
    std::atomic<bool> started_{false};
    std::atomic<bool> finished_{false};
};

} // namespace

PsActivity::PsActivity() {
    diagnosticLog("ui-ps", "PsActivity constructor begin");
    try {
        ps_manager_ = std::make_shared<ps::PsManager>();
        ps_manager_->loadCredentials();
        ps_manager_->psnAuth().loadToken(lunar::get_psn_token_path());
        psn_cache_loaded_ = ps_manager_->loadPsnDeviceCache();
        diagnosticLog("ui-ps", "initial state loaded stored_session=%s",
                      ps_manager_->hasStoredPsnSession() ? "true" : "false");
    } catch (...) {
        diagnosticLog("ui-ps", "PsManager creation threw exception");
    }
}

PsActivity::~PsActivity() {
    alive_->store(false);
    wake_generation_->fetch_add(1);
    wake_wait_cv_->notify_all();
    stopDiscovery();
}

brls::View* PsActivity::createContentView() {
    const auto& p = uiPalette();
    auto* workspace = new brls::Box(brls::Axis::ROW);
    workspace->setBackgroundColor(nvgRGBA(0, 0, 0, 0));
    workspace->registerAction(brls::getStr("lunarnx/common/back"),
        brls::ControllerButton::BUTTON_B,
        [this](brls::View*) -> bool {
            const auto now = std::chrono::steady_clock::now();
            if (now < back_navigation_ready_at_) return true;
            brls::Application::popActivity(brls::TransitionAnimation::NONE);
            return true;
        });

    auto* sidebar = new brls::Box(brls::Axis::COLUMN);
    sidebar->setWidth(250);
    sidebar->setPadding(18, 16, 18, 16);
    sidebar->setBackgroundColor(p.surface);
    sidebar->setMarginTop(12);
    sidebar->setMarginBottom(12);
    sidebar->setMarginLeft(12);
    sidebar->setMarginRight(10);
    sidebar->setCornerRadius(24);
    sidebar->setBorderThickness(1);
    sidebar->setBorderColor(p.border);
    auto* wordmark = makeBrandWordmark(24);
    wordmark->setHeight(58);
    sidebar->addView(wordmark);

    local_tab_ = makeSidebarButton(brls::getStr("lunarnx/ps/tab_local"), true,
        UiIcon::Console);
    local_tab_->registerClickAction([this](brls::View*) -> bool {
        setConsoleSource(PsConsoleSource::Local);
        return true;
    });
    sidebar->addView(local_tab_);
    remote_tab_ = makeSidebarButton(brls::getStr("lunarnx/ps/tab_remote"), false,
        UiIcon::Cloud);
    remote_tab_->registerClickAction([this](brls::View*) -> bool {
        setConsoleSource(PsConsoleSource::Remote);
        return true;
    });
    sidebar->addView(remote_tab_);

    auto* pair_button = makeSidebarButton(brls::getStr("lunarnx/ps/pair_by_ip"),
        false, UiIcon::Link);
    pair_button->registerClickAction([this](brls::View*) -> bool {
        const ps::PsConsole console;
        auto* dialog = new brls::Dialog(
            brls::getStr("lunarnx/ps/select_console_type"));
        dialog->addButton(brls::getStr("lunarnx/ps/ps4_version_9"),
            [this, console]() {
                pairConsoleWithTarget(console, CHIAKI_TARGET_PS4_9);
            });
        dialog->addButton(brls::getStr("lunarnx/ps/ps4_version_10"),
            [this, console]() {
                pairConsoleWithTarget(console, CHIAKI_TARGET_PS4_10);
            });
        dialog->addButton(brls::getStr("lunarnx/ps/pair_ps5"),
            [this, console]() {
                pairConsoleWithTarget(console, CHIAKI_TARGET_PS5_1);
            });
        dialog->addButton(brls::getStr("lunarnx/common/cancel"), []() {});
        dialog->open();
        return true;
    });
    sidebar->addView(pair_button);

    auto* settings_button = makeSidebarButton(
        brls::getStr("lunarnx/common/playstation_settings"), false,
        UiIcon::Settings);
    settings_button->registerClickAction([](brls::View*) -> bool {
        brls::Application::pushActivity(
            new PsSettingsActivity(loadPsSettings()),
            brls::TransitionAnimation::NONE);
        return true;
    });
    sidebar->addView(settings_button);

    auto* about_button = makeSidebarButton(brls::getStr("lunarnx/common/about"),
        false, UiIcon::Info);
    about_button->registerClickAction([](brls::View*) -> bool {
        brls::Application::pushActivity(
            new AboutActivity(), brls::TransitionAnimation::NONE);
        return true;
    });
    sidebar->addView(about_button);

    auto* account_space = new brls::Box(brls::Axis::COLUMN);
    account_space->setGrow(1.0f);
    account_space->setJustifyContent(brls::JustifyContent::FLEX_END);
    account_space->addView(makeMutedLabel(
        brls::getStr("lunarnx/ps/account_network"), 11));
    account_state_ = makeMutedLabel("", 12);
    account_state_->setSingleLine(true);
    account_space->addView(account_state_);
    account_button_ = makeSidebarButton("", false, UiIcon::Account);
    account_button_->registerClickAction([this](brls::View*) -> bool {
        handleAccountAction();
        return true;
    });
    account_space->addView(account_button_);
    sidebar->addView(account_space);
    workspace->addView(sidebar);

    auto* scroll = new brls::ScrollingFrame();
    scroll->setGrow(1.0f);
    scroll->setBackgroundColor(nvgRGBA(0, 0, 0, 0));
    scroll->setScrollingBehavior(brls::ScrollingBehavior::CENTERED);

    auto* root = new brls::Box(brls::Axis::COLUMN);
    root->setPadding(24, 42, 36, 42);
    root->setBackgroundColor(nvgRGBA(0, 0, 0, 0));

    remote_actions_ = new brls::Box(brls::Axis::COLUMN);
    auto* remote_header = new brls::Box(brls::Axis::ROW);
    remote_header->setHeight(68);
    remote_header->setAlignItems(brls::AlignItems::CENTER);
    auto* remote_labels = new brls::Box(brls::Axis::COLUMN);
    remote_labels->setGrow(1.0f);
    auto* remote_title = new brls::Label();
    remote_title->setText(brls::getStr("lunarnx/ps/tab_remote"));
    remote_title->setFontSize(25);
    remote_title->setTextColor(p.text);
    remote_labels->addView(remote_title);
    remote_labels->addView(makeMutedLabel(brls::getStr("lunarnx/ps/remote_desc"), 13));
    remote_header->addView(remote_labels);
    psn_button_ = new brls::Button();
    stylePrimaryButton(psn_button_);
    psn_button_->setText(brls::getStr("lunarnx/ps/refresh_psn"));
    psn_button_->registerClickAction([this](brls::View*) -> bool {
        diagnosticLog("ui-ps", "Refresh PSN clicked");
        fetchPsnConsoles();
        return true;
    });
    remote_header->addView(psn_button_);
    remote_actions_->addView(remote_header);
    psn_state_ = makeMutedLabel(brls::getStr("lunarnx/ps/psn_not_checked"), 13);
    psn_state_->setMarginBottom(12);
    remote_actions_->addView(psn_state_);
    root->addView(remote_actions_);

    local_actions_ = new brls::Box(brls::Axis::COLUMN);
    auto* local_header = new brls::Box(brls::Axis::ROW);
    local_header->setHeight(68);
    local_header->setAlignItems(brls::AlignItems::CENTER);
    auto* local_labels = new brls::Box(brls::Axis::COLUMN);
    local_labels->setGrow(1.0f);
    auto* local_title = new brls::Label();
    local_title->setText(brls::getStr("lunarnx/ps/tab_local"));
    if (psn_cache_loaded_) {
        psn_state_->setText(brls::getStr("lunarnx/ps/psn_cache_loaded"));
    }
    local_title->setFontSize(25);
    local_title->setTextColor(p.text);
    local_labels->addView(local_title);
    local_labels->addView(makeMutedLabel(brls::getStr("lunarnx/ps/local_desc"), 13));
    local_header->addView(local_labels);
    lan_button_ = new brls::Button();
    stylePrimaryButton(lan_button_);
    lan_button_->setText(brls::getStr("lunarnx/ps/search_lan"));
    lan_button_->registerClickAction([this](brls::View*) -> bool {
        diagnosticLog("ui-ps", "Search LAN clicked");
        startLanDiscovery();
        return true;
    });
    local_header->addView(lan_button_);
    local_actions_->addView(local_header);
    lan_state_ = makeMutedLabel(brls::getStr("lunarnx/ps/lan_not_searched"), 13);
    lan_state_->setMarginBottom(12);
    local_actions_->addView(lan_state_);

    root->addView(local_actions_);

    console_list_ = new brls::Box(brls::Axis::COLUMN);
    console_list_->setMarginBottom(18);
    root->addView(console_list_);


    scroll->setContentView(root);
    workspace->addView(scroll);
    updateAccountUi();
    hosts_ = ps_manager_ ? ps_manager_->getDiscoveredHosts()
                         : std::vector<ps::PsConsole>{};
    appendMockReplayConsole(hosts_);
    updateSourceUi();
    rebuildConsoleList(hosts_);
    return makeAppFrame("PlayStation", workspace);
}

void PsActivity::onPause() {
    // A child activity/dialog saves the current list button as a raw focus
    // pointer. Do not rebuild and delete that button until Borealis restores
    // focus while popping the child.
    console_list_refresh_suspended_ = true;
    console_list_refresh_pending_ = true;
}

void PsActivity::onResume() {
    // A Back press used to close StreamView can remain held for another UI
    // frame. Consume the repeat instead of immediately popping PsActivity and
    // then falling through to the platform page's Exit action.
    back_navigation_ready_at_ = std::chrono::steady_clock::now() +
        std::chrono::milliseconds(750);
    if (!ps_manager_) return;
    ps_manager_->loadCredentials();
    ps_manager_->psnAuth().loadToken(lunar::get_psn_token_path());
    const bool has_session = ps_manager_->hasStoredPsnSession();
    updateAccountUi();
    console_list_refresh_suspended_ = false;
    if (console_list_refresh_pending_) {
        auto alive = alive_;
        brls::sync([this, alive]() {
            // Replacing the connection activity with StreamView briefly
            // resumes this page before immediately pausing it again. Do not
            // let that stale resume task steal global focus from the stream.
            // Keep the refresh pending until this page is genuinely visible.
            if (!alive->load() || console_list_refresh_suspended_) return;
            console_list_refresh_pending_ = false;
            // This runs after popActivity has finished restoring its saved
            // focus. Move to a persistent control before deleting list rows.
            if (lan_button_) brls::Application::giveFocus(lan_button_);
            rebuildConsoleList(ps_manager_->getDiscoveredHosts());
        });
    }

    // Existing sessions may not have an online_id stored yet; fetch it once so
    // the account name shows without requiring a re-login.
    if (has_session && ps_manager_->hasPsnToken() &&
        ps_manager_->psnAuth().getOnlineId().empty() && !identity_fetching_->exchange(true)) {
        auto manager = ps_manager_;
        auto alive = alive_;
        auto identity_fetching = identity_fetching_;
        const bool started = lunar::platform::startNetworkWorker("psn-identity",
            [this, manager, alive, identity_fetching]() {
                const bool refreshed = manager->psnAuth().refreshIdentity(
                    [alive]() { return !alive->load(); });
                if (refreshed) {
                    manager->psnAuth().saveToken(lunar::get_psn_token_path());
                }
                identity_fetching->store(false);
                brls::sync([this, manager, alive]() {
                    if (alive->load()) updateAccountUi();
                });
            });
        if (!started) identity_fetching->store(false);
    }

    if (!resumed_once_) {
        resumed_once_ = true;
        had_psn_session_ = has_session;
    } else {
        if (has_session && !had_psn_session_) fetchPsnConsoles();
        had_psn_session_ = has_session;
    }

    startInitialLanSearch();
}

void PsActivity::onContentAvailable() {
    brls::Activity::onContentAvailable();
    // Borealis calls onResume() only when returning to an existing activity,
    // not when a page is first pushed. Start the initial LAN search here so
    // opening the PlayStation page immediately refreshes console availability.
    startInitialLanSearch();
}

void PsActivity::startInitialLanSearch() {
    if (initial_lan_search_started_) return;
    initial_lan_search_started_ = true;
    auto alive = alive_;
    brls::sync([this, alive]() {
        if (!alive->load()) return;
        if (source_ == PsConsoleSource::Local) startLanDiscovery();
    });
}

void PsActivity::startLanDiscovery() {
    if (!ps_manager_) return;
    stopDiscovery();
    if (lan_state_) lan_state_->setText(brls::getStr("lunarnx/ps/lan_searching"));
    auto alive = alive_;
    const bool started = ps_manager_->startDiscovery([this, alive](const std::vector<ps::PsConsole>& hosts) {
        if (!alive->load()) return;
        if (completePendingWake(hosts)) return;
        rebuildConsoleList(hosts);
        if (lan_state_) {
            size_t local_count = 0;
            for (const auto& host : hosts) local_count += host.local.has_value();
            lan_state_->setText(local_count == 0
                ? brls::getStr("lunarnx/ps/lan_none")
                : (local_count == 1
                    ? brls::getStr("lunarnx/ps/lan_found_one", local_count)
                    : brls::getStr("lunarnx/ps/lan_found_many", local_count)));
        }
    });
    if (!started && lan_state_) {
        lan_state_->setText(brls::getStr("lunarnx/ps/lan_search_failed"));
    }
    rebuildConsoleList(ps_manager_->getDiscoveredHosts());
}

void PsActivity::fetchPsnConsoles() {
    if (!ps_manager_) return;
    diagnosticLog("ui-ps", "fetchPsnConsoles stored_session=%s fetching=%s",
                  ps_manager_->hasStoredPsnSession() ? "true" : "false",
                  psn_fetching_->load() ? "true" : "false");
    if (!ps_manager_->hasStoredPsnSession()) {
        if (psn_state_) psn_state_->setText(brls::getStr("lunarnx/ps/psn_sign_in_hint"));
        return;
    }
    if (psn_fetching_->exchange(true)) return;

    if (psn_state_) psn_state_->setText(brls::getStr("lunarnx/ps/psn_refreshing"));
    auto manager = ps_manager_;
    auto fetching = psn_fetching_;
    auto alive = alive_;
    bool started = lunar::platform::startNetworkWorker("psn-device-list",
        [this, alive, manager, fetching]() {
            bool ok = manager->fetchPsnDevices(
                [this, alive](const std::vector<ps::PsConsole>& hosts) {
                    if (!alive->load()) return;
                    rebuildConsoleList(hosts);
                    updateAccountUi();
                    if (psn_state_) psn_state_->setText(brls::getStr("lunarnx/ps/psn_refresh_done"));
                });
            fetching->store(false);
            if (!ok) {
                std::string error = manager->getPsnDeviceError();
                if (error.empty()) error = manager->psnAuth().getAuthError();
                auto error_kind = manager->psnAuth().getAuthErrorKind();
                brls::sync([this, alive, manager, error_kind,
                            error = std::move(error)]() {
                    if (!alive->load()) return;
                    if (error_kind == ps::PsnAuthErrorKind::SessionExpired) {
                        manager->psnAuth().signOut();
                        std::remove(lunar::get_psn_token_path());
                        manager->clearPsnDeviceCache();
                        if (psn_state_) psn_state_->setText(
                            brls::getStr("lunarnx/ps/psn_session_expired", error));
                        brls::Application::pushActivity(
                            new PsnLoginActivity(manager),
                            brls::TransitionAnimation::NONE);
                    } else {
                        if (psn_state_) psn_state_->setText(
                            brls::getStr("lunarnx/ps/psn_unavailable", error));
                        updateAccountUi();
                    }
                });
            }
        });
    if (!started) {
        fetching->store(false);
        if (psn_state_) psn_state_->setText(brls::getStr("lunarnx/ps/psn_could_not_start"));
    }
}

void PsActivity::stopDiscovery() {
    if (ps_manager_) ps_manager_->stopDiscovery();
}

void PsActivity::setConsoleSource(PsConsoleSource source) {
    if (source_ == source) return;
    source_ = source;
    updateSourceUi();
    rebuildConsoleList(hosts_);
}

void PsActivity::updateSourceUi() {
    const bool local = source_ == PsConsoleSource::Local;
    if (local_tab_) {
        if (local) stylePrimaryButton(local_tab_);
        else styleSecondaryButton(local_tab_);
    }
    if (remote_tab_) {
        if (local) styleSecondaryButton(remote_tab_);
        else stylePrimaryButton(remote_tab_);
    }
    if (local_actions_) local_actions_->setVisibility(
        local ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    if (remote_actions_) remote_actions_->setVisibility(
        local ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
}

void PsActivity::rebuildConsoleList(const std::vector<ps::PsConsole>& hosts) {
    hosts_ = hosts;
    appendMockReplayConsole(hosts_);
    if (console_list_refresh_suspended_) {
        console_list_refresh_pending_ = true;
        return;
    }
    if (!console_list_) return;
    brls::View* header_action = source_ == PsConsoleSource::Local
        ? static_cast<brls::View*>(lan_button_)
        : static_cast<brls::View*>(psn_button_);
    if (console_list_->isChildFocused()) {
        brls::View* fallback = header_action;
        if (!fallback) fallback = local_tab_;
        if (fallback) brls::Application::giveFocus(fallback);
    }
    if (header_action) wireVerticalGridNavigation({{header_action}});
    console_list_->clearViews();

    std::vector<brls::View*> console_actions;

    if (hosts_.empty()) {
        auto* empty = makeUiCard(brls::Axis::COLUMN);
        empty->setHeight(148);
        empty->setMarginBottom(18);
        empty->setJustifyContent(brls::JustifyContent::CENTER);
        empty->setAlignItems(brls::AlignItems::CENTER);
        auto* title = new brls::Label();
        title->setText(source_ == PsConsoleSource::Local
            ? brls::getStr("lunarnx/ps/empty_local")
            : brls::getStr("lunarnx/ps/empty_remote"));
        title->setFontSize(16);
        title->setTextColor(uiPalette().accent);
        title->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        empty->addView(title);
        auto* hint = makeMutedLabel(source_ == PsConsoleSource::Local
            ? brls::getStr("lunarnx/ps/empty_local_hint")
            : brls::getStr("lunarnx/ps/empty_remote_hint"), 13);
        hint->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        empty->addView(hint);
        console_list_->addView(empty);
        return;
    }

    const auto& p = uiPalette();
    size_t visible_count = 0;
    for (const auto& host : hosts_) {
        const bool visible = source_ == PsConsoleSource::Local
            ? host.local.has_value()
            : host.remote.has_value();
        if (!visible) continue;
        visible_count++;
        auto* card = makeUiCard(brls::Axis::ROW);
        card->setHeight(92);
        card->setPadding(8, 16, 8, 16);
        card->setMarginBottom(12);
        card->setAlignItems(brls::AlignItems::CENTER);

        auto* glyph = new ConsoleGlyphView(host.target >= 1000000 ? "PS5" : "PS4",
            (host.local.has_value() && host.local->verified) ||
            (host.remote.has_value() && host.remote->remoteplay_enabled));
        glyph->setWidth(82);
        glyph->setHeight(72);
        card->addView(glyph);

        auto* info = new brls::Box(brls::Axis::COLUMN);
        info->setGrow(1.0f);
        info->setPadding(6, 16, 6, 16);
        auto* name = new brls::Label();
        name->setText(host.nickname.empty() ? brls::getStr("lunarnx/ps/console_default") : host.nickname);
        name->setFontSize(20);
        name->setTextColor(p.text);
        name->setSingleLine(true);
        name->setVerticalAlign(brls::VerticalAlign::CENTER);
        info->addView(name);

        std::string detail = host.target >= 1000000 ? "PS5" : "PS4";
        if (host.credentials.has_value())
            detail += " · " + brls::getStr("lunarnx/ps/detail_paired");
        if (host.local.has_value()) {
            if (!host.local->verified) {
                detail += " · " + brls::getStr("lunarnx/ps/detail_last_known");
            } else {
                detail += host.local->state == ps::PsConsoleState::Standby
                    ? " · " + brls::getStr("lunarnx/ps/detail_rest")
                    : " · " + brls::getStr("lunarnx/ps/detail_ready");
            }
        }
        if (host.remote.has_value()) {
            detail += host.remote->remoteplay_enabled
                ? " · " + brls::getStr("lunarnx/ps/detail_remote")
                : " · " + brls::getStr("lunarnx/ps/detail_remote_disabled");
        }
        auto* meta = makeMutedLabel(detail, 14);
        meta->setHeight(28);
        meta->setVerticalAlign(brls::VerticalAlign::CENTER);
        info->addView(meta);
        card->addView(info);

        const bool paired = host.credentials.has_value();
        const bool local_ready = host.local.has_value() &&
            host.local->verified &&
            host.local->state == ps::PsConsoleState::Ready;
        const bool local_standby = host.local.has_value() &&
            host.local->verified &&
            host.local->state == ps::PsConsoleState::Standby;
        const bool remote_enabled = host.remote.has_value() &&
            host.remote->remoteplay_enabled;

        auto* action = new brls::Button();
        action->setWidth(168);
        if (source_ == PsConsoleSource::Local && !paired) {
            stylePrimaryButton(action);
            action->setText(brls::getStr("lunarnx/ps/btn_pair"));
            action->registerClickAction([this, host](brls::View*) -> bool {
                pairConsole(host);
                return true;
            });
        } else if (source_ == PsConsoleSource::Local && paired && local_standby) {
            stylePrimaryButton(action);
            action->setText(brls::getStr("lunarnx/ps/btn_wake_connect"));
            action->registerClickAction([this, host](brls::View*) -> bool {
                wakeupConsole(host);
                return true;
            });
        } else if (source_ == PsConsoleSource::Local && paired && local_ready) {
            stylePrimaryButton(action);
            action->setText(brls::getStr("lunarnx/ps/btn_connect"));
            action->registerClickAction([this, host](brls::View*) -> bool {
                diagnosticLog("ui-ps", "Local Connect clicked name=%s",
                              host.nickname.c_str());
                connectToConsole(host);
                return true;
            });
        } else if (source_ == PsConsoleSource::Remote && remote_enabled) {
            stylePrimaryButton(action);
            action->setText(brls::getStr("lunarnx/ps/btn_connect"));
            action->registerClickAction([this, host](brls::View*) -> bool {
                diagnosticLog("ui-ps", "Remote Connect clicked name=%s",
                              host.nickname.c_str());
                connectToConsole(host);
                return true;
            });
        } else if (source_ == PsConsoleSource::Remote && host.remote.has_value() &&
                   !host.remote->remoteplay_enabled) {
            styleSecondaryButton(action);
            action->setText(brls::getStr("lunarnx/ps/btn_how_enable"));
            action->registerClickAction([this](brls::View*) -> bool {
                showRemotePlayHelp();
                return true;
            });
        } else {
            styleSecondaryButton(action);
            action->setText(brls::getStr("lunarnx/ps/btn_unavailable"));
            action->registerClickAction([](brls::View*) -> bool { return true; });
        }
        card->addView(action);
        console_list_->addView(card);
        console_actions.push_back(action);
    }

    if (visible_count == 0) {
        auto* empty = makeUiCard(brls::Axis::COLUMN);
        empty->setHeight(148);
        empty->setJustifyContent(brls::JustifyContent::CENTER);
        empty->setAlignItems(brls::AlignItems::CENTER);
        auto* title = new brls::Label();
        title->setText(source_ == PsConsoleSource::Local
            ? brls::getStr("lunarnx/ps/empty_local_none")
            : brls::getStr("lunarnx/ps/empty_remote"));
        title->setFontSize(16);
        title->setTextColor(p.accent);
        title->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        empty->addView(title);
        auto* hint = makeMutedLabel(source_ == PsConsoleSource::Local
            ? brls::getStr("lunarnx/ps/empty_local_hint2")
            : brls::getStr("lunarnx/ps/empty_remote_hint2"), 13);
        hint->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        empty->addView(hint);
        console_list_->addView(empty);
    }

    std::vector<std::vector<brls::View*>> navigation_rows;
    if (header_action) navigation_rows.push_back({header_action});
    for (auto* action : console_actions) navigation_rows.push_back({action});
    wireVerticalGridNavigation(navigation_rows);
}

bool PsActivity::completePendingWake(const std::vector<ps::PsConsole>& hosts) {
    if (pending_wake_mac_.empty()) return false;
    const auto ready = std::find_if(hosts.begin(), hosts.end(),
        [this](const ps::PsConsole& host) {
            return host.server_mac == pending_wake_mac_ && host.local.has_value() &&
                   host.local->verified &&
                   host.local->state == ps::PsConsoleState::Ready;
        });
    if (ready == hosts.end()) return false;

    const ps::PsConsole host = *ready;
    pending_wake_mac_.clear();
    wake_generation_->fetch_add(1);
    wake_wait_cv_->notify_all();
    lunar::persistentEventLog("ps-wakeup",
        "stage=ready-wait outcome=ready platform=%s verified_route=1",
        host.target >= 1000000 ? "ps5" : "ps4");
    diagnosticLog("ui-ps", "wake target ready mac=%s ip=%s",
                  host.server_mac.c_str(), host.local->ip.c_str());
    brls::Application::notify(brls::getStr("lunarnx/ps/wake_ready"));
    rebuildConsoleList(hosts);
    connectToConsole(host, true);
    return true;
}

void PsActivity::pairConsole(const ps::PsConsole& host) {
    if (host.target >= CHIAKI_TARGET_PS5_UNKNOWN) {
        pairConsoleWithTarget(host, CHIAKI_TARGET_PS5_1);
        return;
    }
    auto* dialog = new brls::Dialog(
        brls::getStr("lunarnx/ps/select_ps4_version"));
    dialog->addButton(brls::getStr("lunarnx/ps/ps4_version_10"),
        [this, host]() { pairConsoleWithTarget(host, CHIAKI_TARGET_PS4_10); });
    dialog->addButton(brls::getStr("lunarnx/ps/ps4_version_9"),
        [this, host]() { pairConsoleWithTarget(host, CHIAKI_TARGET_PS4_9); });
    dialog->addButton(brls::getStr("lunarnx/common/cancel"), []() {});
    dialog->open();
}

void PsActivity::pairConsoleWithTarget(const ps::PsConsole& host, int target) {
    // Chiaki registration owns its own UDP search and worker thread. Stop the
    // background discovery service before opening the registration flow to
    // avoid competing searches and preserve a Switch thread slot.
    stopDiscovery();
    std::string addr = host.local.has_value() ? host.local->ip : "";
    const std::string console_key = !host.server_mac.empty()
        ? host.server_mac : addr;
    brls::Application::pushActivity(
        new PsRegistrationActivity(ps_manager_, addr, target,
            host.nickname.empty() ? brls::getStr("lunarnx/ps/console_default") : host.nickname,
            console_key),
        brls::TransitionAnimation::NONE);
}

void PsActivity::wakeupConsole(const ps::PsConsole& host) {
    if (!host.local.has_value() || host.server_mac.empty()) return;
    const auto normalized_mac = ps::normalizeMac(host.server_mac);
    if (!normalized_mac) return;
    const uint64_t generation = wake_generation_->fetch_add(1) + 1;
    wake_wait_cv_->notify_all();
    pending_wake_mac_ = *normalized_mac;
    brls::Application::notify(
        brls::getStr("lunarnx/ps/waking", host.nickname));
    auto alive = alive_;
    auto manager = ps_manager_;
    auto wake_generation = wake_generation_;
    auto wake_wait_cv = wake_wait_cv_;
    auto wake_wait_mutex = wake_wait_mutex_;
    const bool started = lunar::platform::startNetworkWorker("ps-wakeup",
        [this, manager, host, alive, wake_generation, wake_wait_cv,
         wake_wait_mutex, generation]() {
            manager->wakeupHost(host.local->ip, host.server_mac,
                host.target >= 1000000,
                [this, alive, host, wake_generation, wake_wait_cv, generation](
                    bool ok, const std::string& error) {
                    brls::sync([this, alive, host, wake_generation, generation,
                                wake_wait_cv, ok, error]() {
                        if (!alive->load() || wake_generation->load() != generation) return;
                        if (!ok) {
                            pending_wake_mac_.clear();
                            wake_generation->fetch_add(1);
                            wake_wait_cv->notify_all();
                            brls::Application::notify(
                                brls::getStr("lunarnx/ps/wake_failed", error));
                            return;
                        }
                        brls::Application::notify(
                            brls::getStr("lunarnx/ps/wake_waiting"));
                    });
                });
            if (wake_generation->load() != generation) return;
            {
                std::unique_lock<std::mutex> lock(*wake_wait_mutex);
                if (wake_wait_cv->wait_for(
                        lock, std::chrono::seconds(25),
                        [wake_generation, generation]() {
                            return wake_generation->load() != generation;
                        })) {
                    return;
                }
            }
            brls::sync([this, alive, wake_generation, generation]() {
                if (!alive->load() || wake_generation->load() != generation) return;
                pending_wake_mac_.clear();
                wake_generation->fetch_add(1);
                diagnosticLog("ui-ps", "wake target timed out");
                lunar::persistentEventLog("ps-wakeup",
                    "stage=ready-wait outcome=timeout timeout_ms=25000");
                brls::Application::notify(
                    brls::getStr("lunarnx/ps/wake_timeout"));
            });
        });
    if (!started) {
        pending_wake_mac_.clear();
        wake_generation_->fetch_add(1);
        lunar::persistentEventLog("ps-wakeup",
            "stage=worker-start outcome=failed");
        brls::Application::notify(brls::getStr(
            "lunarnx/ps/wake_failed", "Could not start wake worker"));
    }
}

void PsActivity::connectToConsole(const ps::PsConsole& host, bool after_wake) {
    diagnosticLog("ui-ps", "connectToConsole begin source=%s name=%s local=%s remote=%s",
                  source_ == PsConsoleSource::Local ? "local" : "remote",
                  host.nickname.c_str(),
                  host.local.has_value() ? "true" : "false",
                  host.remote.has_value() ? "true" : "false");
    const auto preference = source_ == PsConsoleSource::Local
        ? ps::PsConnectionPreference::LocalOnly
        : ps::PsConnectionPreference::RemoteOnly;
    auto plan = ps::PsConnectionPlanner::makePlan(
        host, ps_manager_->hasStoredPsnSession(), preference);
    if (plan.type == ps::PsConnectionPlanType::None) {
        lunar::persistentEventLog("ps-connect-preflight",
            "stage=planner outcome=failed source=%s has_local=%d has_remote=%d stored_psn=%d detail=%s",
            source_ == PsConsoleSource::Local ? "local" : "remote",
            host.local.has_value() ? 1 : 0, host.remote.has_value() ? 1 : 0,
            ps_manager_->hasStoredPsnSession() ? 1 : 0,
            plan.error.empty() ? "unspecified" : plan.error.c_str());
        diagnosticLog("ui-ps", "connect blocked by planner error=%s",
                      plan.error.c_str());
        brls::Application::notify(plan.error);
        return;
    }
    diagnosticLog("ui-ps", "connection plan resolved type=%d",
                  static_cast<int>(plan.type));
    const bool requested_remote = plan.isRemote();

    // Discovery owns a UDP socket and worker thread. Streaming no longer
    // needs it, and leaving it alive competes with Chiaki session sockets in
    // Applet Mode.
    stopDiscovery();

    const auto settings = loadPsSettings();
    diagnosticLog("ui-ps", "stream profile=%dx%d fps=60 bitrate_kbps=%d codec=%s",
                  settings.width, settings.height, settings.bitrate_kbps,
                  stream::videoCodecName(settings.video_codec));
    auto controller = std::make_shared<ps::PsStreamController>(
        plan, ps_manager_->getPsnAccessToken(), ps_manager_->getPsnAccountId(),
        settings.width, settings.height, 60, settings.bitrate_kbps,
        settings.video_codec);
    controller->setRumbleEnabled(settings.vibration_enabled);
    controller->setRumbleStrengthPercent(settings.rumble_strength_percent);
    diagnosticLog("ui-ps", "pushing PsConnectActivity");
    brls::Application::pushActivity(
        new PsConnectActivity(controller, ps_manager_, requested_remote,
            host.nickname.empty() ? brls::getStr("lunarnx/ps/console_default") : host.nickname,
            after_wake),
        brls::TransitionAnimation::NONE);
    diagnosticLog("ui-ps", "PsConnectActivity push complete");
}

void PsActivity::showRemotePlayHelp() {
    auto* dialog = new brls::Dialog(
        brls::getStr("lunarnx/ps/help_remote_play"));
    dialog->addButton(brls::getStr("lunarnx/common/cancel"), []() {});
    dialog->open();
}

void PsActivity::updateAccountUi() {
    const bool stored = ps_manager_ && ps_manager_->hasStoredPsnSession();
    const bool valid = ps_manager_ && ps_manager_->hasPsnToken();
    std::string online_id = ps_manager_
        ? ps_manager_->psnAuth().getOnlineId() : std::string();
    if (account_state_) {
        account_state_->setText(valid
            ? (online_id.empty()
                ? brls::getStr("lunarnx/ps/signed_in")
                : online_id)
            : stored ? brls::getStr("lunarnx/ps/account_refresh_needed")
                     : brls::getStr("lunarnx/common/not_signed_in"));
    }
    if (account_button_) account_button_->setText(stored
        ? brls::getStr("lunarnx/ps/switch_account")
        : brls::getStr("lunarnx/ps/sign_in"));
    if (psn_state_ && !stored)
        psn_state_->setText(brls::getStr("lunarnx/ps/psn_sign_in_hint"));
}

void PsActivity::handleAccountAction() {
    if (!ps_manager_->hasStoredPsnSession()) {
        signInToPsn();
        return;
    }
    confirmSignOut();
}

void PsActivity::confirmSignOut() {
    auto* dialog = new brls::Dialog(
        brls::getStr("lunarnx/common/sign_out_confirm_message"));
    dialog->addButton(brls::getStr("lunarnx/common/cancel"), []() {});
    dialog->addButton(brls::getStr("lunarnx/common/sign_out"), [this]() {
        ps_manager_->psnAuth().signOut();
        std::remove(lunar::get_psn_token_path());
        ps_manager_->clearPsnDeviceCache();
        had_psn_session_ = false;
        updateAccountUi();
        brls::Application::pushActivity(
            new PsnLoginActivity(ps_manager_),
            brls::TransitionAnimation::NONE);
    });
    dialog->open();
}

void PsActivity::signInToPsn() {
    auto& auth = ps_manager_->psnAuth();
    if (auth.hasValidToken()) {
        updateAccountUi();
        return;
    }
    auth.loadToken(lunar::get_psn_token_path());
    if (auth.hasValidToken()) {
        updateAccountUi();
        return;
    }
    if (auth.hasStoredSession()) {
        if (psn_state_) psn_state_->setText(brls::getStr("lunarnx/ps/psn_restoring"));
        auto manager = ps_manager_;
        auto alive = alive_;
        bool started = lunar::platform::startNetworkWorker("psn-session-refresh",
            [this, manager, alive]() {
                bool token_refreshed = false;
                bool ok = manager->psnAuth().ensureValidToken({}, &token_refreshed);
                if (ok && token_refreshed) {
                    ok = manager->psnAuth().saveToken(lunar::get_psn_token_path());
                }
                std::string error = manager->psnAuth().getAuthError();
                auto error_kind = manager->psnAuth().getAuthErrorKind();
                brls::sync([this, manager, alive, ok, error_kind,
                            error = std::move(error)]() {
                    if (!alive->load()) return;
                    if (ok) {
                        updateAccountUi();
                        fetchPsnConsoles();
                    } else {
                        if (error_kind == ps::PsnAuthErrorKind::SessionExpired) {
                            manager->psnAuth().signOut();
                            std::remove(lunar::get_psn_token_path());
                            manager->clearPsnDeviceCache();
                            if (psn_state_) psn_state_->setText(
                                brls::getStr("lunarnx/ps/psn_session_expired", error));
                            brls::Application::pushActivity(
                                new PsnLoginActivity(manager),
                                brls::TransitionAnimation::NONE);
                        } else {
                            if (psn_state_) psn_state_->setText(
                                brls::getStr("lunarnx/ps/psn_unavailable", error));
                            updateAccountUi();
                        }
                    }
                });
            });
        if (!started && psn_state_) psn_state_->setText(brls::getStr("lunarnx/ps/psn_could_not_restore"));
        return;
    }
    brls::Application::pushActivity(
        new PsnLoginActivity(ps_manager_), brls::TransitionAnimation::NONE);
}

} // namespace lunar::ui
#endif
