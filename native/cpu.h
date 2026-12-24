#pragma once
#ifdef __cplusplus
extern "C" {
#endif
// 0 = restore the original range, positive values are kHz, -1 queries.
int cpu_policy(const char *directory, const char *snapshot, int request);
#ifdef __cplusplus
}
#endif
