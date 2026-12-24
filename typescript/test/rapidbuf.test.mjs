import assert from "node:assert/strict";
import { MessageChannel } from "node:worker_threads";
import test from "node:test";
import vm from "node:vm";
import * as RapidbufModule from "../dist/index.js";
import {
    ERapidbufStatus,
    FWireMaxBufferSize,
    FWireMaxDepth,
    FWireMaxFieldId,
    Rapidbuf,
    RapidbufError,
    RapidbufReader,
} from "../dist/index.js";
import { buildSample, checkSample } from "./fixture.mjs";

function expectStatus(action, status) {
    assert.throws(action, (error) => error instanceof RapidbufError && error.status() === status);
}

function detachBuffer(ab) {
    const channel = new MessageChannel();
    channel.port1.postMessage(ab, [ab]);
    channel.port1.close();
    channel.port2.close();
}

test("native FlatBuffers values, defaults, versions and wire constants", () => {
    assert.equal(Rapidbuf.abiVersion(), 1);
    assert.equal(Rapidbuf.protoVersion(), 1);
    assert.equal(FWireMaxFieldId, 32764);
    assert.equal(FWireMaxDepth, 64);
    assert.equal(FWireMaxBufferSize, 0x3fffffff);
    assert.equal("kRapidbufNoField" in RapidbufModule, false);
    checkSample(buildSample(true), true);
});

test("typed array reads and errors", () => {
    const data = buildSample(false);
    const reader = Rapidbuf.openReader(data);
    assert.equal("root" in reader, false);
    const doubles = reader.getArray(11);
    assert.equal(reader.arraySize(doubles), 3);
    assert.deepEqual(reader.readFloat64View(doubles), Float64Array.from([1.5, -2.25, 1000]));
    assert.deepEqual(reader.readFloat64Array(doubles), [1.5, -2.25, 1000]);
    expectStatus(() => reader.getArrayObject(doubles, 3), ERapidbufStatus.kOutOfRange);
    expectStatus(() => reader.getObject(999), ERapidbufStatus.kFieldMissing);
    expectStatus(() => reader.getString(999), ERapidbufStatus.kFieldMissing);
    expectStatus(() => reader.getBytes(999), ERapidbufStatus.kFieldMissing);
    assert.equal(reader.getUint32(999), 0);
    expectStatus(() => reader.getUint32(32765), ERapidbufStatus.kOutOfRange);
});

test("builder snapshots byte inputs and normalizes cross-realm Uint8Array, Node Buffer and TypedArrays", () => {
    const builder = Rapidbuf.createBuilder();
    const field = Uint8Array.from([1, 2, 3]);
    const element = Uint8Array.from([4, 5, 6]);
    const crossRealmBytes = vm.runInNewContext("new Uint8Array([7, 8, 9])");
    const nodeBuf = Buffer.from([10, 11]);
    const crossRealmF64 = vm.runInNewContext("new Float64Array([1.25, -2.5])");
    assert.equal(crossRealmBytes instanceof Uint8Array, false);
    assert.equal(crossRealmF64 instanceof Float64Array, false);

    builder.setBytes(0, field);
    builder.beginArray(1);
    builder.addBytes(element);
    builder.addBytes(crossRealmBytes);
    builder.addBytes(nodeBuf);
    builder.endArray();
    builder.setBytes(2, crossRealmBytes);
    builder.setBytes(3, nodeBuf);
    builder.setFloat64Array(4, crossRealmF64);
    builder.setBoolArray(5, [true, false]);
    field[0] = 9;
    element[0] = 9;

    const payload = builder.finish();
    const crossRealmPayload = vm.runInNewContext("new Uint8Array(src)", { src: Array.from(payload) });
    assert.equal(crossRealmPayload instanceof Uint8Array, false);

    for (const input of [crossRealmPayload, Buffer.from(payload)]) {
        const reader = Rapidbuf.openReader(input);
        const b0 = reader.getBytes(0);
        assert.equal(b0.constructor, Uint8Array);
        assert.deepEqual(b0, Uint8Array.from([1, 2, 3]));
        const arr = reader.getArray(1);
        assert.deepEqual(reader.getArrayBytes(arr, 0), Uint8Array.from([4, 5, 6]));
        assert.deepEqual(reader.getArrayBytes(arr, 1), Uint8Array.from([7, 8, 9]));
        assert.deepEqual(reader.getArrayBytes(arr, 2), Uint8Array.from([10, 11]));
        assert.deepEqual(reader.getBytes(2), Uint8Array.from([7, 8, 9]));
        assert.deepEqual(reader.getBytes(3), Uint8Array.from([10, 11]));
        assert.deepEqual(reader.getFloat64Array(4), [1.25, -2.5]);
        assert.equal(reader.getBoolView(5).constructor, Uint8Array);
    }

    /* Cross-realm Node Buffer inside a VM context (mirrors Jest VM sandboxes). */
    const vmCheck = vm.runInNewContext("((buf) => ({ inst: buf instanceof Uint8Array, ctor: buf.constructor.name }))(hostBuf)", {
        hostBuf: Buffer.from(payload),
    });
    assert.equal(vmCheck.inst, false);
    assert.equal(vmCheck.ctor, "Buffer");
});

test("builder rejects invalid IDs, mixed arrays, unclosed containers and excessive depth", () => {
    const builder = Rapidbuf.createBuilder();
    builder.setUint32(0, 1);
    expectStatus(() => builder.setUint32(0, 2), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.setUint32(32765, 1), ERapidbufStatus.kOutOfRange);
    builder.beginArray(1);
    builder.addInt32(1);
    expectStatus(() => builder.addFloat64(1), ERapidbufStatus.kTypeMismatch);
    expectStatus(() => builder.finish(), ERapidbufStatus.kInvalidState);
    builder.endArray();
    expectStatus(() => builder.endObject(), ERapidbufStatus.kInvalidState);

    const deep = Rapidbuf.createBuilder();
    for (let i = 0; i < 63; ++i) deep.beginObject(1);
    expectStatus(() => deep.beginObject(1), ERapidbufStatus.kOutOfRange);
});

function probeReader(reader) {
    try { reader.has(0); } catch (e) { assert.ok(e instanceof RapidbufError); }
    try { reader.getBool(0); } catch (e) { assert.ok(e instanceof RapidbufError); }
    try { reader.getInt32(1); } catch (e) { assert.ok(e instanceof RapidbufError); }
    try { reader.getUint32(2); } catch (e) { assert.ok(e instanceof RapidbufError); }
    try { reader.getInt64(3); } catch (e) { assert.ok(e instanceof RapidbufError); }
    try { reader.getUint64(4); } catch (e) { assert.ok(e instanceof RapidbufError); }
    try { reader.getFloat32(5); } catch (e) { assert.ok(e instanceof RapidbufError); }
    try { reader.getFloat64(6); } catch (e) { assert.ok(e instanceof RapidbufError); }
    try { reader.getString(7); } catch (e) { assert.ok(e instanceof RapidbufError); }
    try { reader.getBytes(8); } catch (e) { assert.ok(e instanceof RapidbufError); }
    try {
        const obj = reader.getObject(9);
        reader.has(obj, 0);
        reader.getString(obj, 0);
        reader.getInt32(obj, 1);
    } catch (e) { assert.ok(e instanceof RapidbufError); }
    try {
        const arr = reader.getArray(10);
        reader.arraySize(arr);
        reader.readInt32View(arr);
        reader.getArrayString(arr, 0);
        reader.getArrayBytes(arr, 0);
        const child = reader.getArrayObject(arr, 0);
        reader.getInt32(child, 0);
    } catch (e) { assert.ok(e instanceof RapidbufError); }
}

test("malformed root and nested tables never escape raw runtime errors", () => {
    const source = buildSample(false);
    for (let size = 0; size < source.length; ++size) {
        try {
            const reader = Rapidbuf.openReader(source.subarray(0, size));
            probeReader(reader);
        } catch (error) { assert.ok(error instanceof RapidbufError); }
    }
    const changed = new Uint8Array(source.length);
    for (let i = 0; i < source.length; ++i) {
        for (const mask of [0x01, 0x7f, 0x80, 0xff]) {
            changed.set(source);
            changed[i] ^= mask;
            try {
                const reader = Rapidbuf.openReader(changed);
                probeReader(reader);
            } catch (error) { assert.ok(error instanceof RapidbufError); }
        }
    }
});

test("builder and reader reset reuse without cross-contamination or failed-reset retention", () => {
    const builder = Rapidbuf.createBuilder();
    const reader = Rapidbuf.openReader(buildSample(false));

    for (let round = 0; round < 3; ++round) {
        builder.reset();
        builder.setInt32(0, 100 + round);
        builder.setString(1, round === 0 ? "" : `msg-${round}`);
        builder.setInt32Array(2, [round, round + 1]);
        const bytes = builder.finish();

        reader.reset(bytes);
        assert.equal(reader.getInt32(0), 100 + round);
        assert.equal(reader.getString(1), round === 0 ? "" : `msg-${round}`);
        assert.deepEqual(reader.readInt32View(reader.getArray(2)), Int32Array.from([round, round + 1]));
    }

    class InspectReader extends RapidbufReader {
        static openInspect(data) { return new InspectReader(data); }
        retainedSize() { return this.rawBytes().buffer.byteLength; }
    }
    const inspect = InspectReader.openInspect(buildSample(false));
    const badHuge = new Uint8Array(4096);
    expectStatus(() => inspect.reset(badHuge), ERapidbufStatus.kInvalidBuffer);
    assert.equal(inspect.retainedSize(), 0);
});

test("finishView zero-copy view and direct scalar get*Array readers", () => {
    const builder = Rapidbuf.createBuilder();
    builder.setString(0, "中文UTF8-hello");
    builder.beginArray(1).addInt32(-42).addInt32(0).addInt32(256).endArray();
    builder.beginArray(2).addUint32(0).addUint32(0xffffffff).endArray();
    builder.beginArray(3).addBool(true).addBool(false).addBool(true).endArray();
    builder.beginArray(4).addFloat64(1.25).addFloat64(-3.5).endArray();

    const view = builder.finishView();
    expectStatus(() => builder.finishView(), ERapidbufStatus.kInvalidState);
    expectStatus(() => builder.finish(), ERapidbufStatus.kInvalidState);

    const reader = Rapidbuf.openReader(view);
    assert.equal(reader.getString(0), "中文UTF8-hello");
    assert.deepEqual(reader.getInt32Array(1), [-42, 0, 256]);
    assert.deepEqual(reader.getUint32Array(2), [0, 0xffffffff]);
    assert.deepEqual(reader.getBoolArray(3), [true, false, true]);
    assert.deepEqual(reader.getFloat64Array(4), [1.25, -3.5]);
    assert.deepEqual(reader.getInt32Array(99), []);
    assert.deepEqual(reader.getUint32Array(99), []);
    assert.deepEqual(reader.getBoolArray(99), []);
    assert.deepEqual(reader.getFloat64Array(99), []);
});

test("one-step set*Array builders and full get*Array / read*Array readers", () => {
    const builder = Rapidbuf.createBuilder();
    builder.setBoolArray(0, [true, false]);
    builder.setInt32Array(1, [-1, 2]);
    builder.setUint32Array(2, [3, 4]);
    builder.setInt64Array(3, [-10n, 20n]);
    builder.setUint64Array(4, [30n, 40n]);
    builder.setFloat32Array(5, [1.5, -2.25]);
    builder.setFloat64Array(6, [3.125, -4.5]);
    builder.setStringArray(7, ["alpha", "beta"]);
    builder.setBytesArray(8, [new Uint8Array([1, 2]), new Uint8Array([9])]);

    const reader = Rapidbuf.openReader(builder.finish());
    assert.deepEqual(reader.getBoolArray(0), [true, false]);
    assert.deepEqual(reader.getInt32Array(1), [-1, 2]);
    assert.deepEqual(reader.getUint32Array(2), [3, 4]);
    assert.deepEqual(reader.getInt64Array(3), [-10n, 20n]);
    assert.deepEqual(reader.getUint64Array(4), [30n, 40n]);
    assert.deepEqual(reader.getFloat32Array(5), [1.5, -2.25]);
    assert.deepEqual(reader.getFloat64Array(6), [3.125, -4.5]);
    assert.deepEqual(reader.getStringArray(7), ["alpha", "beta"]);
    assert.deepEqual(reader.getBytesArray(8), [new Uint8Array([1, 2]), new Uint8Array([9])]);
    assert.deepEqual(reader.readStringArray(reader.getArray(7)), ["alpha", "beta"]);
    assert.deepEqual(reader.readBytesArray(reader.getArray(8)), [new Uint8Array([1, 2]), new Uint8Array([9])]);
    assert.deepEqual(reader.getInt64Array(99), []);
    assert.deepEqual(reader.getUint64Array(99), []);
    assert.deepEqual(reader.getFloat32Array(99), []);
    assert.deepEqual(reader.getStringArray(99), []);
    assert.deepEqual(reader.getBytesArray(99), []);
});

test("TypedArray fast-path matches plain arrays including subarrays with byteOffset", () => {
    const f64Raw = Float64Array.from([-99, 1.5, -2.25, 3.75, 4.125, 5.5, 99]);
    const f64Sub = f64Raw.subarray(1, 6);
    const i32Sub = Int32Array.from([0, -10, 20, -30, 40, 50]).subarray(1, 5);
    const u32Sub = Uint32Array.from([0, 1, 2, 3, 0xffffffff]).subarray(1, 5);
    const f32Sub = Float32Array.from([0, 1.25, -2.5, 3.5, 4.75]).subarray(1, 5);
    const i64Sub = BigInt64Array.from([0n, -10n, 20n, -30n, 40n]).subarray(1, 5);
    const u64Sub = BigUint64Array.from([0n, 10n, 20n, 30n, 40n]).subarray(1, 5);

    const bTyped = Rapidbuf.createBuilder();
    bTyped.setInt32Array(0, i32Sub);
    bTyped.setUint32Array(1, u32Sub);
    bTyped.setInt64Array(2, i64Sub);
    bTyped.setUint64Array(3, u64Sub);
    bTyped.setFloat32Array(4, f32Sub);
    bTyped.setFloat64Array(5, f64Sub);
    bTyped.setFloat64Array(6, f64Sub.subarray(0, 3));
    bTyped.setFloat64Array(7, new Float64Array(0));

    const bPlain = Rapidbuf.createBuilder();
    bPlain.setInt32Array(0, Array.from(i32Sub));
    bPlain.setUint32Array(1, Array.from(u32Sub));
    bPlain.setInt64Array(2, Array.from(i64Sub));
    bPlain.setUint64Array(3, Array.from(u64Sub));
    bPlain.setFloat32Array(4, Array.from(f32Sub));
    bPlain.setFloat64Array(5, Array.from(f64Sub));
    bPlain.setFloat64Array(6, Array.from(f64Sub.subarray(0, 3)));
    bPlain.setFloat64Array(7, []);

    const bytesTyped = bTyped.finish();
    const bytesPlain = bPlain.finish();
    assert.deepEqual(bytesTyped, bytesPlain);

    const reader = Rapidbuf.openReader(bytesTyped);
    assert.deepEqual(reader.getInt32Array(0), Array.from(i32Sub));
    assert.deepEqual(reader.getUint32Array(1), Array.from(u32Sub));
    assert.deepEqual(reader.getInt64Array(2), Array.from(i64Sub));
    assert.deepEqual(reader.getUint64Array(3), Array.from(u64Sub));
    assert.deepEqual(reader.getFloat32Array(4), Array.from(f32Sub));
    assert.deepEqual(reader.getFloat64Array(5), Array.from(f64Sub));
    assert.deepEqual(reader.getFloat64Array(6), Array.from(f64Sub.subarray(0, 3)));
    assert.deepEqual(reader.getFloat64Array(7), []);
});

test("error name, 2D nested arrays, object-only set*Array guard, ASCII fast path, and >64 KiB sticky overflow", () => {
    const err = new RapidbufError(ERapidbufStatus.kOutOfRange, "test");
    assert.equal(err.name, "RapidbufError");

    const builder = Rapidbuf.createBuilder();
    expectStatus(() => builder.beginObject(), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.beginArray(), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.beginObject(undefined), ERapidbufStatus.kOutOfRange);
    expectStatus(() => builder.beginObject(0xffffffff), ERapidbufStatus.kOutOfRange);
    builder.beginArray(0);
    expectStatus(() => builder.beginObject(0), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.beginObject(undefined), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.beginObject(0xffffffff), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.beginArray(0), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.beginArray(undefined), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.setInt32Array(0, [1]), ERapidbufStatus.kInvalidState);
    expectStatus(() => builder.setInt32Array(0xffffffff, [1]), ERapidbufStatus.kInvalidState);
    builder.beginArray().addFloat64(1.5).addFloat64(2.5).endArray();
    builder.beginArray().addFloat64(3.5).addFloat64(4.5).addFloat64(5.5).endArray();
    builder.endArray();
    builder.setString(1, "short-ascii-token");
    builder.setString(2, "a".repeat(80));
    builder.setString(3, "中文测试-utf8-✓");
    const reader = Rapidbuf.openReader(builder.finish());
    const outer = reader.getArray(0);
    assert.deepEqual(reader.readFloat64View(reader.getArrayArray(outer, 0)), Float64Array.from([1.5, 2.5]));
    assert.deepEqual(reader.readFloat64View(reader.getArrayArray(outer, 1)), Float64Array.from([3.5, 4.5, 5.5]));
    assert.equal(reader.getString(1), "short-ascii-token");
    assert.equal(reader.getString(2), "a".repeat(80));
    assert.equal(reader.getString(3), "中文测试-utf8-✓");

    const huge = Rapidbuf.createBuilder();
    for (let i = 0; i < 8192; ++i) huge.setFloat64(i, 1.0);
    expectStatus(() => huge.finish(), ERapidbufStatus.kOutOfRange);
    /* Second finish() after mid-write overflow must fail closed with kInvalidState until reset(). */
    expectStatus(() => huge.finish(), ERapidbufStatus.kInvalidState);
    huge.reset();
    huge.setInt32(0, 7);
    assert.equal(Rapidbuf.openReader(huge.finish()).getInt32(0), 7);

    const deepReset = Rapidbuf.createBuilder();
    for (let i = 0; i < 40; ++i) deepReset.beginObject(1);
    deepReset.beginArray(2).addInt32(1).addInt32(2).addInt32(3).addInt32(4);
    deepReset.reset();
    deepReset.setInt32(0, 42);
    assert.equal(Rapidbuf.openReader(deepReset.finish()).getInt32(0), 42);
});

test("defensive validation: non-ArrayLike inputs, detached ArrayBuffers, SharedArrayBuffer, undefined 2-arg and corrupt vtables", () => {
    const builder = Rapidbuf.createBuilder();
    expectStatus(() => builder.setBool(0, "false"), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.setInt32Array(0, null), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.setInt32Array(0, undefined), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.setInt32Array(0, "123"), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.setInt32Array(0, new Set([1, 2, 3])), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.setInt32Array(0, new ArrayBuffer(12)), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.setInt32Array(0, { length: -1 }), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.setInt32Array(0, { length: 1.5 }), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.setInt32Array(0, { length: NaN }), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => builder.setFloat64Array(0, { length: 0x10000000 }), ERapidbufStatus.kOutOfRange);
    expectStatus(() => builder.setBoolArray(0, ["not-a-bool"]), ERapidbufStatus.kInvalidArgument);

    /* Detached ArrayBuffer views must fail deterministically rather than silently writing empty payloads. */
    const ab1 = new ArrayBuffer(16);
    const detachedU8 = new Uint8Array(ab1);
    detachBuffer(ab1);
    expectStatus(() => builder.setBytes(0, detachedU8), ERapidbufStatus.kInvalidArgument);
    expectStatus(() => Rapidbuf.openReader(detachedU8), ERapidbufStatus.kInvalidBuffer);

    const ab2 = new ArrayBuffer(16);
    const detachedF64 = new Float64Array(ab2);
    detachBuffer(ab2);
    expectStatus(() => builder.setFloat64Array(0, detachedF64), ERapidbufStatus.kInvalidArgument);

    /* Empty non-detached ArrayBuffer views remain valid. */
    builder.setBytes(0, new Uint8Array(new ArrayBuffer(0)));
    builder.setFloat64Array(1, new Float64Array(new ArrayBuffer(0)));
    builder.beginObject(2).setInt32(0, 99).endObject();
    builder.setString(3, "SharedArrayBuffer-中文-payload-" + "x".repeat(60));
    const validBytes = builder.finish();

    /* SharedArrayBuffer-backed Uint8Array must decode UTF-8 and borrow aligned views cleanly. */
    const sab = new SharedArrayBuffer(validBytes.byteLength);
    const sabView = new Uint8Array(sab);
    sabView.set(validBytes);
    const sabReader = Rapidbuf.openReader(sabView);
    assert.deepEqual(sabReader.getBytes(0), new Uint8Array(0));
    assert.deepEqual(sabReader.getFloat64Array(1), []);
    const child = sabReader.getObject(2);
    assert.equal(sabReader.getInt32(child, 0), 99);
    assert.equal(sabReader.getString(3), "SharedArrayBuffer-中文-payload-" + "x".repeat(60));

    /* 2-arg reader methods with undefined fieldId must throw kOutOfRange instead of falling back to root. */
    expectStatus(() => sabReader.has(child, undefined), ERapidbufStatus.kOutOfRange);
    expectStatus(() => sabReader.getInt32(child, undefined), ERapidbufStatus.kOutOfRange);
    expectStatus(() => sabReader.getString(child, undefined), ERapidbufStatus.kOutOfRange);

    /* Corrupted vtable slot offsets (< 4 overlapping soffset_t or exceeding objectSize) must throw kInvalidBuffer. */
    const corruptOverlap = Uint8Array.from([
        12, 0, 0, 0, // root table at 12
        6, 0,        // vtableSize = 6 (1 slot)
        8, 0,        // objectSize = 8
        2, 0,        // slot 0 = 2 (invalid: overlaps soffset_t header [0..3])
        0, 0,        // padding
        8, 0, 0, 0,  // soffset = 8 -> vtable at 4
        42, 0, 0, 0, // inline data
    ]);
    const rOverlap = Rapidbuf.openReader(corruptOverlap);
    expectStatus(() => rOverlap.has(0), ERapidbufStatus.kInvalidBuffer);
    expectStatus(() => rOverlap.getInt32(0), ERapidbufStatus.kInvalidBuffer);

    const corruptPastObject = Uint8Array.from([
        12, 0, 0, 0, // root table at 12
        6, 0,        // vtableSize = 6
        8, 0,        // objectSize = 8
        6, 0,        // slot 0 = 6 (6 + 4 = 10 > objectSize 8)
        0, 0,
        8, 0, 0, 0,
        1, 2, 3, 4,
        5, 6, 7, 8,  // extra trailing bytes in buffer, but outside table's declared objectSize
    ]);
    const rPast = Rapidbuf.openReader(corruptPastObject);
    expectStatus(() => rPast.getInt32(0), ERapidbufStatus.kInvalidBuffer);

    /* Vtable hash deduplication across >100 distinct schemas + duplicates (exercises hash bucket rehash & reset). */
    const hetBuilder = Rapidbuf.createBuilder();
    for (let round = 0; round < 2; ++round) {
        hetBuilder.reset();
        hetBuilder.beginArray(0);
        for (let i = 0; i < 240; ++i) {
            const f1 = 1 + (i % 13);
            const f2 = 20 + (Math.trunc(i / 13) % 11);
            hetBuilder.beginObject().setInt32(0, i + round).setInt32(f1, i * 2).setInt32(f2, i * 3).endObject();
        }
        hetBuilder.endArray();
        const hetReader = Rapidbuf.openReader(hetBuilder.finish());
        const arr = hetReader.getArray(0);
        assert.equal(hetReader.arraySize(arr), 240);
        for (let i = 0; i < 240; ++i) {
            const item = hetReader.getArrayObject(arr, i);
            const f1 = 1 + (i % 13);
            const f2 = 20 + (Math.trunc(i / 13) % 11);
            assert.equal(hetReader.getInt32(item, 0), i + round);
            assert.equal(hetReader.getInt32(item, f1), i * 2);
            assert.equal(hetReader.getInt32(item, f2), i * 3);
        }
    }
});
