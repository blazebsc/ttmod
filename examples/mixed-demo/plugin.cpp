// mixed-demo plugin: registers ttmod.native["mixed.demo"].add(a, b).
#include "ttmod/plugin_api.h"
#include <cstdio>

static int add_cb(void*, const struct ttmod_value* args, int nargs, struct ttmod_value* ret, char* err,
                  size_t err_len) {
    if (nargs < 2 || args[0].type != TT_NUMBER || args[1].type != TT_NUMBER) {
        snprintf(err, err_len, "add needs two numbers");
        return 1;
    }
    ret->type = TT_NUMBER;
    ret->n = args[0].n + args[1].n;
    return 0;
}

extern "C" __declspec(dllexport) int ttmod_plugin_init(const ttmod_host* host) {
    if (!host || !host->log) return -1;
    if (host->api_version < 1) return -2;
    host->log("mixed-demo: init");
    int tok = -1;
    if (host->api_version >= 7 && host->register_api2) {
        tok = host->register_api2("mixed", "add", add_cb, nullptr, 2, 2, "1.0");
    } else if (host->api_version >= 6 && host->register_api) {
        tok = host->register_api("mixed", "add", add_cb, nullptr, 2, 2);
    }
    if (host->api_version >= 6) {
        char msg[128];
        snprintf(msg, sizeof msg, "mixed-demo: add binding %s (token %d)", tok > 0 ? "registered" : "refused", tok);
        host->log(msg);
    }
    return 0;
}
