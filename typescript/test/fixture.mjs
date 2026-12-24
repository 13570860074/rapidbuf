import assert from "node:assert/strict";
import { Rapidbuf } from "../dist/index.js";

export function buildSample(sparse = true) {
    const builder = Rapidbuf.createBuilder();
    builder.setUint32(0, 17);
    builder.setBool(1, false);
    builder.setInt32(2, -1234567);
    builder.setUint32(3, 42);
    builder.setInt64(4, -8000000000n);
    builder.setUint64(5, 15000000000n);
    builder.setFloat32(6, 1.25);
    builder.setFloat64(7, -123.5);
    builder.setString(8, "a\0b");
    builder.setString(9, "");
    builder.setBytes(10, Uint8Array.from([0, 1, 2, 255]));

    builder.setFloat64Array(11, [1.5, -2.25, 1000]);
    builder.setInt32Array(12, [-1, 0, 1]);
    builder.beginArray(13).endArray();
    builder.setFloat64Array(14, []);
    builder.setBoolArray(15, [true, false, true]);
    builder.setInt64Array(16, [-9223372036854775808n, 4n]);
    builder.setUint64Array(17, [0n, 18446744073709551615n]);
    builder.setFloat32Array(18, [-0, 2.5]);

    builder.beginObject(20);
    builder.setString(100, "nested");
    builder.beginArray(101);
    builder.beginObject();
    builder.setInt32(1, 777);
    builder.endObject();
    builder.endArray();
    builder.endObject();

    builder.setStringArray(30, ["first", "", "a\0b"]);
    builder.setBytesArray(31, [Uint8Array.from([0, 1, 2, 255]), new Uint8Array()]);
    builder.beginArray(32);
    builder.beginArray().addInt32(1).addInt32(2).endArray();
    builder.beginArray().addInt32(3).endArray();
    builder.endArray();

    builder.setInt32(41, 0);
    builder.setUint32(42, 0);
    builder.setInt64(43, 0n);
    builder.setUint64(44, 0n);
    builder.setFloat32(45, 0);
    builder.setFloat64(46, 0);
    if (sparse) builder.setUint32(32764, 1234);
    return builder.finish();
}

export function checkSample(data, sparse = true) {
    const reader = Rapidbuf.openReader(data);
    assert.equal(reader.getUint32(0), 17);
    assert.equal(reader.getBool(1), false);
    assert.equal(reader.has(1), true);
    assert.equal(reader.getInt32(2), -1234567);
    assert.equal(reader.getUint32(3), 42);
    assert.equal(reader.getInt64(4), -8000000000n);
    assert.equal(reader.getUint64(5), 15000000000n);
    assert.equal(reader.getFloat32(6), 1.25);
    assert.equal(reader.getFloat64(7), -123.5);
    assert.equal(reader.getString(8), "a\0b");
    assert.equal(reader.getString(9), "");
    assert.equal(reader.has(9), true);
    assert.deepEqual(reader.getBytes(10), Uint8Array.from([0, 1, 2, 255]));

    assert.deepEqual(reader.getFloat64View(11), Float64Array.from([1.5, -2.25, 1000]));
    assert.deepEqual(reader.getInt32View(12), Int32Array.from([-1, 0, 1]));
    assert.equal(reader.arraySize(reader.getArray(13)), 0);
    assert.deepEqual(reader.getFloat64View(14), new Float64Array());
    assert.deepEqual(reader.getBoolView(15), Uint8Array.from([1, 0, 1]));
    assert.deepEqual(reader.getInt64View(16), BigInt64Array.from([-9223372036854775808n, 4n]));
    assert.deepEqual(reader.getUint64View(17), BigUint64Array.from([0n, 18446744073709551615n]));
    assert.deepEqual(reader.getFloat32View(18), Float32Array.from([-0, 2.5]));

    const child = reader.getObject(20);
    assert.equal(reader.getString(child, 100), "nested");
    const objects = reader.getArray(child, 101);
    const item = reader.getArrayObject(objects, 0);
    assert.equal(reader.getInt32(item, 1), 777);
    assert.deepEqual(reader.getStringArray(30), ["first", "", "a\0b"]);
    assert.deepEqual(reader.getBytesArray(31), [Uint8Array.from([0, 1, 2, 255]), new Uint8Array()]);
    const nested = reader.getArray(32);
    const first = reader.getArrayArray(nested, 0);
    const second = reader.getArrayArray(nested, 1);
    assert.deepEqual(reader.readInt32View(first), Int32Array.from([1, 2]));
    assert.deepEqual(reader.readInt32View(second), Int32Array.from([3]));
    assert.deepEqual(reader.readInt32Array(first), [1, 2]);
    assert.deepEqual(reader.readInt32Array(second), [3]);

    for (const id of [41, 42, 43, 44, 45, 46]) assert.equal(reader.has(id), true);
    assert.equal(reader.getInt32(999), 0);
    assert.equal(reader.getInt32(41), 0);
    assert.equal(reader.getUint32(42), 0);
    assert.equal(reader.getInt64(43), 0n);
    assert.equal(reader.getUint64(44), 0n);
    assert.equal(reader.getFloat32(45), 0);
    assert.equal(reader.getFloat64(46), 0);
    assert.equal(reader.has(999), false);
    if (sparse) assert.equal(reader.getUint32(32764), 1234);
}
