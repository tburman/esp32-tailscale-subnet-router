/* Host stub of microlink's Kconfig defaults (external/microlink ships the
 * real one; it is a submodule and out of scope for this harness).
 *
 * 16 is microlink's documented default for CONFIG_ML_MAX_PEERS
 * (ml_config_override.h in the submodule, range 1..64).
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#ifndef CONFIG_ML_MAX_PEERS
#define CONFIG_ML_MAX_PEERS 16
#endif
