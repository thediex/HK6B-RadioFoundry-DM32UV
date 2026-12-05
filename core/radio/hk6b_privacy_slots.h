// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Steven Moreno (HK6B)

#ifndef HK6B_PRIVACY_SLOTS_H
#define HK6B_PRIVACY_SLOTS_H

#include <stdbool.h>
#include <stdint.h>
#include "settings/settings.h"

/*
 * Returns:
 *   0     = use the radio-wide privacy configuration
 *   1..4  = use this stored privacy key slot
 *   255   = explicitly disable privacy
 *
 * Only ordinary DMR codeplug channels use overrides.
 */
static inline uint8_t hk6b_privacy_channel_slot(
    const settings_t *settings,
    uint16_t channel_number,
    bool is_dmr,
    bool is_vfo)
{
    if (settings == NULL || !is_dmr || is_vfo ||
        channel_number == 0) {
        return 0;
    }

    for (unsigned i = 0; i < SETTINGS_PRIVACY_KEYS; ++i) {
        if (settings->hk6b_privacy_channel[i] != channel_number) {
            continue;
        }

        uint8_t slot = settings->hk6b_privacy_slot[i];

        if ((slot >= 1 && slot <= SETTINGS_PRIVACY_KEYS) ||
            slot == 255) {
            return slot;
        }
    }

    return 0;
}

#endif