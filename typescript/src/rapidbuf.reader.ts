/**
 * Zero-allocation FlatBuffers table/vector reader.
 * Reads fields from the root table by default (1-arg overloads) or from a nested object handle via (obj, fieldId).
 * Array handles are accessed via arraySize / getArray* / read*View / read*Array.
 * Field types are agreed upon by the protocol; opening validates root table bounds without schema inference.
 */
import { ERapidbufStatus, RapidbufError } from "./types.js";
import type { FRapidbufHandle } from "./types.js";
import {
    FWireMaxBufferSize,
    g_scratchF32,
    g_scratchF64,
    g_scratchI32,
    g_scratchI64,
    g_scratchU64,
    toLocalUint8Array,
    utf8Decode,
    wireSlot,
} from "./wire.js";

/**
 * Container handles encode byte offsets directly as 32-bit Smis (zero object allocation):
 * - Object handle: table byte offset within the buffer (>= 4)
 * - Array handle:  vector byte offset within the buffer | kArrayHandleFlag
 */
const kArrayHandleFlag = 0x40000000;

type NumericArray = Int32Array | Uint32Array | Float32Array | Float64Array | BigInt64Array | BigUint64Array;

/** Shared empty read-only views returned when an array field is omitted. */
const kEmptyUint8 = new Uint8Array(0);
const kEmptyInt32 = new Int32Array(0);
const kEmptyUint32 = new Uint32Array(0);
const kEmptyBigInt64 = new BigInt64Array(0);
const kEmptyBigUint64 = new BigUint64Array(0);
const kEmptyFloat32 = new Float32Array(0);
const kEmptyFloat64 = new Float64Array(0);

export class RapidbufReader {
    private m_bytes: Uint8Array = kEmptyUint8;
    protected m_root: FRapidbufHandle = 0;

    /** Protected constructor; instantiate via Rapidbuf.openReader(), RapidbufReader.open(), or subclasses. */
    protected constructor(data: Uint8Array) {
        this.reset(data);
    }

    /** Opens a read-only reader over data and validates the root table header. */
    static open(data: Uint8Array): RapidbufReader {
        return new RapidbufReader(data);
    }

    /** Rebinds this reader instance to a new byte buffer for zero-allocation reuse. */
    reset(data: Uint8Array): this {
        this.m_bytes = kEmptyUint8;
        this.m_root = 0;
        const local = toLocalUint8Array(data);
        if (local === null) {
            throw new RapidbufError(ERapidbufStatus.kInvalidBuffer, "Input buffer must be a valid Uint8Array");
        }
        this.m_bytes = local;
        try {
            this.initRoot();
        } catch (err) {
            this.m_bytes = kEmptyUint8;
            this.m_root = 0;
            throw err;
        }
        return this;
    }

    /** Returns the underlying buffer view for subclasses without transferring ownership. */
    protected rawBytes(): Uint8Array {
        return this.m_bytes;
    }

    /* ---- Field presence and nested containers (1-arg reads root, 2-arg reads specified obj) ---- */

    /** Returns true if fieldId was explicitly written on the root object. */
    has(fieldId: number): boolean;
    /** Returns true if fieldId was explicitly written on obj. */
    has(obj: FRapidbufHandle, fieldId: number): boolean;
    has(objOrFieldId: FRapidbufHandle, fieldId?: number): boolean {
        return this.resolveFieldPos(arguments.length > 1, objOrFieldId, fieldId, 1) !== 0;
    }

    /** Resolves a nested child object handle from the root object; throws kFieldMissing if absent. */
    getObject(fieldId: number): FRapidbufHandle;
    /** Resolves a nested child object handle from obj; throws kFieldMissing if absent. */
    getObject(obj: FRapidbufHandle, fieldId: number): FRapidbufHandle;
    getObject(objOrFieldId: FRapidbufHandle, fieldId?: number): FRapidbufHandle {
        const offsetPos = this.resolveFieldPos(arguments.length > 1, objOrFieldId, fieldId, 4);
        if (offsetPos === 0) this.fail(ERapidbufStatus.kFieldMissing, "Object field is missing");
        const position = this.indirect(offsetPos);
        this.verifyTable(position);
        return position;
    }

    /** Resolves an array container handle from the root object; throws kFieldMissing if absent. */
    getArray(fieldId: number): FRapidbufHandle;
    /** Resolves an array container handle from obj; throws kFieldMissing if absent. */
    getArray(obj: FRapidbufHandle, fieldId: number): FRapidbufHandle;
    getArray(objOrFieldId: FRapidbufHandle, fieldId?: number): FRapidbufHandle {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        if (arr === 0) this.fail(ERapidbufStatus.kFieldMissing, "Array field is missing");
        return arr;
    }

    /* ---- Scalar, string, and byte fields (1-arg reads root, 2-arg reads specified obj) ---- */

    /** Reads a boolean field from the root object (returns false if absent). */
    getBool(fieldId: number): boolean;
    /** Reads a boolean field from obj (returns false if absent). */
    getBool(obj: FRapidbufHandle, fieldId: number): boolean;
    getBool(objOrFieldId: FRapidbufHandle, fieldId?: number): boolean {
        const pos = this.resolveFieldPos(arguments.length > 1, objOrFieldId, fieldId, 1);
        return pos !== 0 && this.m_bytes[pos] !== 0;
    }

    /** Reads a signed 32-bit integer field from the root object (returns 0 if absent). */
    getInt32(fieldId: number): number;
    /** Reads a signed 32-bit integer field from obj (returns 0 if absent). */
    getInt32(obj: FRapidbufHandle, fieldId: number): number;
    getInt32(objOrFieldId: FRapidbufHandle, fieldId?: number): number {
        const pos = this.resolveFieldPos(arguments.length > 1, objOrFieldId, fieldId, 4);
        return pos === 0 ? 0 : this.readI32(pos);
    }

    /** Reads an unsigned 32-bit integer field from the root object (returns 0 if absent). */
    getUint32(fieldId: number): number;
    /** Reads an unsigned 32-bit integer field from obj (returns 0 if absent). */
    getUint32(obj: FRapidbufHandle, fieldId: number): number;
    getUint32(objOrFieldId: FRapidbufHandle, fieldId?: number): number {
        const pos = this.resolveFieldPos(arguments.length > 1, objOrFieldId, fieldId, 4);
        return pos === 0 ? 0 : this.readU32(pos);
    }

    /** Reads a signed 64-bit integer field from the root object (returns 0n if absent). */
    getInt64(fieldId: number): bigint;
    /** Reads a signed 64-bit integer field from obj (returns 0n if absent). */
    getInt64(obj: FRapidbufHandle, fieldId: number): bigint;
    getInt64(objOrFieldId: FRapidbufHandle, fieldId?: number): bigint {
        const pos = this.resolveFieldPos(arguments.length > 1, objOrFieldId, fieldId, 8);
        return pos === 0 ? 0n : this.readI64(pos);
    }

    /** Reads an unsigned 64-bit integer field from the root object (returns 0n if absent). */
    getUint64(fieldId: number): bigint;
    /** Reads an unsigned 64-bit integer field from obj (returns 0n if absent). */
    getUint64(obj: FRapidbufHandle, fieldId: number): bigint;
    getUint64(objOrFieldId: FRapidbufHandle, fieldId?: number): bigint {
        const pos = this.resolveFieldPos(arguments.length > 1, objOrFieldId, fieldId, 8);
        return pos === 0 ? 0n : this.readU64(pos);
    }

    /** Reads a 32-bit float field from the root object (returns 0 if absent). */
    getFloat32(fieldId: number): number;
    /** Reads a 32-bit float field from obj (returns 0 if absent). */
    getFloat32(obj: FRapidbufHandle, fieldId: number): number;
    getFloat32(objOrFieldId: FRapidbufHandle, fieldId?: number): number {
        const pos = this.resolveFieldPos(arguments.length > 1, objOrFieldId, fieldId, 4);
        return pos === 0 ? 0 : this.readF32(pos);
    }

    /** Reads a 64-bit float field from the root object (returns 0 if absent). */
    getFloat64(fieldId: number): number;
    /** Reads a 64-bit float field from obj (returns 0 if absent). */
    getFloat64(obj: FRapidbufHandle, fieldId: number): number;
    getFloat64(objOrFieldId: FRapidbufHandle, fieldId?: number): number {
        const pos = this.resolveFieldPos(arguments.length > 1, objOrFieldId, fieldId, 8);
        return pos === 0 ? 0 : this.readF64(pos);
    }

    /** Reads a UTF-8 string field from the root object; throws kFieldMissing if absent. */
    getString(fieldId: number): string;
    /** Reads a UTF-8 string field from obj; throws kFieldMissing if absent. */
    getString(obj: FRapidbufHandle, fieldId: number): string;
    getString(objOrFieldId: FRapidbufHandle, fieldId?: number): string {
        const offsetPos = this.resolveFieldPos(arguments.length > 1, objOrFieldId, fieldId, 4);
        if (offsetPos === 0) this.fail(ERapidbufStatus.kFieldMissing, "String field is missing");
        return this.stringAt(offsetPos);
    }

    /** Returns a zero-copy Uint8Array view of a byte field on the root object; throws kFieldMissing if absent. */
    getBytes(fieldId: number): Uint8Array;
    /** Returns a zero-copy Uint8Array view of a byte field on obj; throws kFieldMissing if absent. */
    getBytes(obj: FRapidbufHandle, fieldId: number): Uint8Array;
    getBytes(objOrFieldId: FRapidbufHandle, fieldId?: number): Uint8Array {
        const offsetPos = this.resolveFieldPos(arguments.length > 1, objOrFieldId, fieldId, 4);
        if (offsetPos === 0) this.fail(ERapidbufStatus.kFieldMissing, "Bytes field is missing");
        return this.bytesAt(offsetPos);
    }

    /* ---- Zero-copy typed array views on objects (returns empty view if field is missing) ---- */

    /** Returns a zero-copy Uint8Array boolean view (0/1 bytes) from the root object, or an empty view if absent. */
    getBoolView(fieldId: number): Uint8Array;
    /** Returns a zero-copy Uint8Array boolean view (0/1 bytes) from obj, or an empty view if absent. */
    getBoolView(obj: FRapidbufHandle, fieldId: number): Uint8Array;
    getBoolView(objOrFieldId: FRapidbufHandle, fieldId?: number): Uint8Array {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        return arr === 0 ? kEmptyUint8 : this.readBoolView(arr);
    }

    /** Returns a TypedArray view of an int32 array on the root object (zero-copy when 4-byte aligned, empty if absent). */
    getInt32View(fieldId: number): Int32Array;
    /** Returns a TypedArray view of an int32 array on obj (zero-copy when 4-byte aligned, empty if absent). */
    getInt32View(obj: FRapidbufHandle, fieldId: number): Int32Array;
    getInt32View(objOrFieldId: FRapidbufHandle, fieldId?: number): Int32Array {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        return arr === 0 ? kEmptyInt32 : this.readInt32View(arr);
    }

    /** Returns a TypedArray view of a uint32 array on the root object (zero-copy when 4-byte aligned, empty if absent). */
    getUint32View(fieldId: number): Uint32Array;
    /** Returns a TypedArray view of a uint32 array on obj (zero-copy when 4-byte aligned, empty if absent). */
    getUint32View(obj: FRapidbufHandle, fieldId: number): Uint32Array;
    getUint32View(objOrFieldId: FRapidbufHandle, fieldId?: number): Uint32Array {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        return arr === 0 ? kEmptyUint32 : this.readUint32View(arr);
    }

    /** Returns a TypedArray view of an int64 array on the root object (zero-copy when 8-byte aligned, empty if absent). */
    getInt64View(fieldId: number): BigInt64Array;
    /** Returns a TypedArray view of an int64 array on obj (zero-copy when 8-byte aligned, empty if absent). */
    getInt64View(obj: FRapidbufHandle, fieldId: number): BigInt64Array;
    getInt64View(objOrFieldId: FRapidbufHandle, fieldId?: number): BigInt64Array {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        return arr === 0 ? kEmptyBigInt64 : this.readInt64View(arr);
    }

    /** Returns a TypedArray view of a uint64 array on the root object (zero-copy when 8-byte aligned, empty if absent). */
    getUint64View(fieldId: number): BigUint64Array;
    /** Returns a TypedArray view of a uint64 array on obj (zero-copy when 8-byte aligned, empty if absent). */
    getUint64View(obj: FRapidbufHandle, fieldId: number): BigUint64Array;
    getUint64View(objOrFieldId: FRapidbufHandle, fieldId?: number): BigUint64Array {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        return arr === 0 ? kEmptyBigUint64 : this.readUint64View(arr);
    }

    /** Returns a TypedArray view of a float32 array on the root object (zero-copy when 4-byte aligned, empty if absent). */
    getFloat32View(fieldId: number): Float32Array;
    /** Returns a TypedArray view of a float32 array on obj (zero-copy when 4-byte aligned, empty if absent). */
    getFloat32View(obj: FRapidbufHandle, fieldId: number): Float32Array;
    getFloat32View(objOrFieldId: FRapidbufHandle, fieldId?: number): Float32Array {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        return arr === 0 ? kEmptyFloat32 : this.readFloat32View(arr);
    }

    /** Returns a TypedArray view of a float64 array on the root object (zero-copy when 8-byte aligned, empty if absent). */
    getFloat64View(fieldId: number): Float64Array;
    /** Returns a TypedArray view of a float64 array on obj (zero-copy when 8-byte aligned, empty if absent). */
    getFloat64View(obj: FRapidbufHandle, fieldId: number): Float64Array;
    getFloat64View(objOrFieldId: FRapidbufHandle, fieldId?: number): Float64Array {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        return arr === 0 ? kEmptyFloat64 : this.readFloat64View(arr);
    }

    /* ---- JS Array readers on objects (returns [] if field is missing) ---- */

    /** Reads a boolean array field from the root object as boolean[] (returns [] if absent). */
    getBoolArray(fieldId: number): boolean[];
    /** Reads a boolean array field from obj as boolean[] (returns [] if absent). */
    getBoolArray(obj: FRapidbufHandle, fieldId: number): boolean[];
    getBoolArray(objOrFieldId: FRapidbufHandle, fieldId?: number): boolean[] {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        return arr === 0 ? [] : this.readBoolArray(arr);
    }

    /** Reads an int32 array field from the root object as number[] (returns [] if absent). */
    getInt32Array(fieldId: number): number[];
    /** Reads an int32 array field from obj as number[] (returns [] if absent). */
    getInt32Array(obj: FRapidbufHandle, fieldId: number): number[];
    getInt32Array(objOrFieldId: FRapidbufHandle, fieldId?: number): number[] {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        return arr === 0 ? [] : this.readInt32Array(arr);
    }

    /** Reads a uint32 array field from the root object as number[] (returns [] if absent). */
    getUint32Array(fieldId: number): number[];
    /** Reads a uint32 array field from obj as number[] (returns [] if absent). */
    getUint32Array(obj: FRapidbufHandle, fieldId: number): number[];
    getUint32Array(objOrFieldId: FRapidbufHandle, fieldId?: number): number[] {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        return arr === 0 ? [] : this.readUint32Array(arr);
    }

    /** Reads an int64 array field from the root object as bigint[] (returns [] if absent). */
    getInt64Array(fieldId: number): bigint[];
    /** Reads an int64 array field from obj as bigint[] (returns [] if absent). */
    getInt64Array(obj: FRapidbufHandle, fieldId: number): bigint[];
    getInt64Array(objOrFieldId: FRapidbufHandle, fieldId?: number): bigint[] {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        return arr === 0 ? [] : this.readInt64Array(arr);
    }

    /** Reads a uint64 array field from the root object as bigint[] (returns [] if absent). */
    getUint64Array(fieldId: number): bigint[];
    /** Reads a uint64 array field from obj as bigint[] (returns [] if absent). */
    getUint64Array(obj: FRapidbufHandle, fieldId: number): bigint[];
    getUint64Array(objOrFieldId: FRapidbufHandle, fieldId?: number): bigint[] {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        return arr === 0 ? [] : this.readUint64Array(arr);
    }

    /** Reads a float32 array field from the root object as number[] (returns [] if absent). */
    getFloat32Array(fieldId: number): number[];
    /** Reads a float32 array field from obj as number[] (returns [] if absent). */
    getFloat32Array(obj: FRapidbufHandle, fieldId: number): number[];
    getFloat32Array(objOrFieldId: FRapidbufHandle, fieldId?: number): number[] {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        return arr === 0 ? [] : this.readFloat32Array(arr);
    }

    /** Reads a float64 array field from the root object as number[] (returns [] if absent). */
    getFloat64Array(fieldId: number): number[];
    /** Reads a float64 array field from obj as number[] (returns [] if absent). */
    getFloat64Array(obj: FRapidbufHandle, fieldId: number): number[];
    getFloat64Array(objOrFieldId: FRapidbufHandle, fieldId?: number): number[] {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        return arr === 0 ? [] : this.readFloat64Array(arr);
    }

    /** Reads a UTF-8 string array field from the root object as string[] (returns [] if absent). */
    getStringArray(fieldId: number): string[];
    /** Reads a UTF-8 string array field from obj as string[] (returns [] if absent). */
    getStringArray(obj: FRapidbufHandle, fieldId: number): string[];
    getStringArray(objOrFieldId: FRapidbufHandle, fieldId?: number): string[] {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        return arr === 0 ? [] : this.readStringArray(arr);
    }

    /** Reads a byte-vector array field from the root object as zero-copy Uint8Array[] views (returns [] if absent). */
    getBytesArray(fieldId: number): Uint8Array[];
    /** Reads a byte-vector array field from obj as zero-copy Uint8Array[] views (returns [] if absent). */
    getBytesArray(obj: FRapidbufHandle, fieldId: number): Uint8Array[];
    getBytesArray(objOrFieldId: FRapidbufHandle, fieldId?: number): Uint8Array[] {
        const arr = this.resolveArrayField(arguments.length > 1, objOrFieldId, fieldId);
        return arr === 0 ? [] : this.readBytesArray(arr);
    }

    /* ---- Array handle element & bulk access (pass handle from getArray / getArrayArray) ---- */

    /** Returns the element count of an array container handle. */
    arraySize(arr: FRapidbufHandle): number {
        return this.vectorCount(this.arrayPosition(arr), 1);
    }

    /** Reads the UTF-8 string element at index from an array handle. */
    getArrayString(arr: FRapidbufHandle, index: number): string {
        return this.stringAt(this.arrayElementOffset(arr, index));
    }

    /** Returns a zero-copy Uint8Array view of the byte vector element at index from an array handle. */
    getArrayBytes(arr: FRapidbufHandle, index: number): Uint8Array {
        return this.bytesAt(this.arrayElementOffset(arr, index));
    }

    /** Resolves the nested object handle at index from an array handle. */
    getArrayObject(arr: FRapidbufHandle, index: number): FRapidbufHandle {
        const position = this.indirect(this.arrayElementOffset(arr, index));
        this.verifyTable(position);
        return position;
    }

    /** Resolves the nested child array handle at index from a 2D/nested array handle. */
    getArrayArray(arr: FRapidbufHandle, index: number): FRapidbufHandle {
        const position = this.indirect(this.arrayElementOffset(arr, index));
        this.vectorCount(position, 1);
        return position | kArrayHandleFlag;
    }

    /** Returns a zero-copy Uint8Array boolean view (0/1 bytes) for an array handle. */
    readBoolView(arr: FRapidbufHandle): Uint8Array {
        const vectorPos = this.arrayPosition(arr);
        const count = this.vectorCount(vectorPos, 1);
        if (count === 0) return kEmptyUint8;
        const dataPos = vectorPos + 4;
        return this.m_bytes.subarray(dataPos, dataPos + count);
    }

    /** Returns an Int32Array view for an array handle (zero-copy when 4-byte aligned). */
    readInt32View(arr: FRapidbufHandle): Int32Array {
        return this.readScalarView(arr, 4, Int32Array, kEmptyInt32);
    }

    /** Returns a Uint32Array view for an array handle (zero-copy when 4-byte aligned). */
    readUint32View(arr: FRapidbufHandle): Uint32Array {
        return this.readScalarView(arr, 4, Uint32Array, kEmptyUint32);
    }

    /** Returns a BigInt64Array view for an array handle (zero-copy when 8-byte aligned). */
    readInt64View(arr: FRapidbufHandle): BigInt64Array {
        return this.readScalarView(arr, 8, BigInt64Array, kEmptyBigInt64);
    }

    /** Returns a BigUint64Array view for an array handle (zero-copy when 8-byte aligned). */
    readUint64View(arr: FRapidbufHandle): BigUint64Array {
        return this.readScalarView(arr, 8, BigUint64Array, kEmptyBigUint64);
    }

    /** Returns a Float32Array view for an array handle (zero-copy when 4-byte aligned). */
    readFloat32View(arr: FRapidbufHandle): Float32Array {
        return this.readScalarView(arr, 4, Float32Array, kEmptyFloat32);
    }

    /** Returns a Float64Array view for an array handle (zero-copy when 8-byte aligned). */
    readFloat64View(arr: FRapidbufHandle): Float64Array {
        return this.readScalarView(arr, 8, Float64Array, kEmptyFloat64);
    }

    /** Reads an array handle as boolean[] directly from wire bytes without intermediate TypedArray allocation. */
    readBoolArray(arr: FRapidbufHandle): boolean[] {
        const vectorPos = this.arrayPosition(arr);
        const count = this.vectorCount(vectorPos, 1);
        if (count === 0) return [];
        const dataPos = vectorPos + 4;
        const b = this.m_bytes;
        const result = new Array<boolean>(count);
        for (let i = 0; i < count; ++i) result[i] = b[dataPos + i] !== 0;
        return result;
    }

    /** Reads an array handle as number[] (int32) directly from wire bytes. */
    readInt32Array(arr: FRapidbufHandle): number[] {
        const vectorPos = this.arrayPosition(arr);
        const count = this.vectorCount(vectorPos, 4);
        if (count === 0) return [];
        let pos = vectorPos + 4;
        const result = new Array<number>(count);
        for (let i = 0; i < count; ++i, pos += 4) result[i] = this.readI32(pos);
        return result;
    }

    /** Reads an array handle as number[] (uint32) directly from wire bytes. */
    readUint32Array(arr: FRapidbufHandle): number[] {
        const vectorPos = this.arrayPosition(arr);
        const count = this.vectorCount(vectorPos, 4);
        if (count === 0) return [];
        let pos = vectorPos + 4;
        const result = new Array<number>(count);
        for (let i = 0; i < count; ++i, pos += 4) result[i] = this.readU32(pos);
        return result;
    }

    /** Reads an array handle as bigint[] (int64) directly from wire bytes. */
    readInt64Array(arr: FRapidbufHandle): bigint[] {
        const vectorPos = this.arrayPosition(arr);
        const count = this.vectorCount(vectorPos, 8);
        if (count === 0) return [];
        let pos = vectorPos + 4;
        const result = new Array<bigint>(count);
        for (let i = 0; i < count; ++i, pos += 8) result[i] = this.readI64(pos);
        return result;
    }

    /** Reads an array handle as bigint[] (uint64) directly from wire bytes. */
    readUint64Array(arr: FRapidbufHandle): bigint[] {
        const vectorPos = this.arrayPosition(arr);
        const count = this.vectorCount(vectorPos, 8);
        if (count === 0) return [];
        let pos = vectorPos + 4;
        const result = new Array<bigint>(count);
        for (let i = 0; i < count; ++i, pos += 8) result[i] = this.readU64(pos);
        return result;
    }

    /** Reads an array handle as number[] (float32) directly from wire bytes. */
    readFloat32Array(arr: FRapidbufHandle): number[] {
        const vectorPos = this.arrayPosition(arr);
        const count = this.vectorCount(vectorPos, 4);
        if (count === 0) return [];
        let pos = vectorPos + 4;
        const result = new Array<number>(count);
        for (let i = 0; i < count; ++i, pos += 4) result[i] = this.readF32(pos);
        return result;
    }

    /** Reads an array handle as number[] (float64) directly from wire bytes. */
    readFloat64Array(arr: FRapidbufHandle): number[] {
        const vectorPos = this.arrayPosition(arr);
        const count = this.vectorCount(vectorPos, 8);
        if (count === 0) return [];
        let pos = vectorPos + 4;
        const result = new Array<number>(count);
        for (let i = 0; i < count; ++i, pos += 8) result[i] = this.readF64(pos);
        return result;
    }

    /** Reads an array handle as string[] directly from wire bytes. */
    readStringArray(arr: FRapidbufHandle): string[] {
        const vectorPos = this.arrayPosition(arr);
        const count = this.vectorCount(vectorPos, 4);
        if (count === 0) return [];
        let pos = vectorPos + 4;
        const result = new Array<string>(count);
        for (let i = 0; i < count; ++i, pos += 4) result[i] = this.stringAt(pos);
        return result;
    }

    /** Reads an array handle as zero-copy Uint8Array[] views directly from wire bytes. */
    readBytesArray(arr: FRapidbufHandle): Uint8Array[] {
        const vectorPos = this.arrayPosition(arr);
        const count = this.vectorCount(vectorPos, 4);
        if (count === 0) return [];
        let pos = vectorPos + 4;
        const result = new Array<Uint8Array>(count);
        for (let i = 0; i < count; ++i, pos += 4) result[i] = this.bytesAt(pos);
        return result;
    }

    /* ---- Low-level wire decoding & bounds validation ---- */

    private initRoot(): void {
        const root = this.rootTable();
        this.verifyTable(root);
        this.m_root = root;
    }

    private readU16(pos: number): number {
        const b = this.m_bytes;
        return b[pos] | (b[pos + 1] << 8);
    }

    private readI32(pos: number): number {
        const b = this.m_bytes;
        return b[pos] | (b[pos + 1] << 8) | (b[pos + 2] << 16) | (b[pos + 3] << 24);
    }

    private readU32(pos: number): number {
        return this.readI32(pos) >>> 0;
    }

    private readF32(pos: number): number {
        g_scratchI32[0] = this.readI32(pos);
        return g_scratchF32[0];
    }

    private readF64(pos: number): number {
        g_scratchI32[0] = this.readI32(pos);
        g_scratchI32[1] = this.readI32(pos + 4);
        return g_scratchF64[0];
    }

    private readI64(pos: number): bigint {
        g_scratchI32[0] = this.readI32(pos);
        g_scratchI32[1] = this.readI32(pos + 4);
        return g_scratchI64[0];
    }

    private readU64(pos: number): bigint {
        g_scratchI32[0] = this.readI32(pos);
        g_scratchI32[1] = this.readI32(pos + 4);
        return g_scratchU64[0];
    }

    private fail(status: ERapidbufStatus, message: string): never {
        throw new RapidbufError(status, message);
    }

    private invalid(message: string): never {
        return this.fail(ERapidbufStatus.kInvalidBuffer, message);
    }

    private guard(pos: number, size: number): void {
        if (pos < 0 || size < 0 || pos + size > this.m_bytes.byteLength || (pos | 0) !== pos || (size | 0) !== size) {
            this.invalid("Buffer access out of bounds");
        }
    }

    private objectPosition(obj: FRapidbufHandle): number {
        if (typeof obj !== "number" || (obj | 0) !== obj || (obj & kArrayHandleFlag) !== 0 || obj < 4 || obj > this.m_bytes.byteLength - 4) {
            this.fail(ERapidbufStatus.kInvalidHandle, "Invalid object container handle");
        }
        return obj;
    }

    private arrayPosition(arr: FRapidbufHandle): number {
        if (typeof arr !== "number" || (arr | 0) !== arr || (arr & kArrayHandleFlag) === 0) {
            this.fail(ERapidbufStatus.kInvalidHandle, "Expected an array container handle");
        }
        const pos = arr ^ kArrayHandleFlag;
        if (pos < 4 || pos > this.m_bytes.byteLength - 4) {
            this.fail(ERapidbufStatus.kInvalidHandle, "Invalid array container handle");
        }
        return pos;
    }

    private rootTable(): number {
        if (this.m_bytes.byteLength > FWireMaxBufferSize) {
            this.invalid("Input buffer exceeds maximum size");
        }
        this.guard(0, 4);
        const root = this.readU32(0);
        if (root < 4) this.invalid("Invalid root table offset");
        this.guard(root, 4);
        return root;
    }

    private verifyTable(tablePos: number): void {
        this.guard(tablePos, 4);
        const vtablePos = tablePos - this.readI32(tablePos);
        this.guard(vtablePos, 4);
        const vtableSize = this.readU16(vtablePos);
        const objectSize = this.readU16(vtablePos + 2);
        if (vtableSize < 4 || (vtableSize & 1) !== 0 || objectSize < 4) this.invalid("Malformed table header");
        this.guard(vtablePos, vtableSize);
        this.guard(tablePos, objectSize);
    }

    /** Resolves (fieldId) or (obj, fieldId) to an absolute inline field offset and validates inline bounds; returns 0 if absent. */
    private resolveFieldPos(hasObjArg: boolean, objOrFieldId: FRapidbufHandle, fieldId: number | undefined, minWidth: number): number {
        const tablePos = this.objectPosition(hasObjArg ? objOrFieldId : this.m_root);
        const id = (hasObjArg ? fieldId : objOrFieldId) as number;
        const slot = wireSlot(id);
        if (slot === 0) this.fail(ERapidbufStatus.kOutOfRange, "fieldId is out of valid range (0..32764)");
        this.guard(tablePos, 4);
        const vtablePos = tablePos - this.readI32(tablePos);
        this.guard(vtablePos, 4);
        const vtableSize = this.readU16(vtablePos);
        const objectSize = this.readU16(vtablePos + 2);
        if (vtableSize < 4 || (vtableSize & 1) !== 0 || objectSize < 4) this.invalid("Malformed table header");
        if (slot >= vtableSize) return 0;
        this.guard(vtablePos + slot, 2);
        const offset = this.readU16(vtablePos + slot);
        if (offset === 0) return 0;
        if (offset < 4 || offset + minWidth > objectSize) this.invalid("Field offset out of table inline bounds");
        const pos = tablePos + offset;
        this.guard(pos, minWidth);
        return pos;
    }

    private resolveArrayField(hasObjArg: boolean, objOrFieldId: FRapidbufHandle, fieldId: number | undefined): FRapidbufHandle {
        const offsetPos = this.resolveFieldPos(hasObjArg, objOrFieldId, fieldId, 4);
        if (offsetPos === 0) return 0;
        const position = this.indirect(offsetPos);
        this.vectorCount(position, 1);
        return position | kArrayHandleFlag;
    }

    private indirect(offsetPos: number): number {
        this.guard(offsetPos, 4);
        const relative = this.readU32(offsetPos);
        if (relative === 0) this.invalid("Null relative offset");
        const target = offsetPos + relative;
        this.guard(target, 4);
        return target;
    }

    private stringAt(offsetPos: number): string {
        const stringPos = this.indirect(offsetPos);
        const size = this.readU32(stringPos);
        const start = stringPos + 4;
        this.guard(start, size + 1);
        const bytes = this.m_bytes;
        if (bytes[start + size] !== 0) this.invalid("String is missing NUL terminator");
        if (size === 0) return "";
        /* Short ASCII fast path: skip subarray allocation and TextDecoder boundary call. */
        if (size <= 48) {
            const end = start + size;
            let isAscii = true;
            for (let i = start; i < end; ++i) {
                if (bytes[i] >= 0x80) {
                    isAscii = false;
                    break;
                }
            }
            if (isAscii) {
                let out = "";
                for (let i = start; i < end; ++i) {
                    out += String.fromCharCode(bytes[i]);
                }
                return out;
            }
        }
        return utf8Decode(bytes.subarray(start, start + size));
    }

    private vectorCount(vectorPos: number, elementSize: number): number {
        this.guard(vectorPos, 4);
        const count = this.readU32(vectorPos);
        this.guard(vectorPos + 4, count * elementSize);
        return count;
    }

    private bytesAt(offsetPos: number): Uint8Array {
        const vectorPos = this.indirect(offsetPos);
        const count = this.vectorCount(vectorPos, 1);
        const dataPos = vectorPos + 4;
        return this.m_bytes.subarray(dataPos, dataPos + count);
    }

    private arrayElementOffset(arr: FRapidbufHandle, index: number): number {
        const vectorPos = this.arrayPosition(arr);
        const count = this.vectorCount(vectorPos, 4);
        if (typeof index !== "number" || (index | 0) !== index || index < 0 || index >= count) {
            this.fail(ERapidbufStatus.kOutOfRange, "Array index out of bounds");
        }
        return vectorPos + 4 + index * 4;
    }

    /** Borrows the underlying ArrayBuffer when naturally aligned; copies into an aligned buffer otherwise. */
    private readScalarView<T extends NumericArray>(
        arr: FRapidbufHandle,
        elementSize: number,
        ctor: new (buffer: ArrayBufferLike, byteOffset: number, length: number) => T,
        empty: T,
    ): T {
        const vectorPos = this.arrayPosition(arr);
        const count = this.vectorCount(vectorPos, elementSize);
        if (count === 0) return empty;
        const dataPos = vectorPos + 4;
        const bytes = this.m_bytes;
        const start = bytes.byteOffset + dataPos;
        if (start % elementSize === 0) return new ctor(bytes.buffer, start, count);
        const byteLength = count * elementSize;
        const aligned = new ArrayBuffer(byteLength);
        new Uint8Array(aligned).set(bytes.subarray(dataPos, dataPos + byteLength));
        return new ctor(aligned, 0, count);
    }
}
