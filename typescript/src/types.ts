/**
 * Public type definitions; status codes match rapidbuf.h 1:1.
 */

/** Status codes returned by RapidbufError.status(). */
export enum ERapidbufStatus {
    kOk = 0,
    kInvalidArgument = 1,
    kInvalidBuffer = 2,
    kFieldMissing = 3,
    kTypeMismatch = 4,
    kOutOfRange = 5,
    kInvalidHandle = 6,
    kInvalidState = 7,
    kBufferTooSmall = 8,
    kOutOfMemory = 9,
    kIncomplete = 10,
}

/** Opaque container handle (object or array offset within a Reader); 0 denotes an invalid handle. */
export type FRapidbufHandle = number;

/** Error thrown by RapidbufBuilder and RapidbufReader operations. */
export class RapidbufError extends Error {
    private readonly m_status: ERapidbufStatus;

    /** Constructs a Rapidbuf error with a typed status code and human-readable message. */
    constructor(status: ERapidbufStatus, message: string) {
        super(message);
        this.name = "RapidbufError";
        this.m_status = status;
    }

    /** Returns the numeric status code matching the Rapidbuf C ABI. */
    status(): ERapidbufStatus {
        return this.m_status;
    }
}
