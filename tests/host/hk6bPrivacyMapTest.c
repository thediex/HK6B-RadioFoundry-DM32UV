// SPDX-License-Identifier: MIT
// HK6B regression tests for channel-to-Motorola-BP mapping and deferred-apply guard.

#include <stdio.h>
#include <string.h>

#include "radio/hk6b_privacy_kv.h"
#include "radio/hk6b_privacy_cache.h"
#include "radio/hk6b_privacy_slots.h"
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


static uint8_t fake_record[HK6B_PRIVACY_KV_SIZE + 1u];
static int fake_record_len = -1;
static unsigned fake_reads;

static int fake_reader(uint16_t key, void *buffer, uint16_t capacity)
{
    ++fake_reads;
    if (key != HK6B_PRIVACY_KV_KEY || fake_record_len < 0 ||
        (unsigned)fake_record_len > capacity) {
        return -1;
    }
    memcpy(buffer, fake_record, (size_t)fake_record_len);
    return fake_record_len;
}


static void test_settings_slot_resolver(void)
{
    static settings_t settings;
    memset(&settings, 0, sizeof(settings));

    settings.hk6b_privacy_channel[0] = 12;
    settings.hk6b_privacy_slot[0] = 3;
    settings.hk6b_privacy_channel[1] = 44;
    settings.hk6b_privacy_slot[1] = 255;
    settings.hk6b_privacy_channel[2] = 55;
    settings.hk6b_privacy_slot[2] = 9;

    CHECK(hk6b_privacy_channel_slot(&settings, 12, true, false) == 3,
          "settings resolver returns configured key slot");
    CHECK(hk6b_privacy_channel_slot(&settings, 44, true, false) == 255,
          "settings resolver returns explicit privacy off");
    CHECK(hk6b_privacy_channel_slot(&settings, 55, true, false) == 0,
          "invalid configured slot does not override global");
    CHECK(hk6b_privacy_channel_slot(&settings, 99, true, false) == 0,
          "unmapped channel inherits global");
    CHECK(hk6b_privacy_channel_slot(&settings, 12, false, false) == 0,
          "non-DMR context ignores channel override");
    CHECK(hk6b_privacy_channel_slot(&settings, 12, true, true) == 0,
          "VFO context ignores channel override");
    CHECK(hk6b_privacy_channel_slot(&settings, 0, true, false) == 0,
          "channel zero is unused");
    CHECK(hk6b_privacy_channel_slot(NULL, 12, true, false) == 0,
          "null settings are safe");
}

static void test_cache(void)
{
    hk6b_privacy_cache_t cache = {0};
    const uint8_t valid[] = { 1, 1, 12, 0, 3 };
    memcpy(fake_record, valid, sizeof(valid));
    fake_record_len = sizeof(valid);
    fake_reads = 0;

    CHECK(hk6b_privacy_cache_refresh(&cache, 7, fake_reader),
          "cache loads a valid record");
    CHECK(cache.initialized && cache.valid && !cache.malformed,
          "cache validity flags");
    CHECK(cache.serial == 7 && fake_reads == 1,
          "cache stores serial and reads once");
    CHECK(hk6b_privacy_cache_slot(&cache, 12) == 3,
          "cache resolves channel slot");

    CHECK(hk6b_privacy_cache_refresh(&cache, 7, fake_reader),
          "same serial reuses valid cache");
    CHECK(fake_reads == 1, "same serial does not reread storage");

    const uint8_t malformed[] = { 1, 1, 12, 0, 9 };
    memcpy(fake_record, malformed, sizeof(malformed));
    fake_record_len = sizeof(malformed);
    CHECK(!hk6b_privacy_cache_refresh(&cache, 8, fake_reader),
          "new serial refresh rejects malformed record");
    CHECK(cache.initialized && !cache.valid && cache.malformed,
          "malformed cache state is explicit");
    CHECK(hk6b_privacy_cache_slot(&cache, 12) == 255,
          "malformed cache fails closed with explicit-off sentinel");

    fake_record_len = -1;
    CHECK(!hk6b_privacy_cache_refresh(&cache, 9, fake_reader),
          "missing storage record is not valid");
    CHECK(!cache.valid && !cache.malformed,
          "missing record is distinct from malformed record");
    CHECK(hk6b_privacy_cache_slot(&cache, 12) == 0,
          "missing record falls back to global");

    hk6b_privacy_cache_reset(&cache);
    CHECK(!cache.initialized && !cache.valid && !cache.malformed &&
          cache.map.count == 0, "cache reset clears its snapshot");
    CHECK(!hk6b_privacy_cache_refresh(NULL, 1, fake_reader),
          "null cache refresh rejected");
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
    test_settings_slot_resolver();
    test_cache();
    test_apply_guard();

    printf("# %s (%u failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
