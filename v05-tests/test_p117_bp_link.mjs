// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Steven Moreno (HK6B)
// HK6B P117 – isolated protocol tests with fake link; no physical radio touched.
import assert from "node:assert/strict";
import { readBpKeys, writeBpKey } from "../site/static/js/codeplug/hk6b_bp_link.js";
let slots = [150, 120, 0, 255];
const link = { async request(cmd, request) {
    assert.equal(cmd, 0x27);
    if (request[0] === 1) {
        const data = new Uint8Array(12);
        slots.forEach((key, i) => { data[i * 3] = key ? 1 : 0; data[i * 3 + 1] = key; });
        return data;
    }
    if (request[0] === 2) {
        assert.equal(request.length, 3);
        slots[request[1] - 1] = request[2];
        return new Uint8Array();
    }
    throw new Error("Unknown operation");
} };
const initial = await readBpKeys(link);
assert.deepEqual(initial.map(x => x.key), [150, 120, 0, 255]);
assert.equal(initial.every(x => x.valid), true);
await writeBpKey(link, 2, 121);
assert.deepEqual((await readBpKeys(link)).map(x => x.key), [150, 121, 0, 255]);
await writeBpKey(link, 2, 120);
await writeBpKey(link, 4, 0);
assert.deepEqual((await readBpKeys(link)).map(x => x.key), [150, 120, 0, 0]);
for (const [slot, key] of [[0, 150], [5, 150], [1, -1], [1, 256], [2, 1.5]]) {
    await assert.rejects(writeBpKey(link, slot, key), RangeError);
}
await assert.rejects(readBpKeys({ request: async () => new Uint8Array(2) }), /expected 12 BP bytes/);
console.log("HK6B P117 BP serial protocol tests PASSED");
