// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Brian Croner / Brians Software

// A pretend ModemManager, NetworkManager and BlueZ for the D-Bus tests.
// The test steers it through properties the real services do not have.
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <systemd/sd-bus.h>

struct Call { std::string path, number; int32_t state{0}, direction{2}; };
struct Sms { std::string path, number, text; uint32_t state{0}; };

static sd_bus* bus;
static std::map<std::string, std::unique_ptr<Call>> calls;
static std::map<std::string, std::unique_ptr<Sms>> texts;
static int next_id = 1, wifi = 1, wwan = 1, powered = 0;
static std::string sent, dtmf;
static const char* MODEM = "/org/freedesktop/ModemManager1/Modem/7"; // never assume Modem/0

static int empty(sd_bus_message* m, void*, sd_bus_error*) { return sd_bus_reply_method_return(m, ""); }
#define GET(name, type, expr) static int name(sd_bus*, const char*, const char*, const char*, sd_bus_message* r, void* u, sd_bus_error*) { (void)u; return sd_bus_message_append(r, type, expr); }

GET(p_state, "i", wwan ? 8 : 3)
GET(p_tech, "u", 1u << 14)
GET(p_sim, "o", "/org/freedesktop/ModemManager1/SIM/0")
GET(p_oper, "s", "Mock Mobile")
static int p_quality(sd_bus*, const char*, const char*, const char*, sd_bus_message* r, void*, sd_bus_error*) { return sd_bus_message_append(r, "(ub)", 63u, 1); }
GET(p_cstate, "i", static_cast<Call*>(u)->state)
GET(p_cdir, "i", static_cast<Call*>(u)->direction)
GET(p_cnum, "s", static_cast<Call*>(u)->number.c_str())
GET(p_sstate, "u", static_cast<Sms*>(u)->state)
GET(p_snum, "s", static_cast<Sms*>(u)->number.c_str())
GET(p_stext, "s", static_cast<Sms*>(u)->text.c_str())
GET(p_stime, "s", "2026-12-31T00:00:00Z")
GET(p_wifi, "b", wifi)
GET(p_wwan, "b", wwan)
GET(p_true, "b", 1)
GET(p_primary, "o", "/org/freedesktop/NetworkManager/ActiveConnection/1")
GET(p_type, "s", "802-11-wireless")
GET(p_id, "s", "Home Wi-Fi")
GET(p_power, "b", powered)
GET(p_sent, "s", sent.c_str())
GET(p_dtmf, "s", dtmf.c_str())
#define SETB(name, var) static int name(sd_bus*, const char*, const char*, const char*, sd_bus_message* m, void*, sd_bus_error*) { return sd_bus_message_read(m, "b", &var); }
SETB(s_wifi, wifi)
SETB(s_wwan, wwan)
SETB(s_power, powered)

static int c_start(sd_bus_message* m, void* u, sd_bus_error* e) {
    auto* c = static_cast<Call*>(u);
    if (c->number == "000000") return sd_bus_error_set(e, "org.freedesktop.ModemManager1.Error.Core.Failed", "Network refused the call");
    c->state = 4;
    return empty(m, u, e);
}
static int c_accept(sd_bus_message* m, void* u, sd_bus_error* e) { static_cast<Call*>(u)->state = 4; return empty(m, u, e); }
static int c_hangup(sd_bus_message* m, void* u, sd_bus_error* e) { static_cast<Call*>(u)->state = 7; return empty(m, u, e); }
static int c_dtmf(sd_bus_message* m, void* u, sd_bus_error* e) { const char* s; if (int r = sd_bus_message_read(m, "s", &s); r < 0) return r; dtmf += s; return empty(m, u, e); }
static const sd_bus_vtable call_vt[] = {
    SD_BUS_VTABLE_START(0), SD_BUS_METHOD("Start", "", "", c_start, SD_BUS_VTABLE_UNPRIVILEGED), SD_BUS_METHOD("Accept", "", "", c_accept, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Hangup", "", "", c_hangup, SD_BUS_VTABLE_UNPRIVILEGED), SD_BUS_METHOD("SendDtmf", "s", "", c_dtmf, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_PROPERTY("State", "i", p_cstate, 0, 0), SD_BUS_PROPERTY("Direction", "i", p_cdir, 0, 0), SD_BUS_PROPERTY("Number", "s", p_cnum, 0, 0), SD_BUS_VTABLE_END};

static int m_send(sd_bus_message* m, void* u, sd_bus_error* e) { auto* s = static_cast<Sms*>(u); sent = s->number + "|" + s->text; s->state = 5; return empty(m, u, e); }
static const sd_bus_vtable sms_vt[] = {
    SD_BUS_VTABLE_START(0), SD_BUS_METHOD("Send", "", "", m_send, SD_BUS_VTABLE_UNPRIVILEGED), SD_BUS_PROPERTY("State", "u", p_sstate, 0, 0),
    SD_BUS_PROPERTY("Number", "s", p_snum, 0, 0), SD_BUS_PROPERTY("Text", "s", p_stext, 0, 0), SD_BUS_PROPERTY("Timestamp", "s", p_stime, 0, 0), SD_BUS_VTABLE_END};

static Call* add_call(const std::string& number, int state, int direction) {
    auto c = std::make_unique<Call>();
    c->path = "/org/freedesktop/ModemManager1/Call/" + std::to_string(next_id++);
    c->number = number; c->state = state; c->direction = direction;
    Call* p = c.get();
    sd_bus_add_object_vtable(bus, nullptr, p->path.c_str(), "org.freedesktop.ModemManager1.Call", call_vt, p);
    calls[p->path] = std::move(c);
    return p;
}
static Sms* add_sms(const std::string& number, const std::string& text, unsigned state) {
    auto s = std::make_unique<Sms>();
    s->path = "/org/freedesktop/ModemManager1/SMS/" + std::to_string(next_id++);
    s->number = number; s->text = text; s->state = state;
    Sms* p = s.get();
    sd_bus_add_object_vtable(bus, nullptr, p->path.c_str(), "org.freedesktop.ModemManager1.Sms", sms_vt, p);
    texts[p->path] = std::move(s);
    return p;
}
static int read_props(sd_bus_message* m, std::string& number, std::string& text) {
    int r = sd_bus_message_enter_container(m, 'a', "{sv}");
    const char *k, *v;
    while (r >= 0 && (r = sd_bus_message_read(m, "{sv}", &k, "s", &v)) > 0) { if (!std::strcmp(k, "number")) number = v; if (!std::strcmp(k, "text")) text = v; }
    return r < 0 ? r : sd_bus_message_exit_container(m);
}
static int v_create(sd_bus_message* m, void*, sd_bus_error*) { std::string n, t; int r = read_props(m, n, t); return r < 0 ? r : sd_bus_reply_method_return(m, "o", add_call(n, 0, 2)->path.c_str()); }
static int g_create(sd_bus_message* m, void*, sd_bus_error*) { std::string n, t; int r = read_props(m, n, t); return r < 0 ? r : sd_bus_reply_method_return(m, "o", add_sms(n, t, 0)->path.c_str()); }
template <typename M> static int reply_list(sd_bus_message* m, const M& map) {
    sd_bus_message* r = nullptr;
    sd_bus_message_new_method_return(m, &r);
    sd_bus_message_open_container(r, 'a', "o");
    for (const auto& x : map) sd_bus_message_append(r, "o", x.first.c_str());
    sd_bus_message_close_container(r);
    int e = sd_bus_send(nullptr, r, nullptr);
    sd_bus_message_unref(r);
    return e;
}
static int v_list(sd_bus_message* m, void*, sd_bus_error*) { return reply_list(m, calls); }
static int g_list(sd_bus_message* m, void*, sd_bus_error*) { return reply_list(m, texts); }
// Objects stay alive, off the lists: removing a vtable inside a handler is awkward and proves nothing here.
static std::map<std::string, std::unique_ptr<Call>> old_calls;
static std::map<std::string, std::unique_ptr<Sms>> old_texts;
static int v_delete(sd_bus_message* m, void* u, sd_bus_error* e) { const char* p; if (int r = sd_bus_message_read(m, "o", &p); r < 0) return r; if (auto n = calls.extract(p)) old_calls.insert(std::move(n)); return empty(m, u, e); }
static int g_delete(sd_bus_message* m, void* u, sd_bus_error* e) { const char* p; if (int r = sd_bus_message_read(m, "o", &p); r < 0) return r; if (auto n = texts.extract(p)) old_texts.insert(std::move(n)); return empty(m, u, e); }
static int d_enable(sd_bus_message* m, void* u, sd_bus_error* e) { if (int r = sd_bus_message_read(m, "b", &wwan); r < 0) return r; return empty(m, u, e); }
static int t_ring(sd_bus_message* m, void* u, sd_bus_error* e) { const char* n; if (int r = sd_bus_message_read(m, "s", &n); r < 0) return r; add_call(n, 3, 1); return empty(m, u, e); }
static int t_text(sd_bus_message* m, void* u, sd_bus_error* e) { const char *n, *t; if (int r = sd_bus_message_read(m, "ss", &n, &t); r < 0) return r; add_sms(n, "partial", 2); add_sms(n, t, 3); return empty(m, u, e); }

static const sd_bus_vtable modem_vt[] = {SD_BUS_VTABLE_START(0), SD_BUS_METHOD("Enable", "b", "", d_enable, SD_BUS_VTABLE_UNPRIVILEGED), SD_BUS_PROPERTY("State", "i", p_state, 0, 0), SD_BUS_PROPERTY("AccessTechnologies", "u", p_tech, 0, 0),
    SD_BUS_PROPERTY("Sim", "o", p_sim, 0, 0), SD_BUS_PROPERTY("SignalQuality", "(ub)", p_quality, 0, 0), SD_BUS_VTABLE_END};
static const sd_bus_vtable gpp_vt[] = {SD_BUS_VTABLE_START(0), SD_BUS_PROPERTY("OperatorName", "s", p_oper, 0, 0), SD_BUS_VTABLE_END};
static const sd_bus_vtable voice_vt[] = {SD_BUS_VTABLE_START(0), SD_BUS_METHOD("ListCalls", "", "ao", v_list, SD_BUS_VTABLE_UNPRIVILEGED), SD_BUS_METHOD("CreateCall", "a{sv}", "o", v_create, SD_BUS_VTABLE_UNPRIVILEGED), SD_BUS_METHOD("DeleteCall", "o", "", v_delete, SD_BUS_VTABLE_UNPRIVILEGED), SD_BUS_VTABLE_END};
static const sd_bus_vtable msg_vt[] = {SD_BUS_VTABLE_START(0), SD_BUS_METHOD("List", "", "ao", g_list, SD_BUS_VTABLE_UNPRIVILEGED), SD_BUS_METHOD("Create", "a{sv}", "o", g_create, SD_BUS_VTABLE_UNPRIVILEGED), SD_BUS_METHOD("Delete", "o", "", g_delete, SD_BUS_VTABLE_UNPRIVILEGED), SD_BUS_VTABLE_END};
static const sd_bus_vtable nm_vt[] = {SD_BUS_VTABLE_START(0), SD_BUS_WRITABLE_PROPERTY("WirelessEnabled", "b", p_wifi, s_wifi, 0, SD_BUS_VTABLE_UNPRIVILEGED), SD_BUS_WRITABLE_PROPERTY("WwanEnabled", "b", p_wwan, s_wwan, 0, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_PROPERTY("WirelessHardwareEnabled", "b", p_true, 0, 0), SD_BUS_PROPERTY("PrimaryConnection", "o", p_primary, 0, 0), SD_BUS_VTABLE_END};
static const sd_bus_vtable active_vt[] = {SD_BUS_VTABLE_START(0), SD_BUS_PROPERTY("Type", "s", p_type, 0, 0), SD_BUS_PROPERTY("Id", "s", p_id, 0, 0), SD_BUS_VTABLE_END};
static const sd_bus_vtable bt_vt[] = {SD_BUS_VTABLE_START(0), SD_BUS_WRITABLE_PROPERTY("Powered", "b", p_power, s_power, 0, SD_BUS_VTABLE_UNPRIVILEGED), SD_BUS_VTABLE_END};
static const sd_bus_vtable test_vt[] = {SD_BUS_VTABLE_START(0), SD_BUS_METHOD("Ring", "s", "", t_ring, SD_BUS_VTABLE_UNPRIVILEGED), SD_BUS_METHOD("Text", "ss", "", t_text, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_PROPERTY("Sent", "s", p_sent, 0, 0), SD_BUS_PROPERTY("Dtmf", "s", p_dtmf, 0, 0), SD_BUS_VTABLE_END};

int main() {
    int r = sd_bus_open_system(&bus);
    auto add = [&](const char* path, const char* iface, const sd_bus_vtable* vt) { if (r >= 0) r = sd_bus_add_object_vtable(bus, nullptr, path, iface, vt, nullptr); };
    add(MODEM, "org.freedesktop.ModemManager1.Modem", modem_vt);
    add(MODEM, "org.freedesktop.ModemManager1.Modem.Modem3gpp", gpp_vt);
    add(MODEM, "org.freedesktop.ModemManager1.Modem.Voice", voice_vt);
    add(MODEM, "org.freedesktop.ModemManager1.Modem.Messaging", msg_vt);
    add("/org/freedesktop/NetworkManager", "org.freedesktop.NetworkManager", nm_vt);
    add("/org/freedesktop/NetworkManager/ActiveConnection/1", "org.freedesktop.NetworkManager.Connection.Active", active_vt);
    add("/org/bluez/hci0", "org.bluez.Adapter1", bt_vt);
    add("/test", "test.Phone", test_vt);
    if (r >= 0) r = sd_bus_add_object_manager(bus, nullptr, "/org/freedesktop/ModemManager1");
    if (r >= 0) r = sd_bus_add_object_manager(bus, nullptr, "/");
    for (const char* n : {"org.freedesktop.ModemManager1", "org.freedesktop.NetworkManager", "org.bluez"}) if (r >= 0) r = sd_bus_request_name(bus, n, 0);
    if (r < 0) { std::fprintf(stderr, "mock phone: %s\n", std::strerror(-r)); return 1; }
    std::puts("ready");
    std::fflush(stdout);
    while (true) {
        r = sd_bus_process(bus, nullptr);
        if (r < 0) return 1;
        if (r == 0 && sd_bus_wait(bus, UINT64_MAX) < 0) return 1;
    }
}
