// See script_runtime.hpp. Windows-only; one detached pump thread.
#ifdef _WIN32
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "ttmod/log.hpp"
#include "ttmod/script_vm.hpp"
#include "script_runtime.hpp"

namespace ttmod_win {
namespace {

struct Entry {
    enum class Kind { Event, Timer, Input, UiButton };
    int token = 0;
    Kind kind = Kind::Event;
    ttmod::ScriptVm* vm = nullptr;
    ttmod::CallbackRef cb;
    std::string event; // Event name / UI row id / UI label
    std::string label;
    uint64_t due_ms = 0;
    uint64_t period_ms = 0;
    bool repeat = false;
    std::vector<int> keys; // Input combo (last = main key)
    bool was_down = false;
};

struct Manager {
    std::mutex m;
    std::vector<Entry> entries;
    std::vector<std::pair<std::string, std::string>> pending; // event name, arg
    std::map<std::string, std::string> values;
    int next_token = 1;
    std::string logpath;
    bool started = false;
};

Manager& manager() {
    static Manager* m = new Manager(); // process lifetime (pump thread references it)
    return *m;
}

void emit(const std::string& msg) {
    Manager& m = manager();
    std::string path;
    {
        std::lock_guard<std::mutex> l(m.m);
        path = m.logpath;
    }
    ttmod::Logger log;
    if (log.open(path)) log.info("scripts: " + msg);
}

std::string lower_trim(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(s.begin());
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
    return s;
}

int parse_single_key(const std::string& key) {
    if (key.size() == 1) {
        unsigned char c = (unsigned char)key[0];
        if (c >= 'a' && c <= 'z') return (int)(c - 'a' + 'A');
        if (c >= '0' && c <= '9') return (int)c;
        return 0;
    }
    if (key.size() >= 2 && key[0] == 'f') {
        int n = 0;
        for (size_t i = 1; i < key.size(); ++i) {
            if (key[i] < '0' || key[i] > '9') return 0;
            n = n * 10 + (key[i] - '0');
        }
        if (n >= 1 && n <= 12) return VK_F1 + n - 1;
        return 0;
    }
    static const struct {
        const char* name;
        int vk;
    } kKeys[] = {{"space", VK_SPACE},     {"enter", VK_RETURN},   {"return", VK_RETURN},  {"esc", VK_ESCAPE},
                 {"escape", VK_ESCAPE},   {"tab", VK_TAB},        {"shift", VK_SHIFT},    {"ctrl", VK_CONTROL},
                 {"control", VK_CONTROL}, {"alt", VK_MENU},       {"backspace", VK_BACK}, {"up", VK_UP},
                 {"down", VK_DOWN},       {"left", VK_LEFT},      {"right", VK_RIGHT},    {"insert", VK_INSERT},
                 {"delete", VK_DELETE},   {"del", VK_DELETE},     {"home", VK_HOME},      {"end", VK_END},
                 {"pageup", VK_PRIOR},    {"pagedown", VK_NEXT},  {"mouse1", VK_LBUTTON}, {"lmb", VK_LBUTTON},
                 {"mouse2", VK_RBUTTON},  {"rmb", VK_RBUTTON},    {"mouse3", VK_MBUTTON}, {"mmb", VK_MBUTTON},
                 {"mouse4", VK_XBUTTON1}, {"mouse5", VK_XBUTTON2}};
    for (auto& k : kKeys)
        if (key == k.name) return k.vk;
    return 0;
}

// Parse "ctrl+f6" / "shift + a" / "space" / "mouse1"; empty on any bad part.
std::vector<int> parse_combo(const std::string& spec) {
    std::vector<int> out;
    std::string s = lower_trim(spec);
    if (s.empty()) return out;
    size_t start = 0;
    while (start <= s.size()) {
        size_t plus = s.find('+', start);
        std::string part = lower_trim(s.substr(start, plus == std::string::npos ? std::string::npos : plus - start));
        int vk = parse_single_key(part);
        if (!vk) return {};
        if (std::find(out.begin(), out.end(), vk) == out.end()) out.push_back(vk);
        if (plus == std::string::npos) break;
        start = plus + 1;
    }
    return out;
}

bool game_foreground() {
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

void pump_loop() {
    Manager& m = manager();
    for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        const uint64_t now = GetTickCount64();
        struct Act {
            ttmod::ScriptVm* vm;
            ttmod::CallbackRef cb;
            std::string what;
            std::string arg;
        };
        std::vector<Act> acts;
        {
            std::lock_guard<std::mutex> l(m.m);
            for (auto& p : m.pending) {
                if (p.first == "__ui_click") {
                    for (auto& e : m.entries) {
                        if (e.kind == Entry::Kind::UiButton && e.token == atoi(p.second.c_str()))
                            acts.push_back({e.vm, e.cb, "ui button", ""});
                    }
                    continue;
                }
                for (auto& e : m.entries) {
                    if (e.kind == Entry::Kind::Event && e.event == p.first)
                        acts.push_back({e.vm, e.cb, "event " + p.first, p.second});
                }
            }
            m.pending.clear();
            bool focused = game_foreground();
            std::vector<Entry> keep;
            keep.reserve(m.entries.size());
            for (auto& e : m.entries) {
                if (e.kind == Entry::Kind::Timer) {
                    if (e.due_ms <= now) {
                        acts.push_back({e.vm, e.cb, "timer", ""});
                        if (e.repeat) {
                            e.due_ms = now + e.period_ms;
                            keep.push_back(e);
                        }
                        continue;
                    }
                    keep.push_back(e);
                } else if (e.kind == Entry::Kind::Input) {
                    bool all = focused && !e.keys.empty();
                    for (int vk : e.keys) {
                        if (all && (GetAsyncKeyState(vk) & 0x8000) == 0) all = false;
                    }
                    if (all && !e.was_down) acts.push_back({e.vm, e.cb, "input", ""});
                    e.was_down = all;
                    keep.push_back(e);
                } else {
                    keep.push_back(e);
                }
            }
            m.entries.swap(keep);
        }
        for (auto& a : acts) {
            ttmod::Value arg = ttmod::Value::string(a.arg);
            auto r = a.vm->call(a.cb, &arg, 1);
            if (!r.ok()) emit(a.what + " callback error: " + r.error().message);
        }
    }
}

} // namespace

void script_runtime_start(const char* log_path) {
    Manager& m = manager();
    {
        std::lock_guard<std::mutex> l(m.m);
        m.logpath = log_path ? log_path : "";
        if (m.started) return;
        m.started = true;
    }
    std::thread(pump_loop).detach();
}

void script_runtime_notify_event(const std::string& event, const std::string& arg) {
    if (event.empty()) return;
    Manager& m = manager();
    std::lock_guard<std::mutex> l(m.m);
    if (m.pending.size() >= 512) m.pending.erase(m.pending.begin());
    m.pending.emplace_back(event, arg);
}

void script_runtime_notify_script_loaded(const std::string& basename) {
    script_runtime_notify_event("script_loaded", basename);
}

int script_runtime_events_on(const std::string& event, ttmod::ScriptVm* vm, ttmod::CallbackRef cb) {
    if (event.empty() || event.size() > 64 || event.rfind("__", 0) == 0) return 0;
    if (!vm || !cb.valid()) return 0;
    Manager& m = manager();
    std::lock_guard<std::mutex> l(m.m);
    Entry e;
    e.token = m.next_token++;
    e.kind = Entry::Kind::Event;
    e.vm = vm;
    e.cb = cb;
    e.event = event;
    m.entries.push_back(e);
    return e.token;
}

int script_runtime_timer(double seconds, bool repeat, ttmod::ScriptVm* vm, ttmod::CallbackRef cb) {
    if (!vm || !cb.valid()) return 0;
    if (!(seconds > 0.0)) return 0;
    if (seconds > 86400.0) seconds = 86400.0;
    Manager& m = manager();
    std::lock_guard<std::mutex> l(m.m);
    Entry e;
    e.token = m.next_token++;
    e.kind = Entry::Kind::Timer;
    e.vm = vm;
    e.cb = cb;
    e.period_ms = (uint64_t)(seconds * 1000.0);
    if (e.period_ms < 1) e.period_ms = 1;
    e.due_ms = GetTickCount64() + e.period_ms;
    e.repeat = repeat;
    m.entries.push_back(e);
    return e.token;
}

int script_runtime_input_bind(const std::string& key, ttmod::ScriptVm* vm, ttmod::CallbackRef cb) {
    if (!vm || !cb.valid()) return 0;
    std::vector<int> keys = parse_combo(key);
    if (keys.empty()) return 0;
    Manager& m = manager();
    std::lock_guard<std::mutex> l(m.m);
    Entry e;
    e.token = m.next_token++;
    e.kind = Entry::Kind::Input;
    e.vm = vm;
    e.cb = cb;
    e.keys = keys;
    e.was_down = false;
    m.entries.push_back(e);
    return e.token;
}

bool script_runtime_input_is_down(const std::string& key) {
    std::vector<int> keys = parse_combo(key);
    if (keys.empty()) return false;
    for (int vk : keys)
        if ((GetAsyncKeyState(vk) & 0x8000) == 0) return false;
    return true;
}

int script_runtime_ui_add(const std::string& label, ttmod::ScriptVm* vm, ttmod::CallbackRef cb) {
    if (label.empty() || label.size() > 120 || !vm || !cb.valid()) return 0;
    Manager& m = manager();
    std::lock_guard<std::mutex> l(m.m);
    Entry e;
    e.token = m.next_token++;
    e.kind = Entry::Kind::UiButton;
    e.vm = vm;
    e.cb = cb;
    e.label = label;
    m.entries.push_back(e);
    return e.token;
}

std::vector<std::pair<std::string, std::string>> script_runtime_ui_rows() {
    Manager& m = manager();
    std::lock_guard<std::mutex> l(m.m);
    std::vector<std::pair<std::string, std::string>> out;
    for (auto& e : m.entries) {
        if (e.kind != Entry::Kind::UiButton) continue;
        out.emplace_back("ui" + std::to_string(e.token), e.label);
    }
    return out;
}

void script_runtime_ui_click(const std::string& id) {
    if (id.empty()) return;
    Manager& m = manager();
    std::lock_guard<std::mutex> l(m.m);
    if (m.pending.size() >= 512) m.pending.erase(m.pending.begin());
    m.pending.emplace_back("__ui_click", id);
}

bool script_runtime_cancel(int token) {
    Manager& m = manager();
    std::lock_guard<std::mutex> l(m.m);
    for (auto it = m.entries.begin(); it != m.entries.end(); ++it) {
        if (it->token == token) {
            m.entries.erase(it);
            return true;
        }
    }
    return false;
}

bool script_runtime_game_set(const std::string& key, const std::string& value) {
    if (key.empty()) return false;
    Manager& m = manager();
    std::lock_guard<std::mutex> l(m.m);
    m.values[key] = value;
    return true;
}

bool script_runtime_game_get(const std::string& key, std::string* out) {
    Manager& m = manager();
    std::lock_guard<std::mutex> l(m.m);
    auto it = m.values.find(key);
    if (it == m.values.end()) return false;
    if (out) *out = it->second;
    return true;
}

} // namespace ttmod_win
#endif
