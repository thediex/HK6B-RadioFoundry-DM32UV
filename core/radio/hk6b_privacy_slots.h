#ifndef HK6B_PRIVACY_SLOTS_H
#define HK6B_PRIVACY_SLOTS_H

#include <stdbool.h>
#include <stdint.h>

#include "settings/settings.h"

/*
 * HK6B V05: resolve a channel's explicit privacy-slot override.
 *
 * Return values:
 *   0   no valid channel override; caller keeps global privacy
 *   1..SETTINGS_PRIVACY_KEYS  use the corresponding stored key slot
 *   255 explicit privacy OFF for this channel
 *
 * This helper is read-only. VFO and non-DMR contexts deliberately retain
 * their existing global/default behavior.
 */
static inline uint8_t hk6b_privacy_channel_slot(
    const settings_t *settings,
    uint16_t channel_number,
    bool is_dmr,
    bool is_vfo)
{
    if (settings == NULL || !is_dmr || is_vfo ||
        channel_number == 0u) {
        return 0u;
    }

    for (unsigned i = 0; i < SETTINGS_PRIVACY_KEYS; ++i) {
        if (settings->hk6b_privacy_channel[i] != channel_number) {
            continue;
        }

        uint8_t slot = settings->hk6b_privacy_slot[i];

        if ((slot >= 1u && slot <= SETTINGS_PRIVACY_KEYS) ||
            slot == 255u) {
            return slot;
        }

        /* An invalid explicit value must not override global privacy. */
        return 0u;
    }

    return 0u;
}

#endif
