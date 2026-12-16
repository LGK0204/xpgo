#pragma once
#ifdef __SWITCH__

#include <borealis.hpp>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace lunar::ui {

class NetworkDiagnosticsActivity : public brls::Activity {
public:
    NetworkDiagnosticsActivity() = default;
    ~NetworkDiagnosticsActivity() override;

    brls::View* createContentView() override;
    void onContentAvailable() override;

private:
    struct StunResult {
        bool ok = false;
        std::string mapped;
    };

    struct Result {
        bool have_ip = false;
        std::string ip;
        std::string gateway;
        std::string dns;
        bool wifi = false;
        bool ethernet = false;
        bool connected = false;
        bool connection_status_known = false;
        bool microsoft_ok = false;
        bool playstation_ok = false;
        std::vector<StunResult> stun;
        bool nat_has_mapping = false;
        bool nat_stable = false;
    };

    static Result collectDiagnostics();
    void startDiagnostics();
    void setBusy(bool busy);
    void applyResult(const Result& result);

    std::shared_ptr<std::atomic<bool>> alive_ =
        std::make_shared<std::atomic<bool>>(true);
    std::atomic<bool> busy_{false};
    bool started_ = false;

    brls::Label* status_ = nullptr;
    brls::Label* local_connection_ = nullptr;
    brls::Label* local_ip_ = nullptr;
    brls::Label* local_gateway_ = nullptr;
    brls::Label* local_dns_ = nullptr;
    brls::Label* probe_microsoft_ = nullptr;
    brls::Label* probe_playstation_ = nullptr;
    brls::Label* nat_values_[3] = {nullptr, nullptr, nullptr};
    brls::Label* nat_summary_ = nullptr;
    brls::Button* refresh_ = nullptr;
};

} // namespace lunar::ui
#endif
