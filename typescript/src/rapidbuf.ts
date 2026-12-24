/**
 * Static entry point for the pure TypeScript Rapidbuf binary codec.
 * Creates streaming FlatBuffers-compatible object builders and opens zero-allocation readers.
 */
import { RapidbufBuilder } from "./rapidbuf.builder.js";
import { RapidbufReader } from "./rapidbuf.reader.js";

const kAbiVersion = 1;
const kProtoVersion = 1;

export class Rapidbuf {
    /** Cross-language C ABI compatibility version. */
    static abiVersion(): number {
        return kAbiVersion;
    }

    /** Wire protocol version. */
    static protoVersion(): number {
        return kProtoVersion;
    }

    /** Creates a new streaming binary object builder with the root object automatically opened. */
    static createBuilder(): RapidbufBuilder {
        return RapidbufBuilder.create();
    }

    /** Opens a zero-allocation read-only binary object reader over an existing buffer. */
    static openReader(data: Uint8Array): RapidbufReader {
        return RapidbufReader.open(data);
    }
}
