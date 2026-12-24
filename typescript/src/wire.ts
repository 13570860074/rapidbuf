/** Native FlatBuffers vtable layout constants and shared low-level codec primitives. */
import { ERapidbufStatus, RapidbufError } from "./types.js";

/** Maximum valid business field ID (vtable byte length must fit in uint16). */
export const FWireMaxFieldId = 32764;

/** Maximum container nesting depth allowed by RapidbufBuilder. */
export const FWireMaxDepth = 64;

/**
 * Maximum buffer byte length (< 1 GiB).
 * Bit 30 (0x40000000) of 32-bit signed integers (V8 Smi) is reserved for Reader array handle tagging.
 */
export const FWireMaxBufferSize = 0x3fffffff;

/** @internal Shared 8-byte type-punning scratch buffer (avoids DataView allocations on little-endian hosts). */
const g_scratchBuffer = new ArrayBuffer(8);
/** @internal */
export const g_scratchI32 = new Int32Array(g_scratchBuffer);
/** @internal */
export const g_scratchF32 = new Float32Array(g_scratchBuffer);
/** @internal */
export const g_scratchF64 = new Float64Array(g_scratchBuffer);
/** @internal */
export const g_scratchI64 = new BigInt64Array(g_scratchBuffer);
/** @internal */
export const g_scratchU64 = new BigUint64Array(g_scratchBuffer);

const g_objectToString = Object.prototype.toString;

interface ITextEncoder {
    encode(input?: string): Uint8Array;
}

interface ITextDecoder {
    decode(input?: Uint8Array): string;
}

type FTextEncoderCtor = new () => ITextEncoder;
type FTextDecoderCtor = new (label?: string, options?: { ignoreBOM?: boolean }) => ITextDecoder;

let g_textEncoder: ITextEncoder | null = null;
let g_textDecoder: ITextDecoder | null = null;

/**
 * @internal Checks whether an ArrayBufferView is backed by a detached ArrayBuffer.
 * Zero overhead when view.byteLength > 0 or view.buffer.byteLength > 0.
 */
export function isDetachedView(view: ArrayBufferView): boolean {
    if (view.byteLength > 0 || view.buffer.byteLength > 0) {
        return false;
    }
    const buf = view.buffer as { detached?: boolean };
    if (typeof buf.detached === "boolean") {
        return buf.detached;
    }
    try {
        new Uint8Array(view.buffer, 0, 0);
        return false;
    } catch {
        return true;
    }
}

/**
 * @internal Checks whether value is a same-realm or cross-realm TypedArray matching expectedTag
 * (e.g. "[object Float64Array]"), throwing kInvalidArgument if its underlying ArrayBuffer is detached.
 */
export function isTypedArrayView(value: unknown, expectedTag: string): value is ArrayBufferView {
    if (!ArrayBuffer.isView(value) || g_objectToString.call(value) !== expectedTag) {
        return false;
    }
    if (isDetachedView(value)) {
        throw new RapidbufError(ERapidbufStatus.kInvalidArgument, "TypedArray is backed by a detached ArrayBuffer");
    }
    return true;
}

/**
 * @internal Normalizes a same-realm or cross-realm Uint8Array / Node Buffer (Workers, iframes,
 * Electron contextBridge, VM contexts) into a pure local-realm Uint8Array view with zero byte copying;
 * returns null if value is not a Uint8Array view or is backed by a detached ArrayBuffer.
 */
export function toLocalUint8Array(value: unknown): Uint8Array | null {
    if (value instanceof Uint8Array) {
        if (isDetachedView(value)) return null;
        return value.constructor === Uint8Array
            ? value
            : new Uint8Array(value.buffer, value.byteOffset, value.byteLength);
    }
    if (ArrayBuffer.isView(value) && g_objectToString.call(value) === "[object Uint8Array]") {
        if (isDetachedView(value)) return null;
        return new Uint8Array(value.buffer, value.byteOffset, value.byteLength);
    }
    return null;
}

/** @internal Encodes a string as UTF-8 using a lazily cached global TextEncoder without DOM/Node type dependencies. */
export function utf8Encode(text: string): Uint8Array {
    let encoder = g_textEncoder;
    if (encoder === null) {
        const Ctor = (globalThis as { TextEncoder?: FTextEncoderCtor }).TextEncoder;
        if (Ctor === undefined) {
            throw new RapidbufError(ERapidbufStatus.kInvalidState, "TextEncoder is not available in this runtime");
        }
        encoder = new Ctor();
        g_textEncoder = encoder;
    }
    return encoder.encode(text);
}

/**
 * @internal Decodes UTF-8 bytes using a lazily cached global TextDecoder, preserving leading U+FEFF characters
 * and falling back cleanly when backed by a SharedArrayBuffer in runtimes that disallow shared BufferSources.
 */
export function utf8Decode(bytes: Uint8Array): string {
    let decoder = g_textDecoder;
    if (decoder === null) {
        const Ctor = (globalThis as { TextDecoder?: FTextDecoderCtor }).TextDecoder;
        if (Ctor === undefined) {
            throw new RapidbufError(ERapidbufStatus.kInvalidState, "TextDecoder is not available in this runtime");
        }
        decoder = new Ctor("utf-8", { ignoreBOM: true });
        g_textDecoder = decoder;
    }
    try {
        return decoder.decode(bytes);
    } catch {
        return decoder.decode(bytes.slice());
    }
}

/** @internal Maps a business fieldId to its FlatBuffers vtable byte offset; returns 0 if out of range. */
export function wireSlot(fieldId: number): number {
    if (typeof fieldId !== "number" || (fieldId | 0) !== fieldId || fieldId < 0 || fieldId > FWireMaxFieldId) {
        return 0;
    }
    return 4 + (fieldId << 1);
}
