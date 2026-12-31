// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace bswm::hal {

enum class RadioTech : uint8_t { None, GSM, UMTS, LTE, NR_5G };
const char* tech_name(RadioTech tech);

struct SignalStatus {
    bool modem_present{false};
    bool sim_present{false};
    bool registered{false};
    bool wwan_enabled{false};
    uint8_t bars{0}; // 0 to 4
    RadioTech tech{RadioTech::None};
    std::string carrier_name{"No service"};

    bool wifi_available{false};
    bool wifi_enabled{false};
    bool wifi_connected{false};
    std::string wifi_ssid;

    bool bluetooth_available{false};
    bool bluetooth_enabled{false};

    bool simulated{false};
};

enum class CallState : uint8_t { Dialing, Ringing, Active, Held, Ended };
struct CallInfo {
    std::string id;
    std::string number;
    bool incoming{false};
    CallState state{CallState::Dialing};
};

struct ReceivedSms { std::string id; std::string number; std::string text; std::string timestamp; };

struct Result { bool ok{false}; std::string error; };

// Every call may block. RadioService keeps them off the UI thread.
class TelephonyHAL {
public:
    virtual ~TelephonyHAL() = default;
    [[nodiscard]] virtual SignalStatus query_signal() = 0;
    [[nodiscard]] virtual std::vector<CallInfo> calls() = 0;
    virtual Result dial(const std::string& number) = 0;
    virtual Result accept(const std::string& call_id) = 0;
    virtual Result hang_up(const std::string& call_id) = 0;
    virtual Result send_dtmf(const std::string& call_id, char digit) = 0;

    virtual Result send_sms(const std::string& recipient, const std::string& body) = 0;
    [[nodiscard]] virtual std::vector<ReceivedSms> received_sms() = 0;
    virtual Result delete_sms(const std::string& id) = 0;

    virtual Result set_wifi_enabled(bool enabled) = 0;
    virtual Result set_wwan_enabled(bool enabled) = 0;
    virtual Result set_bluetooth_enabled(bool enabled) = 0;
};

// ModemManager, NetworkManager and BlueZ over the system D-Bus.
// Returns a HAL that reports no hardware where the build has no D-Bus.
std::unique_ptr<TelephonyHAL> make_system_hal();

// A pretend radio for development. It says it is simulated everywhere it shows.
class SimulatedTelephonyHAL final : public TelephonyHAL {
public:
    SignalStatus query_signal() override;
    std::vector<CallInfo> calls() override;
    Result dial(const std::string& number) override;
    Result accept(const std::string& call_id) override;
    Result hang_up(const std::string& call_id) override;
    Result send_dtmf(const std::string&, char) override { return {true, ""}; }
    Result send_sms(const std::string& recipient, const std::string& body) override;
    std::vector<ReceivedSms> received_sms() override;
    Result delete_sms(const std::string& id) override;
    Result set_wifi_enabled(bool enabled) override;
    Result set_wwan_enabled(bool enabled) override;
    Result set_bluetooth_enabled(bool enabled) override;

    void ring(const std::string& number); // starts an incoming call

private:
    std::mutex m_;
    bool wifi_{true}, wwan_{true}, bt_{true};
    int next_{1};
    std::vector<CallInfo> calls_;
    std::vector<double> started_;
    std::vector<ReceivedSms> inbox_;
};

} // namespace bswm::hal
