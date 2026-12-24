/**
 * Stack-based streaming FlatBuffers binary builder:
 * - Automatically opens the root object on creation and reset();
 * - Encodes strings, byte vectors, and typed scalar arrays directly into a reverse FlatBuffers buffer
 *   without constructing intermediate DOM node trees;
 * - Byte-for-byte compatible with the native Rapidbuf implementation on little-endian hosts.
 */
import {
    ERapidbufStatus,
    RapidbufError,
} from "./types.js";
import {
    FWireMaxBufferSize,
    FWireMaxDepth,
    FWireMaxFieldId,
    g_scratchF32,
    g_scratchF64,
    g_scratchI32,
    g_scratchI64,
    g_scratchU64,
    isDetachedView,
    isTypedArrayView,
    toLocalUint8Array,
    utf8Encode,
} from "./wire.js";

/** Internal build-time value tag (never written to the wire buffer). */
const enum EBuildType {
    kBool,
    kInt32,
    kUint32,
    kInt64,
    kUint64,
    kFloat32,
    kFloat64,
    kString,
    kBytes,
    kObject,
    kArray,
}

/** Pending scalar value or 32-bit wire offset stored inside an active stack frame. */
type BuildValue = number | bigint;

/** Reusable container build frame (object frames use field*, array frames use array*). */
interface IBuildFrame {
    type: EBuildType.kObject | EBuildType.kArray;
    fieldId: number;
    fieldCount: number;
    fieldCap: number;
    fieldIds: Int32Array;
    fieldTypes: Uint8Array;
    fieldNumbers: Float64Array;
    fieldBigInts: bigint[];
    arrayElementType: EBuildType | null;
    arrayValues: BuildValue[];
}

/** Internal sentinel for frames without a parent object field ID (root object and array elements). */
const kNoField = -1;
const kInitialBufferCapacity = 512;
const kMaxRetainedBufferCapacity = 4 * 1024 * 1024;
const kInitialVtableSlots = 64;
const kMaxRetainedVtableSlots = 512;
const kInitialVtableBuckets = 64;
const kMaxRetainedVtableBuckets = 1024;
const kInitialFrameFields = 32;
const kMaxRetainedFrameArray = 4096;
const kMaxRetainedDepth = 32;

function createFrame(type: EBuildType.kObject | EBuildType.kArray, fieldId: number): IBuildFrame {
    return {
        type,
        fieldId,
        fieldCount: 0,
        fieldCap: kInitialFrameFields,
        fieldIds: new Int32Array(kInitialFrameFields),
        fieldTypes: new Uint8Array(kInitialFrameFields),
        fieldNumbers: new Float64Array(kInitialFrameFields),
        fieldBigInts: [],
        arrayElementType: null,
        arrayValues: [],
    };
}

function growFrameFields(frame: IBuildFrame): void {
    const nextCap = frame.fieldCap << 1;
    const nextIds = new Int32Array(nextCap);
    const nextTypes = new Uint8Array(nextCap);
    const nextNumbers = new Float64Array(nextCap);
    nextIds.set(frame.fieldIds);
    nextTypes.set(frame.fieldTypes);
    nextNumbers.set(frame.fieldNumbers);
    frame.fieldIds = nextIds;
    frame.fieldTypes = nextTypes;
    frame.fieldNumbers = nextNumbers;
    frame.fieldCap = nextCap;
}

function resetFrame(frame: IBuildFrame, type: EBuildType.kObject | EBuildType.kArray, fieldId: number): void {
    frame.type = type;
    frame.fieldId = fieldId;
    frame.fieldCount = 0;
    frame.arrayElementType = null;
    if (frame.arrayValues.length > 0) {
        if (frame.arrayValues.length > kMaxRetainedFrameArray) {
            frame.arrayValues = [];
        } else {
            frame.arrayValues.length = 0;
        }
    }
    if (frame.fieldBigInts.length > 0) {
        frame.fieldBigInts.length = 0;
    }
    if (frame.fieldCap > kMaxRetainedFrameArray) {
        frame.fieldCap = kInitialFrameFields;
        frame.fieldIds = new Int32Array(kInitialFrameFields);
        frame.fieldTypes = new Uint8Array(kInitialFrameFields);
        frame.fieldNumbers = new Float64Array(kInitialFrameFields);
    }
}

/**
 * Lightweight reverse FlatBuffers wire writer (zero DataView / ByteBuffer wrapper overhead).
 * Owned by a single RapidbufBuilder instance; views returned by finishView() remain valid until reset().
 */
class FlatWireWriter {
    private m_bytes: Uint8Array = new Uint8Array(kInitialBufferCapacity);
    private m_cap: number = kInitialBufferCapacity;
    private m_space: number = kInitialBufferCapacity;
    private m_minalign: number = 1;
    private m_vtable: Int32Array = new Int32Array(kInitialVtableSlots);
    private m_vtableInUse: number = 0;
    private m_objectStart: number = 0;
    private m_vtables: number[] = [];
    private m_vtableHashes: Int32Array = new Int32Array(kInitialVtableSlots);
    private m_vtableBuckets: Int32Array = new Int32Array(kInitialVtableBuckets);
    private m_vtableCount: number = 0;

    clear(): void {
        if (this.m_cap > kMaxRetainedBufferCapacity) {
            this.m_bytes = new Uint8Array(kInitialBufferCapacity);
            this.m_cap = kInitialBufferCapacity;
        }
        if (this.m_vtable.length > kMaxRetainedVtableSlots) {
            this.m_vtable = new Int32Array(kInitialVtableSlots);
        }
        if (this.m_vtables.length > kMaxRetainedVtableSlots) {
            this.m_vtables = [];
            this.m_vtableHashes = new Int32Array(kInitialVtableSlots);
        }
        if (this.m_vtableBuckets.length > kMaxRetainedVtableBuckets) {
            this.m_vtableBuckets = new Int32Array(kInitialVtableBuckets);
        } else if (this.m_vtableCount > 0) {
            this.m_vtableBuckets.fill(0);
        }
        this.m_space = this.m_cap;
        this.m_minalign = 1;
        this.m_vtableInUse = 0;
        this.m_objectStart = 0;
        this.m_vtableCount = 0;
    }

    private grow(minSpace: number): void {
        let newCap = this.m_cap;
        const used = this.m_cap - this.m_space;
        if (used + minSpace > 0x40000000) {
            throw new RapidbufError(ERapidbufStatus.kOutOfRange, "Serialized payload exceeds maximum buffer size");
        }
        while (newCap - used < minSpace) {
            if (newCap >= 0x40000000) {
                throw new RapidbufError(ERapidbufStatus.kOutOfRange, "Serialized payload exceeds maximum buffer size");
            }
            newCap <<= 1;
        }
        const next = new Uint8Array(newCap);
        const newSpace = newCap - used;
        if (used > 0) {
            next.set(this.m_bytes.subarray(this.m_space, this.m_cap), newSpace);
        }
        this.m_bytes = next;
        this.m_cap = newCap;
        this.m_space = newSpace;
    }

    prep(size: number, additionalBytes: number): void {
        const alignSize = (~(this.m_cap - this.m_space + additionalBytes) + 1) & (size - 1);
        const needed = alignSize + size + additionalBytes;
        if (this.m_space < needed) {
            this.grow(needed);
        }
        if (size > this.m_minalign) {
            this.m_minalign = size;
        }
        let sp = this.m_space;
        const b = this.m_bytes;
        for (let i = 0; i < alignSize; ++i) {
            b[--sp] = 0;
        }
        this.m_space = sp;
    }

    writeInt8(value: number): void {
        const sp = this.m_space - 1;
        this.m_space = sp;
        this.m_bytes[sp] = value & 0xff;
    }

    writeUint16(value: number): void {
        const sp = this.m_space - 2;
        this.m_space = sp;
        const b = this.m_bytes;
        b[sp] = value & 0xff;
        b[sp + 1] = (value >>> 8) & 0xff;
    }

    writeInt32(value: number): void {
        const sp = this.m_space - 4;
        this.m_space = sp;
        const b = this.m_bytes;
        b[sp] = value & 0xff;
        b[sp + 1] = (value >>> 8) & 0xff;
        b[sp + 2] = (value >>> 16) & 0xff;
        b[sp + 3] = (value >>> 24) & 0xff;
    }

    writeFloat32(value: number): void {
        g_scratchF32[0] = value;
        this.writeInt32(g_scratchI32[0]);
    }

    /** Writes the two 32-bit words currently staged in the shared little-endian scratch slot. */
    private writeScratch64(): void {
        const sp = this.m_space - 8;
        this.m_space = sp;
        const b = this.m_bytes;
        const lo = g_scratchI32[0];
        const hi = g_scratchI32[1];
        b[sp] = lo & 0xff;
        b[sp + 1] = (lo >>> 8) & 0xff;
        b[sp + 2] = (lo >>> 16) & 0xff;
        b[sp + 3] = (lo >>> 24) & 0xff;
        b[sp + 4] = hi & 0xff;
        b[sp + 5] = (hi >>> 8) & 0xff;
        b[sp + 6] = (hi >>> 16) & 0xff;
        b[sp + 7] = (hi >>> 24) & 0xff;
    }

    writeFloat64(value: number): void {
        g_scratchF64[0] = value;
        this.writeScratch64();
    }

    writeInt64(value: bigint): void {
        g_scratchI64[0] = value;
        this.writeScratch64();
    }

    writeUint64(value: bigint): void {
        g_scratchU64[0] = value;
        this.writeScratch64();
    }

    addInt8(value: number): void { this.prep(1, 0); this.writeInt8(value); }
    addInt32(value: number): void { this.prep(4, 0); this.writeInt32(value); }
    addFloat32(value: number): void { this.prep(4, 0); this.writeFloat32(value); }
    addFloat64(value: number): void { this.prep(8, 0); this.writeFloat64(value); }
    addInt64(value: bigint): void { this.prep(8, 0); this.writeInt64(value); }
    addUint64(value: bigint): void { this.prep(8, 0); this.writeUint64(value); }

    addOffset(off: number): void {
        this.prep(4, 0);
        this.writeInt32(this.m_cap - this.m_space - off + 4);
    }

    createString(value: string): number {
        const len = value.length;
        if (len === 0) {
            this.prep(4, 1);
            this.writeInt8(0);
            this.writeInt32(0);
            return this.m_cap - this.m_space;
        }
        /* Single-pass optimistic ASCII fast path: write directly into reverse buffer, rollback if non-ASCII. */
        const savedUsed = this.m_cap - this.m_space;
        this.prep(4, len + 1);
        const sp = this.m_space - (len + 1);
        const b = this.m_bytes;
        let isAscii = true;
        for (let i = 0; i < len; ++i) {
            const code = value.charCodeAt(i);
            if (code >= 0x80) {
                isAscii = false;
                break;
            }
            b[sp + i] = code;
        }
        if (isAscii) {
            b[sp + len] = 0;
            this.m_space = sp;
            this.writeInt32(len);
            return this.m_cap - this.m_space;
        }
        /* Non-ASCII fallback: restore logical write position (using savedUsed in case prep() grew m_bytes). */
        this.m_space = this.m_cap - savedUsed;
        const utf8 = utf8Encode(value);
        const byteLen = utf8.byteLength;
        this.prep(4, byteLen + 1);
        const utf8Sp = this.m_space - (byteLen + 1);
        this.m_space = utf8Sp;
        this.m_bytes.set(utf8, utf8Sp);
        this.m_bytes[utf8Sp + byteLen] = 0;
        this.writeInt32(byteLen);
        return this.m_cap - this.m_space;
    }

    createByteVector(src: Uint8Array): number {
        const len = src.byteLength;
        this.prep(4, len);
        if (len > 0) {
            const sp = this.m_space - len;
            this.m_space = sp;
            this.m_bytes.set(src, sp);
        }
        this.writeInt32(len);
        return this.m_cap - this.m_space;
    }

    createTypedVector(src: ArrayBufferView, count: number, elemSize: number): number {
        const byteLen = count * elemSize;
        this.startVector(elemSize, count, elemSize);
        if (byteLen > 0) {
            const sp = this.m_space - byteLen;
            this.m_space = sp;
            this.m_bytes.set(new Uint8Array(src.buffer, src.byteOffset, byteLen), sp);
        }
        return this.endVector(count);
    }

    startVector(elemSize: number, numElems: number, alignment: number): void {
        const byteLen = elemSize * numElems;
        if (byteLen > FWireMaxBufferSize) {
            throw new RapidbufError(ERapidbufStatus.kOutOfRange, "Serialized payload exceeds maximum buffer size");
        }
        this.prep(alignment > 4 ? alignment : 4, byteLen);
    }

    endVector(numElems: number): number {
        this.writeInt32(numElems);
        return this.m_cap - this.m_space;
    }

    startObject(numFields: number): void {
        if (numFields > this.m_vtable.length) {
            let nextLen = this.m_vtable.length;
            while (nextLen < numFields) {
                nextLen <<= 1;
            }
            this.m_vtable = new Int32Array(nextLen);
        }
        const vt = this.m_vtable;
        if (numFields <= 16) {
            for (let i = 0; i < numFields; ++i) {
                vt[i] = 0;
            }
        } else {
            vt.fill(0, 0, numFields);
        }
        this.m_vtableInUse = numFields;
        this.m_objectStart = this.m_cap - this.m_space;
    }

    slot(voffset: number): void {
        this.m_vtable[voffset] = this.m_cap - this.m_space;
    }

    endObject(): number {
        this.addInt32(0);
        const vtableLoc = this.m_cap - this.m_space;
        const vt = this.m_vtable;
        let i = this.m_vtableInUse - 1;
        while (i >= 0 && vt[i] === 0) {
            --i;
        }
        const trimmedSize = i + 1;
        const vtableBytes = (trimmedSize + 2) << 1;
        const objectSize = vtableLoc - this.m_objectStart;
        if (objectSize > 0xffff || vtableBytes > 0xffff) {
            throw new RapidbufError(ERapidbufStatus.kOutOfRange, "Inline table or vtable size exceeds 64 KiB limit");
        }
        this.prep(2, vtableBytes - 2);
        for (; i >= 0; --i) {
            const fieldOff = vt[i];
            const relOff = fieldOff !== 0 ? vtableLoc - fieldOff : 0;
            if (relOff > 0xffff) {
                throw new RapidbufError(ERapidbufStatus.kOutOfRange, "Table field offset exceeds 64 KiB limit");
            }
            this.writeUint16(relOff);
        }
        this.writeUint16(objectSize);
        this.writeUint16(vtableBytes);

        const b = this.m_bytes;
        const cap = this.m_cap;
        const vt1 = this.m_space;
        let hash = 0x811c9dc5 | 0;
        for (let j = 0; j < vtableBytes; ++j) {
            hash = Math.imul(hash ^ b[vt1 + j], 0x01000193);
        }

        let existing = 0;
        const vtableCount = this.m_vtableCount;
        const vtables = this.m_vtables;
        const buckets = this.m_vtableBuckets;
        const mask = buckets.length - 1;
        let slot = hash & mask;
        if (vtableCount > 0) {
            const hashes = this.m_vtableHashes;
            for (;;) {
                const entry = buckets[slot];
                if (entry === 0) break;
                const k = entry - 1;
                if (hashes[k] === hash) {
                    const vt2 = cap - vtables[k];
                    if ((b[vt2] | (b[vt2 + 1] << 8)) === vtableBytes) {
                        let same = true;
                        for (let j = 2; j < vtableBytes; j += 2) {
                            if (b[vt1 + j] !== b[vt2 + j] || b[vt1 + j + 1] !== b[vt2 + j + 1]) {
                                same = false;
                                break;
                            }
                        }
                        if (same) {
                            existing = vtables[k];
                            break;
                        }
                    }
                }
                slot = (slot + 1) & mask;
            }
        }

        const tablePos = cap - vtableLoc;
        let soffset: number;
        if (existing !== 0) {
            this.m_space = tablePos;
            soffset = existing - vtableLoc;
        } else {
            const newVtableOff = cap - this.m_space;
            vtables[vtableCount] = newVtableOff;
            if (vtableCount >= this.m_vtableHashes.length) {
                const nextHashes = new Int32Array(this.m_vtableHashes.length << 1);
                nextHashes.set(this.m_vtableHashes);
                this.m_vtableHashes = nextHashes;
            }
            this.m_vtableHashes[vtableCount] = hash;
            const nextCount = vtableCount + 1;
            this.m_vtableCount = nextCount;
            if ((nextCount << 1) > buckets.length) {
                const nextBuckets = new Int32Array(buckets.length << 1);
                const nextMask = nextBuckets.length - 1;
                const hashes = this.m_vtableHashes;
                for (let k = 0; k < nextCount; ++k) {
                    let s = hashes[k] & nextMask;
                    while (nextBuckets[s] !== 0) s = (s + 1) & nextMask;
                    nextBuckets[s] = k + 1;
                }
                this.m_vtableBuckets = nextBuckets;
            } else {
                buckets[slot] = nextCount;
            }
            soffset = newVtableOff - vtableLoc;
        }
        b[tablePos] = soffset & 0xff;
        b[tablePos + 1] = (soffset >>> 8) & 0xff;
        b[tablePos + 2] = (soffset >>> 16) & 0xff;
        b[tablePos + 3] = (soffset >>> 24) & 0xff;
        return vtableLoc;
    }

    finish(rootTable: number): Uint8Array {
        this.prep(this.m_minalign, 4);
        this.addOffset(rootTable);
        const size = this.m_cap - this.m_space;
        if (size > FWireMaxBufferSize) {
            throw new RapidbufError(ERapidbufStatus.kOutOfRange, "Serialized payload exceeds maximum buffer size");
        }
        return this.m_bytes.subarray(this.m_space, this.m_cap);
    }
}

export class RapidbufBuilder {
    private m_frames: IBuildFrame[] = [createFrame(EBuildType.kObject, kNoField)];
    private m_depth = 1;
    private m_finished = false;
    private m_failed = false;
    private m_writer: FlatWireWriter = new FlatWireWriter();
    private m_tempOffsets: number[] = [];

    /** Protected constructor; instantiate via Rapidbuf.createBuilder(), RapidbufBuilder.create(), or subclasses. */
    protected constructor() {}

    /** Creates a streaming builder with the root object automatically opened. */
    static create(): RapidbufBuilder {
        return new RapidbufBuilder();
    }

    /** Resets internal state for zero-allocation reuse and reopens the root object. */
    reset(): this {
        this.m_writer.clear();
        if (this.m_frames.length > kMaxRetainedDepth) {
            this.m_frames.length = kMaxRetainedDepth;
        }
        for (let i = 0; i < this.m_frames.length; ++i) {
            resetFrame(this.m_frames[i], EBuildType.kObject, kNoField);
        }
        this.m_depth = 1;
        this.m_finished = false;
        this.m_failed = false;
        if (this.m_tempOffsets.length > kMaxRetainedFrameArray) {
            this.m_tempOffsets = [];
        } else {
            this.m_tempOffsets.length = 0;
        }
        return this;
    }

    /* ---- Nested containers (pass fieldId inside an object, omit inside an array) ---- */

    /** Opens a nested child object field inside the current object. */
    beginObject(fieldId: number): this;
    /** Appends a nested child object element to the current array. */
    beginObject(): this;
    beginObject(fieldId?: number): this {
        this.pushContainer(EBuildType.kObject, arguments.length > 0, fieldId);
        return this;
    }

    /** Closes the current child object and attaches it to its parent container. */
    endObject(): this {
        this.ensureActive();
        if (this.m_depth <= 1) {
            throw new RapidbufError(ERapidbufStatus.kInvalidState, "No open nested object to close");
        }
        const frame = this.m_frames[this.m_depth - 1];
        if (frame.type !== EBuildType.kObject) {
            throw new RapidbufError(ERapidbufStatus.kInvalidState, "Current container is not an object");
        }
        let offset: number;
        try {
            offset = this.encodeObjectFrame(frame);
        } catch (err) {
            this.m_failed = true;
            throw err;
        }
        const fieldId = frame.fieldId;
        resetFrame(frame, EBuildType.kObject, kNoField);
        --this.m_depth;
        this.attachChild(fieldId, EBuildType.kObject, offset);
        return this;
    }

    /** Opens a nested array field inside the current object. */
    beginArray(fieldId: number): this;
    /** Appends a nested array element to the current array. */
    beginArray(): this;
    beginArray(fieldId?: number): this {
        this.pushContainer(EBuildType.kArray, arguments.length > 0, fieldId);
        return this;
    }

    /** Closes the current array and attaches it to its parent container. */
    endArray(): this {
        this.ensureActive();
        if (this.m_depth <= 1) {
            throw new RapidbufError(ERapidbufStatus.kInvalidState, "No open nested array to close");
        }
        const frame = this.m_frames[this.m_depth - 1];
        if (frame.type !== EBuildType.kArray) {
            throw new RapidbufError(ERapidbufStatus.kInvalidState, "Current container is not an array");
        }
        let offset: number;
        try {
            offset = this.encodeArrayFrame(frame);
        } catch (err) {
            this.m_failed = true;
            throw err;
        }
        const fieldId = frame.fieldId;
        resetFrame(frame, EBuildType.kObject, kNoField);
        --this.m_depth;
        this.attachChild(fieldId, EBuildType.kArray, offset);
        return this;
    }

    /* ---- Scalar, string, and byte fields on the current object ---- */

    /** Sets a boolean field on the current object. */
    setBool(fieldId: number, value: boolean): this {
        this.checkBool(value);
        return this.setNumberField(fieldId, EBuildType.kBool, value ? 1 : 0);
    }

    /** Sets a signed 32-bit integer field; throws kInvalidArgument if out of range. */
    setInt32(fieldId: number, value: number): this {
        this.checkInt32(value);
        return this.setNumberField(fieldId, EBuildType.kInt32, value);
    }

    /** Sets an unsigned 32-bit integer field; throws kInvalidArgument if out of range. */
    setUint32(fieldId: number, value: number): this {
        this.checkUint32(value);
        return this.setNumberField(fieldId, EBuildType.kUint32, value);
    }

    /** Sets a signed 64-bit integer field; throws kInvalidArgument if out of range. */
    setInt64(fieldId: number, value: bigint): this {
        this.checkInt64(value);
        return this.setBigIntField(fieldId, EBuildType.kInt64, value);
    }

    /** Sets an unsigned 64-bit integer field; throws kInvalidArgument if out of range. */
    setUint64(fieldId: number, value: bigint): this {
        this.checkUint64(value);
        return this.setBigIntField(fieldId, EBuildType.kUint64, value);
    }

    /** Sets a 32-bit float field (rounded via Math.fround). */
    setFloat32(fieldId: number, value: number): this {
        this.checkFloat(value);
        return this.setNumberField(fieldId, EBuildType.kFloat32, Math.fround(value));
    }

    /** Sets a 64-bit float field. */
    setFloat64(fieldId: number, value: number): this {
        this.checkFloat(value);
        return this.setNumberField(fieldId, EBuildType.kFloat64, value);
    }

    /** Sets a UTF-8 string field (encoded immediately into the wire buffer). */
    setString(fieldId: number, value: string): this {
        this.checkString(value);
        const index = this.prepareObjectField(fieldId);
        let offset: number;
        try {
            offset = this.m_writer.createString(value);
        } catch (err) {
            this.m_failed = true;
            throw err;
        }
        this.insertNumberFieldAt(this.m_frames[this.m_depth - 1], index, fieldId, EBuildType.kString, offset);
        return this;
    }

    /** Sets a byte vector field (copied immediately; caller may mutate input afterwards). */
    setBytes(fieldId: number, value: Uint8Array): this {
        const local = this.requireBytes(value);
        const index = this.prepareObjectField(fieldId);
        let offset: number;
        try {
            offset = this.m_writer.createByteVector(local);
        } catch (err) {
            this.m_failed = true;
            throw err;
        }
        this.insertNumberFieldAt(this.m_frames[this.m_depth - 1], index, fieldId, EBuildType.kBytes, offset);
        return this;
    }

    /* ---- One-step array fields on the current object ---- */

    private commitObjectArray(insertIndex: number, fieldId: number, offset: number): this {
        this.insertNumberFieldAt(this.m_frames[this.m_depth - 1], insertIndex, fieldId, EBuildType.kArray, offset);
        return this;
    }

    private commitOffsetVector(insertIndex: number, fieldId: number, count: number): this {
        const writer = this.m_writer;
        const offsets = this.m_tempOffsets;
        const offset = this.runWireStep(() => {
            writer.startVector(4, count, 4);
            for (let i = count - 1; i >= 0; --i) {
                writer.addOffset(offsets[i]);
            }
            return writer.endVector(count);
        });
        return this.commitObjectArray(insertIndex, fieldId, offset);
    }

    /** Sets a boolean array field in one step. */
    setBoolArray(fieldId: number, values: ArrayLike<boolean | number>): this {
        const insertIndex = this.prepareObjectField(fieldId);
        const count = this.requireArrayLength(values, 1);
        for (let i = 0; i < count; ++i) {
            const v = values[i];
            if (typeof v !== "boolean" && typeof v !== "number") {
                throw new RapidbufError(ERapidbufStatus.kInvalidArgument, "Boolean array element must be a boolean or number");
            }
        }
        const writer = this.m_writer;
        const offset = this.runWireStep(() => {
            writer.startVector(1, count, 1);
            for (let i = count - 1; i >= 0; --i) writer.writeInt8(values[i] ? 1 : 0);
            return writer.endVector(count);
        });
        return this.commitObjectArray(insertIndex, fieldId, offset);
    }

    /** Sets a signed 32-bit integer array field in one step. */
    setInt32Array(fieldId: number, values: ArrayLike<number>): this {
        const insertIndex = this.prepareObjectField(fieldId);
        const count = this.requireArrayLength(values, 4);
        const writer = this.m_writer;
        if (values instanceof Int32Array || isTypedArrayView(values, "[object Int32Array]")) {
            return this.commitObjectArray(insertIndex, fieldId, this.runWireStep(() => writer.createTypedVector(values, count, 4)));
        }
        for (let i = 0; i < count; ++i) this.checkInt32(values[i]);
        const offset = this.runWireStep(() => {
            writer.startVector(4, count, 4);
            for (let i = count - 1; i >= 0; --i) writer.writeInt32(values[i]);
            return writer.endVector(count);
        });
        return this.commitObjectArray(insertIndex, fieldId, offset);
    }

    /** Sets an unsigned 32-bit integer array field in one step. */
    setUint32Array(fieldId: number, values: ArrayLike<number>): this {
        const insertIndex = this.prepareObjectField(fieldId);
        const count = this.requireArrayLength(values, 4);
        const writer = this.m_writer;
        if (values instanceof Uint32Array || isTypedArrayView(values, "[object Uint32Array]")) {
            return this.commitObjectArray(insertIndex, fieldId, this.runWireStep(() => writer.createTypedVector(values, count, 4)));
        }
        for (let i = 0; i < count; ++i) this.checkUint32(values[i]);
        const offset = this.runWireStep(() => {
            writer.startVector(4, count, 4);
            for (let i = count - 1; i >= 0; --i) writer.writeInt32(values[i]);
            return writer.endVector(count);
        });
        return this.commitObjectArray(insertIndex, fieldId, offset);
    }

    /** Sets a signed 64-bit integer array field in one step. */
    setInt64Array(fieldId: number, values: ArrayLike<bigint>): this {
        const insertIndex = this.prepareObjectField(fieldId);
        const count = this.requireArrayLength(values, 8);
        const writer = this.m_writer;
        if (values instanceof BigInt64Array || isTypedArrayView(values, "[object BigInt64Array]")) {
            return this.commitObjectArray(insertIndex, fieldId, this.runWireStep(() => writer.createTypedVector(values, count, 8)));
        }
        for (let i = 0; i < count; ++i) this.checkInt64(values[i]);
        const offset = this.runWireStep(() => {
            writer.startVector(8, count, 8);
            for (let i = count - 1; i >= 0; --i) writer.writeInt64(values[i]);
            return writer.endVector(count);
        });
        return this.commitObjectArray(insertIndex, fieldId, offset);
    }

    /** Sets an unsigned 64-bit integer array field in one step. */
    setUint64Array(fieldId: number, values: ArrayLike<bigint>): this {
        const insertIndex = this.prepareObjectField(fieldId);
        const count = this.requireArrayLength(values, 8);
        const writer = this.m_writer;
        if (values instanceof BigUint64Array || isTypedArrayView(values, "[object BigUint64Array]")) {
            return this.commitObjectArray(insertIndex, fieldId, this.runWireStep(() => writer.createTypedVector(values, count, 8)));
        }
        for (let i = 0; i < count; ++i) this.checkUint64(values[i]);
        const offset = this.runWireStep(() => {
            writer.startVector(8, count, 8);
            for (let i = count - 1; i >= 0; --i) writer.writeUint64(values[i]);
            return writer.endVector(count);
        });
        return this.commitObjectArray(insertIndex, fieldId, offset);
    }

    /** Sets a 32-bit float array field in one step. */
    setFloat32Array(fieldId: number, values: ArrayLike<number>): this {
        const insertIndex = this.prepareObjectField(fieldId);
        const count = this.requireArrayLength(values, 4);
        const writer = this.m_writer;
        if (values instanceof Float32Array || isTypedArrayView(values, "[object Float32Array]")) {
            return this.commitObjectArray(insertIndex, fieldId, this.runWireStep(() => writer.createTypedVector(values, count, 4)));
        }
        for (let i = 0; i < count; ++i) this.checkFloat(values[i]);
        const offset = this.runWireStep(() => {
            writer.startVector(4, count, 4);
            for (let i = count - 1; i >= 0; --i) writer.writeFloat32(Math.fround(values[i]));
            return writer.endVector(count);
        });
        return this.commitObjectArray(insertIndex, fieldId, offset);
    }

    /** Sets a 64-bit float array field in one step. */
    setFloat64Array(fieldId: number, values: ArrayLike<number>): this {
        const insertIndex = this.prepareObjectField(fieldId);
        const count = this.requireArrayLength(values, 8);
        const writer = this.m_writer;
        if (values instanceof Float64Array || isTypedArrayView(values, "[object Float64Array]")) {
            return this.commitObjectArray(insertIndex, fieldId, this.runWireStep(() => writer.createTypedVector(values, count, 8)));
        }
        for (let i = 0; i < count; ++i) this.checkFloat(values[i]);
        const offset = this.runWireStep(() => {
            writer.startVector(8, count, 8);
            for (let i = count - 1; i >= 0; --i) writer.writeFloat64(values[i]);
            return writer.endVector(count);
        });
        return this.commitObjectArray(insertIndex, fieldId, offset);
    }

    /** Sets a UTF-8 string array field in one step. */
    setStringArray(fieldId: number, values: ArrayLike<string>): this {
        const insertIndex = this.prepareObjectField(fieldId);
        const count = this.requireArrayLength(values, 4);
        for (let i = 0; i < count; ++i) this.checkString(values[i]);
        const writer = this.m_writer;
        const offsets = this.m_tempOffsets;
        this.runWireStep(() => {
            for (let i = 0; i < count; ++i) offsets[i] = writer.createString(values[i]);
        });
        return this.commitOffsetVector(insertIndex, fieldId, count);
    }

    /** Sets an array of byte vectors in one step. */
    setBytesArray(fieldId: number, values: ArrayLike<Uint8Array>): this {
        const insertIndex = this.prepareObjectField(fieldId);
        const count = this.requireArrayLength(values, 4);
        const normalized = new Array<Uint8Array>(count);
        for (let i = 0; i < count; ++i) {
            normalized[i] = this.requireBytes(values[i]);
        }
        const writer = this.m_writer;
        const offsets = this.m_tempOffsets;
        this.runWireStep(() => {
            for (let i = 0; i < count; ++i) offsets[i] = writer.createByteVector(normalized[i]);
        });
        return this.commitOffsetVector(insertIndex, fieldId, count);
    }

    /* ---- Element appends on the current open array ---- */

    /** Appends a boolean element; throws kTypeMismatch on heterogeneous element types. */
    addBool(value: boolean): this {
        this.checkBool(value);
        this.ensureArrayType(EBuildType.kBool).arrayValues.push(value ? 1 : 0);
        return this;
    }

    /** Appends a signed 32-bit integer element. */
    addInt32(value: number): this {
        this.checkInt32(value);
        this.ensureArrayType(EBuildType.kInt32).arrayValues.push(value);
        return this;
    }

    /** Appends an unsigned 32-bit integer element. */
    addUint32(value: number): this {
        this.checkUint32(value);
        this.ensureArrayType(EBuildType.kUint32).arrayValues.push(value);
        return this;
    }

    /** Appends a signed 64-bit integer element. */
    addInt64(value: bigint): this {
        this.checkInt64(value);
        this.ensureArrayType(EBuildType.kInt64).arrayValues.push(value);
        return this;
    }

    /** Appends an unsigned 64-bit integer element. */
    addUint64(value: bigint): this {
        this.checkUint64(value);
        this.ensureArrayType(EBuildType.kUint64).arrayValues.push(value);
        return this;
    }

    /** Appends a 32-bit float element. */
    addFloat32(value: number): this {
        this.checkFloat(value);
        this.ensureArrayType(EBuildType.kFloat32).arrayValues.push(Math.fround(value));
        return this;
    }

    /** Appends a 64-bit float element. */
    addFloat64(value: number): this {
        this.checkFloat(value);
        this.ensureArrayType(EBuildType.kFloat64).arrayValues.push(value);
        return this;
    }

    /** Appends a UTF-8 string element (encoded immediately into the wire buffer). */
    addString(value: string): this {
        this.checkString(value);
        const frame = this.ensureArrayType(EBuildType.kString);
        let offset: number;
        try {
            offset = this.m_writer.createString(value);
        } catch (err) {
            this.m_failed = true;
            throw err;
        }
        frame.arrayValues.push(offset);
        return this;
    }

    /** Appends a byte vector element (copied immediately; caller may mutate input afterwards). */
    addBytes(value: Uint8Array): this {
        const local = this.requireBytes(value);
        const frame = this.ensureArrayType(EBuildType.kBytes);
        let offset: number;
        try {
            offset = this.m_writer.createByteVector(local);
        } catch (err) {
            this.m_failed = true;
            throw err;
        }
        frame.arrayValues.push(offset);
        return this;
    }

    /* ---- Serialization completion ---- */

    /**
     * Finishes serialization and returns a zero-copy view borrowing the builder's internal buffer.
     * All nested containers must already be closed; the view remains valid until the next reset() call.
     */
    finishView(): Uint8Array {
        this.ensureActive();
        if (this.m_depth !== 1) {
            throw new RapidbufError(ERapidbufStatus.kInvalidState, "Builder has unclosed nested containers");
        }
        const rootFrame = this.m_frames[0];
        let view: Uint8Array;
        try {
            const rootOffset = this.encodeObjectFrame(rootFrame);
            view = this.m_writer.finish(rootOffset);
        } catch (err) {
            this.m_failed = true;
            throw err;
        }
        rootFrame.fieldCount = 0;
        this.m_finished = true;
        return view;
    }

    /** Finishes serialization and returns an independently owned Uint8Array copy. */
    finish(): Uint8Array {
        return this.finishView().slice();
    }

    /* ------------------------------------------------------------------ */

    private ensureActive(): void {
        if (this.m_finished || this.m_failed) {
            throw new RapidbufError(
                ERapidbufStatus.kInvalidState,
                this.m_finished ? "Builder has already been finished" : "Builder encountered a fatal wire encoding overflow; call reset() before reuse",
            );
        }
    }

    /** Marks the builder unusable until reset() if a low-level wire write fails mid-operation. */
    private runWireStep<T>(step: () => T): T {
        try {
            return step();
        } catch (err) {
            this.m_failed = true;
            throw err;
        }
    }

    private prepareObjectField(fieldId: number): number {
        this.ensureActive();
        const frame = this.m_frames[this.m_depth - 1];
        if (frame.type !== EBuildType.kObject) {
            throw new RapidbufError(ERapidbufStatus.kInvalidState, "Current container is not an object");
        }
        this.checkFieldId(fieldId);
        return this.findInsertIndex(frame, fieldId);
    }

    private ensureArrayType(type: EBuildType): IBuildFrame {
        this.ensureActive();
        const frame = this.m_frames[this.m_depth - 1];
        if (frame.type !== EBuildType.kArray) {
            throw new RapidbufError(ERapidbufStatus.kInvalidState, "Current container is not an array");
        }
        if (frame.arrayElementType !== null && frame.arrayElementType !== type) {
            throw new RapidbufError(ERapidbufStatus.kTypeMismatch, "Array elements must have a uniform type");
        }
        frame.arrayElementType = type;
        return frame;
    }

    private pushContainer(type: EBuildType.kObject | EBuildType.kArray, hasFieldArg: boolean, fieldId: number | undefined): void {
        this.ensureActive();
        if (this.m_depth >= FWireMaxDepth) {
            throw new RapidbufError(ERapidbufStatus.kOutOfRange, "Container nesting depth exceeds FWireMaxDepth");
        }
        const parent = this.m_frames[this.m_depth - 1];
        let resolvedFieldId = kNoField;
        if (parent.type === EBuildType.kObject) {
            if (!hasFieldArg) {
                throw new RapidbufError(ERapidbufStatus.kInvalidArgument, "Nested container inside an object requires a valid fieldId");
            }
            this.checkFieldId(fieldId as number);
            this.findInsertIndex(parent, fieldId as number);
            resolvedFieldId = fieldId as number;
        } else {
            if (hasFieldArg) {
                throw new RapidbufError(ERapidbufStatus.kInvalidArgument, "Array element container must not specify a fieldId");
            }
            this.ensureArrayType(type);
        }
        const depth = this.m_depth;
        if (depth < this.m_frames.length) {
            resetFrame(this.m_frames[depth], type, resolvedFieldId);
        } else {
            this.m_frames.push(createFrame(type, resolvedFieldId));
        }
        this.m_depth = depth + 1;
    }

    private attachChild(fieldId: number, type: EBuildType.kObject | EBuildType.kArray, offset: number): void {
        const parent = this.m_frames[this.m_depth - 1];
        if (parent.type === EBuildType.kObject) {
            const index = this.findInsertIndex(parent, fieldId);
            this.insertNumberFieldAt(parent, index, fieldId, type, offset);
        } else {
            parent.arrayValues.push(offset);
        }
    }

    private setNumberField(fieldId: number, type: EBuildType, value: number): this {
        const index = this.prepareObjectField(fieldId);
        this.insertNumberFieldAt(this.m_frames[this.m_depth - 1], index, fieldId, type, value);
        return this;
    }

    private setBigIntField(fieldId: number, type: EBuildType, value: bigint): this {
        const index = this.prepareObjectField(fieldId);
        this.insertBigIntFieldAt(this.m_frames[this.m_depth - 1], index, fieldId, type, value);
        return this;
    }

    private checkFieldId(fieldId: number): void {
        if (typeof fieldId !== "number" || (fieldId | 0) !== fieldId || fieldId < 0 || fieldId > FWireMaxFieldId) {
            throw new RapidbufError(ERapidbufStatus.kOutOfRange, "fieldId is out of valid range (0..32764)");
        }
    }

    private checkBool(value: boolean): void {
        if (typeof value !== "boolean") {
            throw new RapidbufError(ERapidbufStatus.kInvalidArgument, "Boolean argument must be a boolean");
        }
    }

    private checkInt32(value: number): void {
        if (typeof value !== "number" || (value | 0) !== value) {
            throw new RapidbufError(ERapidbufStatus.kInvalidArgument, "Value is out of int32 range");
        }
    }

    private checkUint32(value: number): void {
        if (typeof value !== "number" || (value >>> 0) !== value) {
            throw new RapidbufError(ERapidbufStatus.kInvalidArgument, "Value is out of uint32 range");
        }
    }

    private checkInt64(value: bigint): void {
        if (typeof value !== "bigint" || value < -9223372036854775808n || value > 9223372036854775807n) {
            throw new RapidbufError(ERapidbufStatus.kInvalidArgument, "Value is out of int64 range");
        }
    }

    private checkUint64(value: bigint): void {
        if (typeof value !== "bigint" || value < 0n || value > 18446744073709551615n) {
            throw new RapidbufError(ERapidbufStatus.kInvalidArgument, "Value is out of uint64 range");
        }
    }

    private checkFloat(value: number): void {
        if (typeof value !== "number") {
            throw new RapidbufError(ERapidbufStatus.kInvalidArgument, "Floating-point argument must be a number");
        }
    }

    private checkString(value: string): void {
        if (typeof value !== "string") {
            throw new RapidbufError(ERapidbufStatus.kInvalidArgument, "String argument must be a string");
        }
    }

    private requireBytes(value: Uint8Array): Uint8Array {
        const local = toLocalUint8Array(value);
        if (local === null) {
            throw new RapidbufError(ERapidbufStatus.kInvalidArgument, "Byte argument must be a valid Uint8Array");
        }
        return local;
    }

    private requireArrayLength(values: ArrayLike<unknown>, elemSize: number): number {
        if (typeof values !== "object" || values === null) {
            throw new RapidbufError(ERapidbufStatus.kInvalidArgument, "Array argument must be an Array or TypedArray");
        }
        if (ArrayBuffer.isView(values) && isDetachedView(values)) {
            throw new RapidbufError(ERapidbufStatus.kInvalidArgument, "TypedArray is backed by a detached ArrayBuffer");
        }
        const count = values.length;
        if (typeof count !== "number" || (count >>> 0) !== count) {
            throw new RapidbufError(ERapidbufStatus.kInvalidArgument, "Array argument must have a valid non-negative integer length");
        }
        if (count * elemSize > FWireMaxBufferSize) {
            throw new RapidbufError(ERapidbufStatus.kOutOfRange, "Array payload exceeds maximum buffer size");
        }
        return count;
    }

    /** Binary-searches the sorted fieldId list for insertion index; throws kInvalidArgument on duplicate ID. */
    private findInsertIndex(frame: IBuildFrame, fieldId: number): number {
        const count = frame.fieldCount;
        const fieldIds = frame.fieldIds;
        if (count === 0 || fieldId > fieldIds[count - 1]) {
            return count;
        }
        let low = 0;
        let high = count - 1;
        while (low <= high) {
            const mid = (low + high) >>> 1;
            const cur = fieldIds[mid];
            if (cur === fieldId) {
                throw new RapidbufError(ERapidbufStatus.kInvalidArgument, "Duplicate fieldId in the same object");
            }
            if (cur < fieldId) {
                low = mid + 1;
            } else {
                high = mid - 1;
            }
        }
        return low;
    }

    private insertNumberFieldAt(
        frame: IBuildFrame,
        index: number,
        fieldId: number,
        type: EBuildType,
        value: number,
    ): void {
        const count = frame.fieldCount;
        if (count >= frame.fieldCap) {
            growFrameFields(frame);
        }
        const fieldIds = frame.fieldIds;
        const fieldTypes = frame.fieldTypes;
        const fieldNumbers = frame.fieldNumbers;
        if (index < count) {
            const fieldBigInts = frame.fieldBigInts;
            const hasBigInts = fieldBigInts.length > 0;
            for (let i = count; i > index; --i) {
                fieldIds[i] = fieldIds[i - 1];
                fieldTypes[i] = fieldTypes[i - 1];
                fieldNumbers[i] = fieldNumbers[i - 1];
                if (hasBigInts) {
                    fieldBigInts[i] = fieldBigInts[i - 1];
                }
            }
        }
        fieldIds[index] = fieldId;
        fieldTypes[index] = type;
        fieldNumbers[index] = value;
        frame.fieldCount = count + 1;
    }

    private insertBigIntFieldAt(
        frame: IBuildFrame,
        index: number,
        fieldId: number,
        type: EBuildType,
        value: bigint,
    ): void {
        const count = frame.fieldCount;
        if (count >= frame.fieldCap) {
            growFrameFields(frame);
        }
        const fieldIds = frame.fieldIds;
        const fieldTypes = frame.fieldTypes;
        const fieldNumbers = frame.fieldNumbers;
        const fieldBigInts = frame.fieldBigInts;
        if (index < count) {
            const hasBigInts = fieldBigInts.length > 0;
            for (let i = count; i > index; --i) {
                fieldIds[i] = fieldIds[i - 1];
                fieldTypes[i] = fieldTypes[i - 1];
                fieldNumbers[i] = fieldNumbers[i - 1];
                if (hasBigInts) {
                    fieldBigInts[i] = fieldBigInts[i - 1];
                }
            }
        }
        fieldIds[index] = fieldId;
        fieldTypes[index] = type;
        fieldBigInts[index] = value;
        frame.fieldCount = count + 1;
    }

    private encodeObjectFrame(frame: IBuildFrame): number {
        const writer = this.m_writer;
        const count = frame.fieldCount;
        const fieldIds = frame.fieldIds;
        const fieldTypes = frame.fieldTypes;
        const fieldNumbers = frame.fieldNumbers;
        const fieldBigInts = frame.fieldBigInts;
        writer.startObject(count === 0 ? 0 : fieldIds[count - 1] + 1);
        for (let i = 0; i < count; ++i) {
            const slot = fieldIds[i];
            switch (fieldTypes[i]) {
                case EBuildType.kBool:
                    writer.addInt8(fieldNumbers[i]);
                    break;
                case EBuildType.kInt32:
                case EBuildType.kUint32:
                    writer.addInt32(fieldNumbers[i]);
                    break;
                case EBuildType.kInt64:
                    writer.addInt64(fieldBigInts[i]);
                    break;
                case EBuildType.kUint64:
                    writer.addUint64(fieldBigInts[i]);
                    break;
                case EBuildType.kFloat32:
                    writer.addFloat32(fieldNumbers[i]);
                    break;
                case EBuildType.kFloat64:
                    writer.addFloat64(fieldNumbers[i]);
                    break;
                case EBuildType.kString:
                case EBuildType.kBytes:
                case EBuildType.kObject:
                case EBuildType.kArray:
                    writer.addOffset(fieldNumbers[i]);
                    break;
                default:
                    throw new RapidbufError(ERapidbufStatus.kTypeMismatch, "Invalid internal field type");
            }
            writer.slot(slot);
        }
        return writer.endObject();
    }

    private encodeArrayFrame(frame: IBuildFrame): number {
        const writer = this.m_writer;
        const values = frame.arrayValues;
        const count = values.length;
        switch (frame.arrayElementType) {
            case EBuildType.kBool:
                writer.startVector(1, count, 1);
                for (let i = count - 1; i >= 0; --i) writer.writeInt8(values[i] as number);
                return writer.endVector(count);
            case EBuildType.kInt32:
            case EBuildType.kUint32:
                writer.startVector(4, count, 4);
                for (let i = count - 1; i >= 0; --i) writer.writeInt32(values[i] as number);
                return writer.endVector(count);
            case EBuildType.kInt64:
                writer.startVector(8, count, 8);
                for (let i = count - 1; i >= 0; --i) writer.writeInt64(values[i] as bigint);
                return writer.endVector(count);
            case EBuildType.kUint64:
                writer.startVector(8, count, 8);
                for (let i = count - 1; i >= 0; --i) writer.writeUint64(values[i] as bigint);
                return writer.endVector(count);
            case EBuildType.kFloat32:
                writer.startVector(4, count, 4);
                for (let i = count - 1; i >= 0; --i) writer.writeFloat32(values[i] as number);
                return writer.endVector(count);
            case EBuildType.kFloat64:
                writer.startVector(8, count, 8);
                for (let i = count - 1; i >= 0; --i) writer.writeFloat64(values[i] as number);
                return writer.endVector(count);
            case EBuildType.kString:
            case EBuildType.kBytes:
            case EBuildType.kObject:
            case EBuildType.kArray:
                writer.startVector(4, count, 4);
                for (let i = count - 1; i >= 0; --i) writer.addOffset(values[i] as number);
                return writer.endVector(count);
            case null:
                writer.startVector(1, 0, 1);
                return writer.endVector(0);
            default:
                throw new RapidbufError(ERapidbufStatus.kTypeMismatch, "Invalid array element type");
        }
    }
}
