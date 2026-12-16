#ifdef __SWITCH__
#include "network_diagnostics_activity.h"

#include "ui_style.h"
#include "../diagnostics.h"
#include "../platform/network_worker.h"

#include <switch.h>

#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>

extern "C" {
#include "stun.h"
}

namespace lunar::ui {
namespace {

constexpr int kStunTimeoutMs = 2500;
constexpr int kTcpTimeoutMs = 4000;

struct StunEndpoint {
    const char* host;
    uint16_t port;
};

const StunEndpoint kStunEndpoints[] = {
    {"worldaz.relay.teams.microsoft.com", 3478},
    {"stun.douyucdn.cn", 18000},
    {"stun.l.google.com", 19302},
};

std::string formatIpv4(u32 address) {
    if (address == 0) return {};
    struct in_addr addr {};
    addr.s_addr = address;
    char buffer[INET_ADDRSTRLEN] = {};
    if (!inet_ntop(AF_INET, &addr, buffer, sizeof(buffer))) return {};
    return buffer;
}

bool tcpProbe(const char* host, uint16_t port) {
    char service[8] = {};
    std::snprintf(service, sizeof(service), "%u", static_cast<unsigned>(port));

    struct addrinfo hints {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo* resolved = nullptr;
    if (getaddrinfo(host, service, &hints, &resolved) != 0 || !resolved) {
        return false;
    }

    bool reachable = false;
    for (auto* entry = resolved; entry && !reachable; entry = entry->ai_next) {
        const int fd = socket(entry->ai_family, entry->ai_socktype,
                              entry->ai_protocol);
        if (fd < 0) continue;

        const int flags = fcntl(fd, F_GETFL, 0);
        if (flags >= 0) {
            fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        }
        const int rc = connect(fd, entry->ai_addr, entry->ai_addrlen);
        if (rc == 0) {
            reachable = true;
        } else if (errno == EINPROGRESS || errno == EWOULDBLOCK ||
                   errno == EAGAIN) {
            struct pollfd pfd {};
            pfd.fd = fd;
            pfd.events = POLLOUT;
            if (poll(&pfd, 1, kTcpTimeoutMs) > 0 &&
                (pfd.revents & POLLOUT)) {
                int socket_error = 0;
                socklen_t error_length = sizeof(socket_error);
                if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &socket_error,
                               &error_length) == 0 &&
                    socket_error == 0) {
                    reachable = true;
                }
            }
        }
        close(fd);
    }

    freeaddrinfo(resolved);
    return reachable;
}

bool stunProbe(const char* host, uint16_t port, std::string& mapped) {
    char service[8] = {};
    std::snprintf(service, sizeof(service), "%u", static_cast<unsigned>(port));

    struct addrinfo hints {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    struct addrinfo* resolved = nullptr;
    if (getaddrinfo(host, service, &hints, &resolved) != 0 || !resolved) {
        return false;
    }

    bool ok = false;
    const int fd = socket(resolved->ai_family, resolved->ai_socktype,
                          resolved->ai_protocol);
    if (fd >= 0 &&
        connect(fd, resolved->ai_addr, resolved->ai_addrlen) == 0) {
        StunMessage request {};
        std::memset(&request, 0, sizeof(request));
        stun_msg_create(&request,
                        STUN_CLASS_REQUEST | STUN_METHOD_BINDING);

        const ssize_t sent = send(fd, request.buf, request.size, 0);
        if (sent == static_cast<ssize_t>(request.size)) {
            struct pollfd pfd {};
            pfd.fd = fd;
            pfd.events = POLLIN;
            if (poll(&pfd, 1, kStunTimeoutMs) > 0 &&
                (pfd.revents & POLLIN)) {
                uint8_t receive_buffer[STUN_ATTR_BUF_SIZE] = {};
                const ssize_t received = recv(fd, receive_buffer,
                                              sizeof(receive_buffer), 0);
                if (received > 0) {
                    StunMessage response {};
                    std::memset(&response, 0, sizeof(response));
                    const size_t copy_size = std::min(
                        static_cast<size_t>(received),
                        sizeof(response.buf));
                    std::memcpy(response.buf, receive_buffer, copy_size);
                    response.size = copy_size;
                    stun_parse_msg_buf(&response);

                    const auto* request_header =
                        reinterpret_cast<const StunHeader*>(request.buf);
                    const auto* response_header =
                        reinterpret_cast<const StunHeader*>(response.buf);
                    if (response.stunclass == STUN_CLASS_RESPONSE &&
                        response.stunmethod == STUN_METHOD_BINDING &&
                        response.mapped_addr.family == AF_INET &&
                        std::memcmp(request_header->transaction_id,
                                    response_header->transaction_id,
                                    sizeof(request_header->transaction_id)) == 0) {
                        char address[INET_ADDRSTRLEN] = {};
                        if (inet_ntop(AF_INET,
                                      &response.mapped_addr.sin.sin_addr,
                                      address, sizeof(address)) != nullptr) {
                            char port_text[8] = {};
                            std::snprintf(port_text, sizeof(port_text), "%u",
                                          static_cast<unsigned>(
                                              response.mapped_addr.port));
                            mapped = std::string(address) + ":" + port_text;
                            ok = true;
                        }
                    }
                }
            }
        }
        close(fd);
    }
    freeaddrinfo(resolved);
    return ok;
}

brls::Label* addValueRow(brls::Box* card, const std::string& label_text,
                         bool last) {
    const auto& p = uiPalette();
    auto* row = new brls::Box(brls::Axis::ROW);
    row->setHeight(52);
    row->setAlignItems(brls::AlignItems::CENTER);
    row->setPadding(0, 12, 0, 12);
    row->setFocusable(true);
    row->setCornerRadius(14);
    row->setHighlightCornerRadius(14);
    row->setHideHighlightBorder(true);

    auto* name = new brls::Label();
    name->setText(label_text);
    name->setFontSize(15);
    name->setTextColor(p.text);
    name->setWidth(280);
    row->addView(name);

    auto* value = new brls::Label();
    value->setText(brls::getStr("lunarnx/network/waiting"));
    value->setFontSize(14);
    value->setTextColor(p.text_muted);
    value->setGrow(1.0f);
    value->setHorizontalAlign(brls::HorizontalAlign::RIGHT);
    value->setSingleLine(true);
    row->addView(value);
    card->addView(row);

    if (!last) {
        auto* divider = new brls::Box();
        divider->setHeight(1);
        divider->setMarginLeft(12);
        divider->setMarginRight(12);
        divider->setBackgroundColor(p.border);
        card->addView(divider);
    }
    return value;
}

} // namespace

NetworkDiagnosticsActivity::~NetworkDiagnosticsActivity() {
    if (alive_) alive_->store(false);
}

brls::View* NetworkDiagnosticsActivity::createContentView() {
    const auto& p = uiPalette();

    auto* scroll = new brls::ScrollingFrame();
    scroll->setGrow(1.0f);
    scroll->setBackgroundColor(nvgRGBA(0, 0, 0, 0));
    scroll->setScrollingBehavior(brls::ScrollingBehavior::CENTERED);

    auto* root = new brls::Box(brls::Axis::COLUMN);
    root->setPadding(18, 52, 32, 52);
    root->setBackgroundColor(nvgRGBA(0, 0, 0, 0));
    root->registerAction(brls::getStr("lunarnx/network/refresh"),
        brls::ControllerButton::BUTTON_X,
        [this](brls::View*) -> bool {
            startDiagnostics();
            return true;
        });

    auto* heading = new brls::Box(brls::Axis::ROW);
    heading->setHeight(58);
    heading->setAlignItems(brls::AlignItems::CENTER);
    status_ = makeMutedLabel(brls::getStr("lunarnx/network/status_running"), 13);
    status_->setGrow(1.0f);
    status_->setSingleLine(true);
    heading->addView(status_);

    refresh_ = new brls::Button();
    refresh_->setText(brls::getStr("lunarnx/network/refresh"));
    styleSecondaryButton(refresh_);
    refresh_->setWidth(168);
    refresh_->setHeight(42);
    refresh_->setCornerRadius(21);
    refresh_->registerClickAction([this](brls::View*) -> bool {
        startDiagnostics();
        return true;
    });
    heading->addView(refresh_);
    root->addView(heading);

    root->addView(makeSectionHeader(
        brls::getStr("lunarnx/network/local_section"),
        brls::getStr("lunarnx/network/local_detail")));
    auto* local_card = makeUiCard();
    local_card->setPadding(4, 8, 4, 8);
    local_connection_ = addValueRow(local_card,
        brls::getStr("lunarnx/network/connection"), false);
    local_ip_ = addValueRow(local_card,
        brls::getStr("lunarnx/network/local_ip"), false);
    local_gateway_ = addValueRow(local_card,
        brls::getStr("lunarnx/network/gateway"), false);
    local_dns_ = addValueRow(local_card,
        brls::getStr("lunarnx/network/dns"), true);
    root->addView(local_card);

    root->addView(makeSectionHeader(
        brls::getStr("lunarnx/network/probe_section"),
        brls::getStr("lunarnx/network/probe_detail")));
    auto* probe_card = makeUiCard();
    probe_card->setPadding(4, 8, 4, 8);
    probe_microsoft_ = addValueRow(probe_card,
        brls::getStr("lunarnx/network/probe_microsoft"), false);
    probe_playstation_ = addValueRow(probe_card,
        brls::getStr("lunarnx/network/probe_playstation"), true);
    root->addView(probe_card);

    root->addView(makeSectionHeader(
        brls::getStr("lunarnx/network/nat_section"),
        brls::getStr("lunarnx/network/nat_detail")));
    auto* nat_card = makeUiCard();
    nat_card->setPadding(4, 8, 4, 8);
    nat_values_[0] = addValueRow(nat_card,
        brls::getStr("lunarnx/network/nat_server_microsoft"), false);
    nat_values_[1] = addValueRow(nat_card,
        brls::getStr("lunarnx/network/nat_server_douyu"), false);
    nat_values_[2] = addValueRow(nat_card,
        brls::getStr("lunarnx/network/nat_server_google"), false);
    nat_summary_ = addValueRow(nat_card,
        brls::getStr("lunarnx/network/nat_summary"), true);
    root->addView(nat_card);

    auto* note = makeMutedLabel(brls::getStr("lunarnx/network/nat_note"), 12);
    note->setMarginTop(18);
    note->setIsWrapping(true);
    note->setHeight(80);
    root->addView(note);

    scroll->setContentView(root);
    return makeAppFrame(brls::getStr("lunarnx/network/title"), scroll);
}

void NetworkDiagnosticsActivity::onContentAvailable() {
    if (started_) return;
    started_ = true;
    startDiagnostics();
}

void NetworkDiagnosticsActivity::setBusy(bool busy) {
    busy_.store(busy);
    if (refresh_) {
        refresh_->setState(busy ? brls::ButtonState::DISABLED
                                 : brls::ButtonState::ENABLED);
    }
}

void NetworkDiagnosticsActivity::startDiagnostics() {
    if (busy_.exchange(true)) return;
    if (refresh_) refresh_->setState(brls::ButtonState::DISABLED);
    if (status_) status_->setText(brls::getStr("lunarnx/network/status_running"));

    auto reset_value = [](brls::Label* label) {
        if (label) label->setText(brls::getStr("lunarnx/network/waiting"));
    };
    reset_value(local_connection_);
    reset_value(local_ip_);
    reset_value(local_gateway_);
    reset_value(local_dns_);
    reset_value(probe_microsoft_);
    reset_value(probe_playstation_);
    for (auto* label : nat_values_) reset_value(label);
    reset_value(nat_summary_);

    auto alive = alive_;
    if (!platform::startNetworkWorker("netdiag", [this, alive]() {
            Result result = collectDiagnostics();
            brls::sync([this, alive, result = std::move(result)]() mutable {
                if (!alive->load()) return;
                applyResult(result);
            });
        })) {
        setBusy(false);
        if (status_) {
            status_->setText(brls::getStr("lunarnx/network/status_worker_failed"));
        }
    }
}

void NetworkDiagnosticsActivity::applyResult(const Result& result) {
    const auto& p = uiPalette();
    if (status_) status_->setText(brls::getStr("lunarnx/network/status_done"));

    if (local_connection_) {
        std::string connection;
        if (result.wifi) {
            connection = brls::getStr("lunarnx/network/connection_wifi");
        } else if (result.ethernet) {
            connection = brls::getStr("lunarnx/network/connection_ethernet");
        } else {
            connection = brls::getStr("lunarnx/network/connection_unknown");
        }
        if (result.connection_status_known) {
            connection += "  ·  ";
            connection += brls::getStr(result.connected
                ? "lunarnx/network/status_connected"
                : "lunarnx/network/status_disconnected");
        }
        local_connection_->setText(connection);
        local_connection_->setTextColor(result.connected ? p.text : p.text_muted);
    }
    if (local_ip_) {
        local_ip_->setText(result.ip.empty()
            ? brls::getStr("lunarnx/network/waiting") : result.ip);
    }
    if (local_gateway_) {
        local_gateway_->setText(result.gateway.empty()
            ? brls::getStr("lunarnx/network/waiting") : result.gateway);
    }
    if (local_dns_) {
        local_dns_->setText(result.dns.empty()
            ? brls::getStr("lunarnx/network/waiting") : result.dns);
    }

    if (probe_microsoft_) {
        probe_microsoft_->setText(brls::getStr(result.microsoft_ok
            ? "lunarnx/network/probe_ok" : "lunarnx/network/probe_fail"));
        probe_microsoft_->setTextColor(result.microsoft_ok
            ? p.success : p.error);
    }
    if (probe_playstation_) {
        probe_playstation_->setText(brls::getStr(result.playstation_ok
            ? "lunarnx/network/probe_ok" : "lunarnx/network/probe_fail"));
        probe_playstation_->setTextColor(result.playstation_ok
            ? p.success : p.error);
    }

    for (size_t i = 0; i < 3; ++i) {
        if (!nat_values_[i]) continue;
        if (i < result.stun.size() && result.stun[i].ok) {
            nat_values_[i]->setText(result.stun[i].mapped);
            nat_values_[i]->setTextColor(p.text);
        } else {
            nat_values_[i]->setText(
                brls::getStr("lunarnx/network/nat_fail"));
            nat_values_[i]->setTextColor(p.text_muted);
        }
    }

    if (nat_summary_) {
        size_t successes = 0;
        for (const auto& entry : result.stun) {
            if (entry.ok) ++successes;
        }
        if (successes < 2) {
            nat_summary_->setText(
                brls::getStr("lunarnx/network/nat_insufficient"));
            nat_summary_->setTextColor(p.text_muted);
        } else if (result.nat_stable) {
            nat_summary_->setText(brls::getStr("lunarnx/network/nat_stable"));
            nat_summary_->setTextColor(p.success);
        } else {
            nat_summary_->setText(brls::getStr("lunarnx/network/nat_unstable"));
            nat_summary_->setTextColor(p.warning);
        }
    }

    setBusy(false);
}

NetworkDiagnosticsActivity::Result NetworkDiagnosticsActivity::collectDiagnostics() {
    Result result;

    u32 current = 0;
    u32 subnet = 0;
    u32 gateway = 0;
    u32 dns_primary = 0;
    u32 dns_secondary = 0;
    if (R_SUCCEEDED(nifmGetCurrentIpConfigInfo(
            &current, &subnet, &gateway, &dns_primary, &dns_secondary))) {
        result.have_ip = current != 0;
        result.ip = formatIpv4(current);
        result.gateway = formatIpv4(gateway);
        result.dns = formatIpv4(dns_primary);
        const std::string secondary = formatIpv4(dns_secondary);
        if (!secondary.empty()) {
            if (!result.dns.empty()) result.dns += ", ";
            result.dns += secondary;
        }
    }

    NifmInternetConnectionType connection_type {};
    u32 wifi_strength = 0;
    NifmInternetConnectionStatus connection_status {};
    if (R_SUCCEEDED(nifmGetInternetConnectionStatus(
            &connection_type, &wifi_strength, &connection_status))) {
        result.connection_status_known = true;
        result.wifi = connection_type == NifmInternetConnectionType_WiFi;
        result.ethernet = connection_type ==
            NifmInternetConnectionType_Ethernet;
        result.connected = connection_status ==
            NifmInternetConnectionStatus_Connected;
    }

    result.microsoft_ok = tcpProbe("login.microsoftonline.com", 443);
    result.playstation_ok = tcpProbe("www.playstation.com", 443);

    for (const auto& endpoint : kStunEndpoints) {
        StunResult stun;
        stun.ok = stunProbe(endpoint.host, endpoint.port, stun.mapped);
        if (stun.ok) result.nat_has_mapping = true;
        result.stun.push_back(std::move(stun));
    }

    size_t success_count = 0;
    std::string first_mapping;
    bool consistent = true;
    for (const auto& entry : result.stun) {
        if (!entry.ok) continue;
        ++success_count;
        if (first_mapping.empty()) {
            first_mapping = entry.mapped;
        } else if (entry.mapped != first_mapping) {
            consistent = false;
        }
    }
    result.nat_stable = success_count >= 2 && consistent;

    lunar::diagnosticLog(
        "netdiag",
        "done local=%d microsoft=%d playstation=%d stun=%zu stable=%d",
        result.have_ip ? 1 : 0,
        result.microsoft_ok ? 1 : 0,
        result.playstation_ok ? 1 : 0,
        success_count,
        result.nat_stable ? 1 : 0);
    return result;
}

} // namespace lunar::ui
#endif
