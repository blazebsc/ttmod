// my.first.mod — native TTMod plugin skeleton.
// Build: use the included CMakeLists.txt with -DTTMOD_SDK_DIR pointing
// at a ttmod checkout (see its header), then ./ttmodw check .
// The plugin DLL lands in plugins/.
#include "ttmod/plugin_api.h"

extern "C" __declspec(dllexport) int ttmod_plugin_init(const ttmod_host* host) {
    if (!host || !host->log) return -1;
    if (host->api_version < 1) return -2;
    host->log("my.first.mod: init");
    return 0;
}
