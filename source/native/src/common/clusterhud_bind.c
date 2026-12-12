#define _POSIX_C_SOURCE 200809L
#include "clusterhud_bind.h"
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *home(void)
{
    const char *h = getenv("CLUSTERHUD_HOME");
    return h && *h ? h : CLUSTERHUD_DEFAULT_HOME;
}

int clusterhud_installed(void)
{
    char path[256];
    int n = snprintf(path, sizeof path, "%s/libclusterhud-svc.so", home());
    return n > 0 && (size_t)n < sizeof path && access(path, F_OK) == 0;
}

static void *open_in(const char *dir)
{
    char path[256];
    int n;
    if (!dir || !*dir) return 0;
    n = snprintf(path, sizeof path, "%s/libclusterhud.so", dir);
    if (n <= 0 || (size_t)n >= sizeof path) return 0;
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
}

static const char *const names[] = {
    "chs_open", "chs_close", "chs_poll", "chs_claim", "chs_last_limit",
    "chs_caps", "chs_bitmap_probe", "chs_bitmap", "chs_release"
};

int clusterhud_bind(struct clusterhud_api *api, const char *path, const char *app_dir)
{
    void *lib, *f;
    unsigned i;
    memset(api, 0, sizeof *api);
    if (path) lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    else {
        lib = open_in(app_dir);
        if (!lib) lib = open_in(home());
        if (!lib) lib = dlopen("libclusterhud.so", RTLD_NOW | RTLD_LOCAL);
    }
    if (!lib) { fprintf(stderr, "clusterhud unavailable: %s\n", dlerror()); return -1; }
    typedef char table_matches_names[sizeof *api == sizeof names / sizeof names[0] * sizeof f ? 1 : -1];
    (void)sizeof(table_matches_names);
    for (i = 0; i < sizeof names / sizeof names[0]; ++i) {
        f = dlsym(lib, names[i]);
        if (!f) {
            fprintf(stderr, "clusterhud unavailable: no %s\n", names[i]);
            memset(api, 0, sizeof *api);
            dlclose(lib);
            return -1;
        }
        /* Function and data pointers have one size on this target; copy the bytes into the table slot. */
        memcpy((char *)api + i * sizeof f, &f, sizeof f);
    }
    return 0;   /* never closed: the session's memory lives in the library */
}
