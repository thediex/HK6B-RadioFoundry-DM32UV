// SPDX-License-Identifier: MIT
// HK6B regression tests for channel-to-Motorola-BP mapping and deferred-apply guard.

#include <stdio.h>
#include <string.h>

#include "radio/hk6b_privacy_kv.h"
#include "radio/hk6b_privacy_map_edit.h"
#include "radio/hk6b_privacy_guard.h"

static unsigned failures;

#define CHECK(expr, name) do { \
    if (!(expr)) { \
        ++failures; \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, name); \
    } \
} while (0)

static void test_parse_valid(void)
{
    const uint8_t raw[] = {
        HK6B_PRIVACY_KV_VERSION, 3,
        1, 0, 1,
        0x00, 0x04, 4,
        0x00, 0x01, 255
    };
    hk6b_privacy_kv_map_t map = {0};

    CHECK(hk6b_privacy_kv_parse(&map, raw, sizeof(raw)), "valid map parses");
    CHECK(map.count == 3, "parsed count");
    CHECK(hk6b_privacy_kv_slot(&map, 1) == 1, "channel 1 maps to slot 1");
    CHECK(hk6b_privacy_kv_slot(&map, 1024) == 4, "channel 1024 maps to slot 4");
    CHECK(hk6b_privacy_kv_slot(&map, 256) == 255, "explicit privacy-off mapping");
    CHECK(hk6b_privacy_kv_slot(&map, 2) == 0, "missing mapping inherits global");
    CHECK(hk6b_privacy_kv_slot(&map, 0) == 0, "channel zero has no mapping");
    CHECK(hk6b_privacy_kv_slot(NULL, 1) == 0, "null map has no mapping");
}

static void test_parse_rejects_malformed(void)
{
    hk6b_privacy_kv_map_t map;
    const uint8_t wrong_version[] = { 2, 0 };
    const uint8_t too_many[] = { 1, 5 };
    const uint8_t short_entry[] = { 1, 1, 1, 0 };
    const uint8_t bad_channel_low[] = { 1, 1, 0, 0, 1 };
    const uint8_t bad_channel_high[] = { 1, 1, 1, 4, 1 };
    const uint8_t bad_slot[] = { 1, 1, 1, 0, 5 };
    const uint8_t duplicate[] = { 1, 2, 7, 0, 1, 7, 0, 2 };

    memset(&map, 0xA5, sizeof(map));
    CHECK(!hk6b_privacy_kv_parse(&map, wrong_version, sizeof(wrong_version)),
          "wrong version rejected");
    CHECK(map.count == 0, "wrong version clears output");

    CHECK(!hk6b_privacy_kv_parse(&map, too_many, sizeof(too_many)),
          "count above maximum rejected");
    CHECK(map.count == 0, "oversized count clears output");

    CHECK(!hk6b_privacy_kv_parse(&map, short_entry, sizeof(short_entry)),
          "truncated entry rejected");
    CHECK(!hk6b_privacy_kv_parse(&map, bad_channel_low, sizeof(bad_channel_low)),
          "channel zero rejected");
    CHECK(!hk6b_privacy_kv_parse(&map, bad_channel_high, sizeof(bad_channel_high)),
          "channel above 1024 rejected");
    CHECK(!hk6b_privacy_kv_parse(&map, bad_slot, sizeof(bad_slot)),
          "invalid slot rejected");
    CHECK(!hk6b_privacy_kv_parse(&map, duplicate, sizeof(duplicate)),
          "duplicate channel rejected");
    CHECK(!hk6b_privacy_kv_parse(&map, NULL, 0), "null data rejected");
    CHECK(!hk6b_privacy_kv_parse(NULL, wrong_version, sizeof(wrong_version)),
          "null output rejected");
}

static void test_map_edit(void)
{
    hk6b_privacy_kv_map_t map = {0};

    CHECK(hk6b_privacy_map_change(&map, 10, 1), "insert slot 1");
    CHECK(hk6b_privacy_map_change(&map, 20, 2), "insert slot 2");
    CHECK(hk6b_privacy_map_change(&map, 30, 255), "insert explicit off");
    CHECK(map.count == 3, "three mappings stored");
    CHECK(hk6b_privacy_kv_slot(&map, 20) == 2, "inserted slot readable");

    CHECK(hk6b_privacy_map_change(&map, 20, 4), "update existing mapping");
    CHECK(map.count == 3 && hk6b_privacy_kv_slot(&map, 20) == 4,
          "update does not add a duplicate");

    CHECK(hk6b_privacy_map_change(&map, 10, 0), "remove mapping with slot zero");
    CHECK(map.count == 2 && hk6b_privacy_kv_slot(&map, 10) == 0,
          "removed mapping inherits global");
    CHECK(map.channel[0] == 20 && map.slot[0] == 4,
          "removal compacts the remaining entries");

    CHECK(hk6b_privacy_map_change(&map, 999, 0),
          "removing absent mapping is harmless");
    CHECK(map.count == 2, "absent removal leaves count unchanged");

    hk6b_privacy_kv_map_t before = map;
    CHECK(!hk6b_privacy_map_change(&map, 0, 1), "channel zero rejected");
    CHECK(!hk6b_privacy_map_change(&map, 1025, 1), "channel above range rejected");
    CHECK(!hk6b_privacy_map_change(&map, 40, 5), "invalid slot rejected");
    CHECK(memcmp(&map, &before, sizeof(map)) == 0,
          "invalid edits leave the input unchanged");

    CHECK(hk6b_privacy_map_change(&map, 40, 1), "insert third mapping");
    CHECK(hk6b_privacy_map_change(&map, 50, 2), "insert fourth mapping");
    before = map;
    CHECK(!hk6b_privacy_map_change(&map, 60, 3), "full map rejects fifth mapping");
    CHECK(memcmp(&map, &before, sizeof(map)) == 0,
          "full-map rejection leaves the input unchanged");

    hk6b_privacy_kv_map_t corrupt = {0};
    corrupt.count = HK6B_PRIVACY_KV_MAX + 1u;
    before = corrupt;
    CHECK(!hk6b_privacy_map_change(&corrupt, 60, 3),
          "corrupt count rejected");
    CHECK(memcmp(&corrupt, &before, sizeof(corrupt)) == 0,
          "corrupt map remains unchanged");
}

static void test_apply_guard(void)
{
    hk6b_privacy_guard_t guard = {
        .radio_idle = true,
        .engine_idle = true,
        .phase_idle = true
    };

    CHECK(hk6b_privacy_can_apply(&guard), "all-idle state permits apply");
    CHECK(!hk6b_privacy_can_apply(NULL), "null guard rejects apply");

#define REJECT_WHEN(field) do { \
    guard.field = true; \
    CHECK(!hk6b_privacy_can_apply(&guard), #field " blocks apply"); \
    guard.field = false; \
} while (0)

    REJECT_WHEN(ptt);
    REJECT_WHEN(dmr_keyed);
    REJECT_WHEN(tx_no_ptt);
    REJECT_WHEN(hotspot);
    REJECT_WHEN(sfr_active);
    REJECT_WHEN(trunk_active);
    REJECT_WHEN(data_busy);
    REJECT_WHEN(roaming);
    REJECT_WHEN(emergency);

#undef REJECT_WHEN

    guard.radio_idle = false;
    CHECK(!hk6b_privacy_can_apply(&guard), "radio must be idle");
    guard.radio_idle = true;
    guard.engine_idle = false;
    CHECK(!hk6b_privacy_can_apply(&guard), "engine must be idle");
    guard.engine_idle = true;
    guard.phase_idle = false;
    CHECK(!hk6b_privacy_can_apply(&guard), "phase must be idle");
}

int main(void)
{
    test_parse_valid();
    test_parse_rejects_malformed();
    test_map_edit();
    test_apply_guard();

    printf("# %s (%u failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
