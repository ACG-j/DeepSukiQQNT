// Intentionally compiled as C, with no C++ headers or Catch2 dependency.
#include "deepsuki/qqnt/native/qqnt_api.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
#error This test must compile the public header as C.
#endif

static void on_version(int32_t rc, const char* response, void* user_data) {
    int* calls = user_data;
    if (rc == 0 && response && strstr(response, "DeepSuki-QQNT")) {
        ++*calls;
    } else {
        *calls = -1;
    }
}

static const char* exercise(ds_qqnt_handle_t bot, int* calls) {
    if (ds_qqnt_is_online(bot) || ds_qqnt_get_uin(bot)) return "initial identity";
    if (ds_qqnt_invoke_onebot11(bot, "get_version_info", "[]", on_version, calls) != -1 ||
        strcmp(ds_qqnt_last_error(bot), "Invalid params_json") != 0 || *calls != 0) {
        return "invalid action parameters";
    }
    if (ds_qqnt_invoke_onebot11(bot, "get_version_info", "{}", on_version, calls) != 0) {
        return "version action";
    }

    const char* onebot = "{\"host\":\"127.0.0.1\",\"http_port\":0,\"ws_port\":0}";
    const char* milky = "{\"host\":\"127.0.0.1\",\"port\":0}";
    if (ds_qqnt_start_onebot11(bot, onebot) != 0 || ds_qqnt_start_milky(bot, milky) != 0) {
        return "start listeners";
    }
    ds_qqnt_stop_milky(bot);
    ds_qqnt_stop_onebot11(bot);
    // Leave the restarted listeners to ds_qqnt_destroy.
    if (ds_qqnt_start_onebot11(bot, onebot) != 0 || ds_qqnt_start_milky(bot, milky) != 0) {
        return "restart listeners";
    }
    return NULL;
}

int main(void) {
    if (ds_qqnt_abi_version() != DS_QQNT_ABI_VERSION) return EXIT_FAILURE;
    if (ds_qqnt_create("[]", NULL, NULL) != NULL ||
        strcmp(ds_qqnt_last_error(NULL), "Invalid config_json") != 0) return EXIT_FAILURE;
    ds_qqnt_handle_t bot = ds_qqnt_create("{\"msf_host\":\"127.0.0.1\"}", NULL, NULL);
    if (!bot) return EXIT_FAILURE;
    int calls = 0;
    const char* error = exercise(bot, &calls);
    ds_qqnt_destroy(bot);
    if (error || calls != 1) {
        fprintf(stderr, "C consumer failed: %s\n", error ? error : "version callback");
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
