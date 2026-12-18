#ifndef PEANUT_NATIVE_GPU_H
#define PEANUT_NATIVE_GPU_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Returns ABI version encoded as 0xMMMMmmmm. Current version: 0x00010000. */
uint32_t peanut_native_gpu_abi_version(void);

/*
 * Returns the nanosecond period for supported native title rates (30 or 60).
 * Returns 0 for unsupported values. This function does not impose a frame
 * rate; the caller supplies the game's requested rate.
 */
uint64_t peanut_native_gpu_frame_period_ns(uint32_t native_fps);

#ifdef __cplusplus
}
#endif

#endif /* PEANUT_NATIVE_GPU_H */
