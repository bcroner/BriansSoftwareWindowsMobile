// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

#include "hal/telephony_hal.hpp"
#include "core/text.hpp"

#if defined(BSWM_HAVE_SDBUS)

#include <cstring>
#include <systemd/sd-bus.h>

namespace bswm::hal {

namespace {

constexpr const char* MM = "org.freedesktop.ModemManager1";
constexpr const char* MM_PATH = "/org/freedesktop/ModemManager1";
constexpr const char* MODEM = "org.freedesktop.ModemManager1.Modem";
constexpr const char* MODEM_3GPP = "org.freedesktop.ModemManager1.Modem.Modem3gpp";
constexpr const char* VOICE = "org.freedesktop.ModemManager1.Modem.Voice";
constexpr const char* MESSAGING = "org.freedesktop.ModemManager1.Modem.Messaging";
constexpr const char* CALL = "org.freedesktop.ModemManager1.Call";
constexpr const char* SMS = "org.freedesktop.ModemManager1.Sms";
constexpr const char* NM = "org.freedesktop.NetworkManager";
constexpr const char* NM_PATH = "/org/freedesktop/NetworkManager";
constexpr const char* BLUEZ = "org.bluez";
constexpr const char* ADAPTER = "org.bluez.Adapter1";

struct Error {
    sd_bus_error e = SD_BUS_ERROR_NULL;
    ~Error() { sd_bus_error_free(&e); }
};
struct Message {
    sd_bus_message* m{nullptr};
    ~Message() { sd_bus_message_unref(m); }
};

class LinuxDbusTelephonyHAL final : public TelephonyHAL {
public:
    ~LinuxDbusTelephonyHAL() override { sd_bus_flush_close_unref(bus_); }

    SignalStatus query_signal() override {
        SignalStatus s;
        if (!connect()) return s;
        modem_ = find_object(MM, MM_PATH, MODEM);
        if (!modem_.empty()) {
            s.modem_present = true;
            std::string sim = str(MM, modem_, MODEM, "Sim", 'o');
            s.sim_present = !sim.empty() && sim != "/";
            int32_t state = 0;
            get(MM, modem_, MODEM, "State", 'i', &state);
            // MMModemState: 6 enabled, 8 registered, 11 connected.
            s.wwan_enabled = state >= 6;
            s.registered = state >= 8;
            uint32_t tech = 0;
            get(MM, modem_, MODEM, "AccessTechnologies", 'u', &tech);
            s.tech = tech & (1u << 15) ? RadioTech::NR_5G : tech & (1u << 14) ? RadioTech::LTE : tech & 0x3E0u ? RadioTech::UMTS : tech & 0x1Eu ? RadioTech::GSM : RadioTech::None;
            if (s.registered) {
                s.bars = (uint8_t)((signal_percent() + 24) / 25);
                std::string op = str(MM, modem_, MODEM_3GPP, "OperatorName", 's');
                s.carrier_name = op.empty() ? "Connected" : core::sanitize_utf8(op);
            } else s.carrier_name = !s.sim_present ? "No SIM" : state >= 6 ? "Searching" : "Cellular off";
        }
        int wireless = 0, hw = 0;
        if (get(NM, NM_PATH, NM, "WirelessEnabled", 'b', &wireless)) {
            s.wifi_available = get(NM, NM_PATH, NM, "WirelessHardwareEnabled", 'b', &hw) && hw;
            s.wifi_enabled = wireless;
            std::string active = str(NM, NM_PATH, NM, "PrimaryConnection", 'o');
            if (!active.empty() && active != "/") {
                const char* iface = "org.freedesktop.NetworkManager.Connection.Active";
                if (str(NM, active, iface, "Type", 's') == "802-11-wireless") {
                    s.wifi_connected = true;
                    s.wifi_ssid = core::sanitize_utf8(str(NM, active, iface, "Id", 's'));
                }
            }
        }
        std::string adapter = find_object(BLUEZ, "/", ADAPTER);
        if (!adapter.empty()) {
            int on = 0;
            s.bluetooth_available = get(BLUEZ, adapter, ADAPTER, "Powered", 'b', &on);
            s.bluetooth_enabled = on;
        }
        return s;
    }

    std::vector<CallInfo> calls() override {
        std::vector<CallInfo> out;
        if (!connect() || !need_modem()) return out;
        for (const auto& path : list(VOICE, "ListCalls")) {
            CallInfo c;
            c.id = path;
            c.number = str(MM, path, CALL, "Number", 's');
            int32_t state = 0, direction = 0;
            if (!get(MM, path, CALL, "State", 'i', &state)) continue;
            get(MM, path, CALL, "Direction", 'i', &direction);
            c.incoming = direction == 1;
            // MMCallState: 1 dialing, 2 ringing out, 3 ringing in, 4 active, 5 held, 6 waiting, 7 terminated.
            if (state == 0) continue; // created but not started yet
            c.state = state == 7 ? CallState::Ended : state == 4 ? CallState::Active : state == 5 ? CallState::Held : state == 1 ? CallState::Dialing : CallState::Ringing;
            if (c.state == CallState::Ended) call(modem_, VOICE, "DeleteCall", "o", path.c_str());
            out.push_back(std::move(c));
        }
        return out;
    }

    Result dial(const std::string& number) override {
        std::string n = core::normalize_phone_number(number);
        if (n.empty()) return {false, "That is not a phone number"};
        if (Result r = ready(); !r.ok) return r;
        std::string path;
        Result r = create(VOICE, "CreateCall", {{"number", n}}, path);
        if (!r.ok) return r;
        r = call(path, CALL, "Start", "");
        if (!r.ok) call(modem_, VOICE, "DeleteCall", "o", path.c_str());
        return r;
    }
    Result accept(const std::string& id) override { return connect() ? call(id, CALL, "Accept", "") : no_bus(); }
    Result hang_up(const std::string& id) override { return connect() ? call(id, CALL, "Hangup", "") : no_bus(); }
    Result send_dtmf(const std::string& id, char digit) override {
        char s[2] = {digit, 0};
        return connect() ? call(id, CALL, "SendDtmf", "s", s) : no_bus();
    }

    Result send_sms(const std::string& to, const std::string& body) override {
        std::string n = core::normalize_phone_number(to);
        if (n.empty()) return {false, "That is not a phone number"};
        if (Result r = ready(); !r.ok) return r;
        std::string path;
        Result r = create(MESSAGING, "Create", {{"number", n}, {"text", core::sanitize_utf8(body)}}, path);
        if (!r.ok) return r;
        r = call(path, SMS, "Send", "");
        call(modem_, MESSAGING, "Delete", "o", path.c_str()); // the shell keeps its own copy
        return r;
    }
    std::vector<ReceivedSms> received_sms() override {
        std::vector<ReceivedSms> out;
        if (!connect() || !need_modem()) return out;
        for (const auto& path : list(MESSAGING, "List")) {
            uint32_t state = 0;
            if (!get(MM, path, SMS, "State", 'u', &state) || state != 3) continue; // 3 = fully received
            out.push_back({path, core::sanitize_utf8(str(MM, path, SMS, "Number", 's')), core::sanitize_utf8(str(MM, path, SMS, "Text", 's')), str(MM, path, SMS, "Timestamp", 's')});
        }
        return out;
    }
    Result delete_sms(const std::string& id) override {
        if (!connect() || !need_modem()) return no_modem();
        return call(modem_, MESSAGING, "Delete", "o", id.c_str());
    }

    Result set_wifi_enabled(bool e) override { return set_bool(NM, NM_PATH, NM, "WirelessEnabled", e); }
    Result set_wwan_enabled(bool e) override {
        if (!connect()) return no_bus();
        if (!need_modem()) return no_modem();
        // NetworkManager would switch the modem back on, so it is told first. It may not be running.
        set_bool(NM, NM_PATH, NM, "WwanEnabled", e);
        return call(modem_, MODEM, "Enable", "b", (int)e);
    }
    Result set_bluetooth_enabled(bool e) override {
        if (!connect()) return no_bus();
        std::string a = find_object(BLUEZ, "/", ADAPTER);
        return a.empty() ? Result{false, "No Bluetooth adapter"} : set_bool(BLUEZ, a, ADAPTER, "Powered", e);
    }

private:
    static Result no_bus() { return {false, "The system bus is not available"}; }
    static Result no_modem() { return {false, "No modem found"}; }

    bool connect() {
        if (bus_ && sd_bus_is_open(bus_) > 0) { while (sd_bus_process(bus_, nullptr) > 0) {} return bus_ && sd_bus_is_open(bus_) > 0; }
        bus_ = sd_bus_flush_close_unref(bus_);
        if (sd_bus_open_system(&bus_) < 0) { bus_ = nullptr; return false; }
        sd_bus_set_method_call_timeout(bus_, 45 * 1000000ull); // a text can take this long in poor coverage
        return true;
    }
    bool need_modem() { if (modem_.empty()) modem_ = find_object(MM, MM_PATH, MODEM); return !modem_.empty(); }
    // The modem's own answer decides whether a call or text can go out, so an
    // emergency number is never refused here for want of registration.
    Result ready() { return !connect() ? no_bus() : !need_modem() ? no_modem() : Result{true, ""}; }

    bool get(const char* svc, const std::string& path, const char* iface, const char* name, char type, void* out) {
        Error e;
        return sd_bus_get_property_trivial(bus_, svc, path.c_str(), iface, name, &e.e, type, out) >= 0;
    }
    std::string str(const char* svc, const std::string& path, const char* iface, const char* name, char type) {
        Error e;
        Message m;
        const char sig[2] = {type, 0};
        const char* v = nullptr;
        if (sd_bus_get_property(bus_, svc, path.c_str(), iface, name, &e.e, &m.m, sig) < 0 || sd_bus_message_read_basic(m.m, type, &v) < 0) return "";
        return v ? v : "";
    }
    unsigned signal_percent() {
        Error e;
        Message m;
        unsigned pct = 0;
        int recent = 0;
        if (sd_bus_get_property(bus_, MM, modem_.c_str(), MODEM, "SignalQuality", &e.e, &m.m, "(ub)") < 0) return 0;
        if (sd_bus_message_read(m.m, "(ub)", &pct, &recent) < 0) return 0;
        return pct > 100 ? 100 : pct;
    }
    std::string find_object(const char* svc, const char* root, const char* wanted) {
        Error e;
        Message m;
        std::string found;
        if (sd_bus_call_method(bus_, svc, root, "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", &e.e, &m.m, "") < 0) return found;
        if (sd_bus_message_enter_container(m.m, 'a', "{oa{sa{sv}}}") < 0) return found;
        while (found.empty() && sd_bus_message_enter_container(m.m, 'e', "oa{sa{sv}}") > 0) {
            const char* path = nullptr;
            if (sd_bus_message_read(m.m, "o", &path) < 0 || sd_bus_message_enter_container(m.m, 'a', "{sa{sv}}") < 0) break;
            while (sd_bus_message_enter_container(m.m, 'e', "sa{sv}") > 0) {
                const char* iface = nullptr;
                if (sd_bus_message_read(m.m, "s", &iface) < 0) return found;
                if (!std::strcmp(iface, wanted)) found = path;
                if (sd_bus_message_skip(m.m, "a{sv}") < 0) return found;
                sd_bus_message_exit_container(m.m);
            }
            sd_bus_message_exit_container(m.m);
            sd_bus_message_exit_container(m.m);
        }
        return found;
    }
    std::vector<std::string> list(const char* iface, const char* method) {
        Error e;
        Message m;
        std::vector<std::string> out;
        if (sd_bus_call_method(bus_, MM, modem_.c_str(), iface, method, &e.e, &m.m, "") < 0) return out;
        if (sd_bus_message_enter_container(m.m, 'a', "o") < 0) return out;
        const char* p = nullptr;
        while (sd_bus_message_read(m.m, "o", &p) > 0) out.emplace_back(p);
        return out;
    }
    template <typename... A>
    Result call(const std::string& path, const char* iface, const char* method, const char* types, A... args) {
        Error e;
        int r = sd_bus_call_method(bus_, MM, path.c_str(), iface, method, &e.e, nullptr, types, args...);
        return result(r, e);
    }
    static Result result(int r, const Error& e) {
        if (r >= 0) return {true, ""};
        return {false, e.e.message ? core::sanitize_utf8(e.e.message) : std::strerror(-r)};
    }
    Result create(const char* iface, const char* method, const std::vector<std::pair<const char*, std::string>>& props, std::string& path) {
        Error e;
        Message req, reply;
        int r = sd_bus_message_new_method_call(bus_, &req.m, MM, modem_.c_str(), iface, method);
        if (r >= 0) r = sd_bus_message_open_container(req.m, 'a', "{sv}");
        for (const auto& p : props) if (r >= 0) r = sd_bus_message_append(req.m, "{sv}", p.first, "s", p.second.c_str());
        if (r >= 0) r = sd_bus_message_close_container(req.m);
        if (r >= 0) r = sd_bus_call(bus_, req.m, 0, &e.e, &reply.m);
        const char* p = nullptr;
        if (r >= 0) r = sd_bus_message_read(reply.m, "o", &p);
        if (r >= 0 && p) path = p;
        return result(r, e);
    }
    Result set_bool(const char* svc, const std::string& path, const char* iface, const char* name, bool v) {
        if (!connect()) return no_bus();
        Error e;
        return result(sd_bus_set_property(bus_, svc, path.c_str(), iface, name, &e.e, "b", (int)v), e);
    }

    sd_bus* bus_{nullptr};
    std::string modem_;
};

} // namespace

std::unique_ptr<TelephonyHAL> make_system_hal() { return std::make_unique<LinuxDbusTelephonyHAL>(); }

} // namespace bswm::hal

#else

namespace bswm::hal {

namespace {
class NoRadioHAL final : public TelephonyHAL {
    static Result none() { return {false, "This computer has no phone radio"}; }
public:
    SignalStatus query_signal() override { return {}; }
    std::vector<CallInfo> calls() override { return {}; }
    Result dial(const std::string&) override { return none(); }
    Result accept(const std::string&) override { return none(); }
    Result hang_up(const std::string&) override { return none(); }
    Result send_dtmf(const std::string&, char) override { return none(); }
    Result send_sms(const std::string&, const std::string&) override { return none(); }
    std::vector<ReceivedSms> received_sms() override { return {}; }
    Result delete_sms(const std::string&) override { return none(); }
    Result set_wifi_enabled(bool) override { return none(); }
    Result set_wwan_enabled(bool) override { return none(); }
    Result set_bluetooth_enabled(bool) override { return none(); }
};
} // namespace

std::unique_ptr<TelephonyHAL> make_system_hal() { return std::make_unique<NoRadioHAL>(); }

} // namespace bswm::hal

#endif
