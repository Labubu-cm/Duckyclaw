/**
 * @file duckyclaw_seed.h
 * @brief Default seed files for DuckyHome smart-home agent
 * @version 0.1
 * @date 2026-06-24
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#ifndef DUCKYCLAW_SEED_H
#define DUCKYCLAW_SEED_H

#include "tuya_cloud_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Write DuckyHome default config, memory, and skill files if missing
 * @return OPRT_OK on success, error code on failure
 * @note Call after tool_files_fs_init(). Upgrades generic SOUL/USER placeholders.
 */
OPERATE_RET duckyclaw_seed_defaults(void);

#ifdef __cplusplus
}
#endif

#endif /* DUCKYCLAW_SEED_H */
