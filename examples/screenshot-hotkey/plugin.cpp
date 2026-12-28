// screenshot-hotkey: F12 captures the game window's client area to
// <game>/screenshots/screenshot-<timestamp>.bmp. Polls GetAsyncKeyState on
// a light thread (only while this process is foreground). GDI BitBlt works
// for windowed/borderless; exclusive fullscreen may capture black.
#include "../_shared/deep_gen.hpp"
#include "ttmod/plugin_api.h"
#include <ctime>
#include <filesystem>
#include <string>
#include <thread>

namespace {
const ttmod_host* g_host = nullptr;
void say(const std::string& m) {
    if (g_host && g_host->log) g_host->log(m.c_str());
}

bool save_bmp(const std::string& path) {
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    if (!fg || pid != GetCurrentProcessId()) return false;
    RECT rc{};
    if (!GetClientRect(fg, &rc)) return false;
    POINT origin{rc.left, rc.top};
    if (!ClientToScreen(fg, &origin)) return false;
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0 || w > 7680 || h > 4320) return false;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);
    BitBlt(mem, 0, 0, w, h, screen, origin.x, origin.y, SRCCOPY);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = h; // bottom-up BMP
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 24;
    bi.bmiHeader.biCompression = BI_RGB;
    size_t row = ((size_t)w * 3 + 3) & ~(size_t)3;
    std::vector<char> pixels(row * (size_t)h);
    bool ok = GetDIBits(mem, bmp, 0, (UINT)h, pixels.data(), &bi, DIB_RGB_COLORS) != 0;
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
    if (!ok) return false;
    BITMAPFILEHEADER fh{};
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    fh.bfSize = (DWORD)(fh.bfOffBits + pixels.size());
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fwrite(&fh, sizeof fh, 1, f);
    std::fwrite(&bi.bmiHeader, sizeof(BITMAPINFOHEADER), 1, f);
    std::fwrite(pixels.data(), 1, pixels.size(), f);
    std::fclose(f);
    return true;
}

void watcher(std::string shots) {
    bool was_down = false;
    for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        bool down = (GetAsyncKeyState(VK_F12) & 0x8000) != 0;
        if (down && !was_down) {
            HWND fg = GetForegroundWindow();
            DWORD pid = 0;
            if (fg) GetWindowThreadProcessId(fg, &pid);
            if (pid == GetCurrentProcessId()) {
                std::error_code ec;
                std::filesystem::create_directories(shots, ec);
                std::time_t now = std::time(nullptr);
                std::tm tmv{};
                localtime_s(&tmv, &now);
                char stamp[32];
                std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tmv);
                std::string path = shots + "\\screenshot-" + stamp + ".bmp";
                bool ok = save_bmp(path);
                if (g_host && g_host->log)
                    g_host->log(ok ? ("screenshot-hotkey: saved " + path).c_str()
                                   : "screenshot-hotkey: capture failed");
            }
        }
        was_down = down;
    }
}
} // namespace

extern "C" __declspec(dllexport) int ttmod_plugin_init(const ttmod_host* host) {
    if (!host || !host->log) return -1;
    g_host = host;
    std::string game, moddir;
    if (!deepgen::paths(game, moddir)) return -2;
    std::string shots = game + "\\screenshots";
    std::thread(watcher, shots).detach();
    say("screenshot-hotkey: F12 -> " + shots);
    return 0;
}
