/* Open MPC wrapper ABI: copied from open-mpc/mpc-vst-plugins/wrapper/engine.h.
 * Upstream: https://github.com/open-mpc/mpc-vst-plugins/blob/main/wrapper/engine.h
 * Keep in sync with upstream before a release. */
#pragma once
#include <stdint.h>
typedef struct {
    void *(*create)(const char *data_dir);
    void (*destroy)(void *inst);
    void (*midi)(void *inst, const uint8_t *msg, int len);
    void (*set_param)(void *inst, const char *key, const char *val);
    int (*get_param)(void *inst, const char *key, char *buf, int buf_len);
    void (*render)(void *inst, int16_t *out_lr, int frames);
    void (*process)(void *inst, const int16_t *in_lr, int16_t *out_lr, int frames);
    void (*song_pos)(void *inst, double ppq, double bpm, int playing, int frames);
} mpc_engine_t;
const mpc_engine_t *mpc_engine(void);

#ifdef __GNUC__
int mpc_engine_changed(void *inst, char *key, int len) __attribute__((weak));
#endif
