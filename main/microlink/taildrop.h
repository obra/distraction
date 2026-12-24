#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define ML_TAILDROP_PORT 48488
#ifdef __cplusplus
extern "C" {
#endif
struct cJSON;
void ml_taildrop_enable(bool enable);
void ml_taildrop_hostinfo(struct cJSON* host);
void ml_taildrop_map(const struct cJSON* map);
void ml_taildrop_installed(int slot, uint32_t ip, const uint8_t* key);
bool ml_taildrop_changed(void);
void ml_taildrop_name(char* name, size_t size);
bool ml_taildrop_authorized(void);
uint64_t ml_taildrop_sender(uint32_t ip);
#ifdef __cplusplus
}
#endif
