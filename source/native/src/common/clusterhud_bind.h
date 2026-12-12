/* The clusterhud client library, bound at run time. clusterhud is a separate service that owns every
 * output to the instrument cluster and the head-up display (one writer on MOST for all apps). Nothing links
 * against it: a worker opens libclusterhud.so only when the service is installed, so a missing or older
 * library leaves the worker exactly as it was. The structs come from the vendored contract header
 * (clusterhud/clusterhud.h, ABI 1). */
#ifndef CLUSTERHUD_BIND_H
#define CLUSTERHUD_BIND_H

#include "clusterhud/clusterhud.h"

struct clusterhud_api {
    chs_t *(*open)(const char *app_id, uint32_t abi);
    void (*close)(chs_t *);
    int (*poll)(chs_t *, struct chs_event *);
    int (*claim)(chs_t *, uint8_t display, uint8_t area, uint8_t kinds, uint32_t flags);
    int (*last_limit)(chs_t *, struct chs_limit *);
    int (*caps)(chs_t *, struct chs_caps *);
    int (*bitmap_probe)(chs_t *, uint8_t display, uint8_t area, struct chs_bitmap_info *);
    int (*bitmap)(chs_t *, uint8_t display, uint8_t area, const struct chs_bitmap *);
    int (*release)(chs_t *, uint8_t display, uint8_t area);
};

/* Where the service keeps its files when CLUSTERHUD_HOME is not set (clusterhud docs/INTEGRATION.md). */
#define CLUSTERHUD_DEFAULT_HOME "/var/opt/hmi/data/rw/clusterhud"

/* 1 when the service is installed: $CLUSTERHUD_HOME/libclusterhud-svc.so exists. */
int clusterhud_installed(void);
/* Opens the client library and fills *api. path: an explicit library, or 0 for the default search
 * (the given directory's libclusterhud.so, the service home's, then the loader's path). 0 bound, -1 not. */
int clusterhud_bind(struct clusterhud_api *api, const char *path, const char *app_dir);

#endif
