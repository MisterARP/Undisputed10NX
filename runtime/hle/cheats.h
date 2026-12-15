// CWCheat engine (options menu). See cheats.c.
#pragma once
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

int cheats_count(void);
const char *cheats_id(int i);
int cheats_enabled(int i);
int cheats_conflict(int i);
void cheats_set(int i, int on);
int cheats_any(void);
void cheats_tick(void);       // main thread, once per frame
void cheats_probe_log(void);  // log the values at each cheat address
void cheats_load(const char *list);
void cheats_save_list(char *out, size_t cap);

#ifdef __cplusplus
}
#endif
