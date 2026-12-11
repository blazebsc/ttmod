// chunk-ticker: spawns a thread that queues a ttmod_menu_log chunk into
// the game every ~5s, three times. queue_ui_chunk only enqueues
// (thread-safe); the chunk runs on the game script thread at the next
// script load. Each queue result is logged via the host.
#include "ttmod/plugin_api.h"
#include <windows.h>
#include <cstdio>

namespace {
const ttmod_host* g_host = nullptr;

DWORD WINAPI ticker(LPVOID) {
    for (int i = 1; i <= 3; ++i) {
        Sleep(5000);
        char chunk[128];
        snprintf(chunk, sizeof chunk,
                 "if ttmod_menu_log then ttmod_menu_log('chunk-ticker tick %d') end", i);
        int q = g_host->queue_ui_chunk(chunk);
        char msg[128];
        snprintf(msg, sizeof msg, "chunk-ticker: queued tick %d (rc=%d)", i, q);
        g_host->log(msg);
    }
    return 0;
}
} // namespace

extern "C" __declspec(dllexport) int ttmod_plugin_init(const ttmod_host* host) {
    if (!host || !host->log) return -1;
    if (host->api_version < 5 || !host->queue_ui_chunk) return -2; // needs v5 chunk queue
    g_host = host;
    host->log("chunk-ticker: init, ticking in ~5s");
    HANDLE t = CreateThread(nullptr, 0, ticker, nullptr, 0, nullptr);
    if (!t) {
        host->log("chunk-ticker: thread failed");
        return -3;
    }
    CloseHandle(t);
    return 0;
}
