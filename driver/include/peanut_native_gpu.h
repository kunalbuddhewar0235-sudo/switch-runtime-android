#ifndef PEANUT_NATIVE_GPU_H
#define PEANUT_NATIVE_GPU_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PEANUT_GPU_ABI_VERSION 1u

typedef struct peanut_gpu_driver_info {
    uint32_t abi_version;
    uint32_t struct_size;
    uint32_t status;
    uint32_t reserved;
} peanut_gpu_driver_info;

enum peanut_gpu_status {
    PEANUT_GPU_OK = 0,
    PEANUT_GPU_INVALID_ARGUMENT = 1,
    PEANUT_GPU_ABI_MISMATCH = 2,
    PEANUT_GPU_BACKEND_UNAVAILABLE = 3
};

/* Bootstrap diagnostics only; this is not a Vulkan ICD. */
const char *peanut_gpu_driver_name(void);
uint32_t peanut_gpu_abi_version(void);

/*
 * out may be NULL. Otherwise, when out_size is sufficient, it must point to
 * aligned writable storage for one peanut_gpu_driver_info.
 */
uint32_t peanut_gpu_get_info(peanut_gpu_driver_info *out, uint32_t out_size);

#ifdef __cplusplus
}
#endif

#endif
