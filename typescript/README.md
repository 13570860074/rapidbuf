English | [简体中文](./README.zh-CN.md)

# rapidbuf

`rapidbuf` is a **zero-dependency** pure TypeScript binary object builder and reader that produces and consumes standard FlatBuffers tables and vectors without precompiled `.fbs` schemas or code generation.

Designed for high-throughput structured binary payloads across modern browsers, Web Workers, Electron, Node.js (`>=18`), Deno, and Bun on little-endian platforms, it pairs a stack-based streaming writer (`RapidbufBuilder`) with a zero-parse, zero-allocation random-access reader (`RapidbufReader`).

## Features

- **RapidJSON-like streaming ergonomics**: Top-down stack-based streaming writes (`beginObject`/`endObject`, `beginArray`/`endArray`, `set*`/`add*`) and direct field reads closely mirror `RapidJSON`'s `Writer` / reader workflow (simply replacing string keys with integer `fieldId` enums), without raw `FlatBufferBuilder`'s bottom-up child-offset ordering constraint.
- **Zero runtime dependencies**: Built directly over `Uint8Array` without `flatbuffers` runtime packages, `DataView`, or Node-only APIs.
- **Schema-less FlatBuffers wire format**: Business `fieldId` (`0..32764`) maps directly to FlatBuffers vtable slots; outputs are byte-compatible with native FlatBuffers tables and vectors.
- **Zero-parse random-access reads**: `openReader` validates only the root table header with zero DOM tree allocation; fields are resolved in `O(1)` via vtable offsets, and aligned numeric vectors (`Float64Array`, `Int32Array`, etc.) borrow the input buffer directly without copying.
- **Instance reuse**: Both `RapidbufBuilder.reset()` and `RapidbufReader.reset(data)` reuse internal buffers for zero-allocation hot paths.

## Installation

```bash
npm install rapidbuf
```

## Quick Start

```ts
import { Rapidbuf } from "rapidbuf";

const enum ERoot {
    Id = 0,
    Name = 1,
    Coords = 2,
    Entity = 3,
}
const enum EEntity {
    Title = 0,
    Tags = 1,
}
const enum ETag {
    Code = 0,
    Label = 1,
}

// 1. Build binary payload (root object opens automatically)
const builder = Rapidbuf.createBuilder();
builder.setInt32(ERoot.Id, 42);
builder.setString(ERoot.Name, "part-A");
builder.setFloat64Array(ERoot.Coords, [10.5, 20.5, 30.5]);

builder.beginObject(ERoot.Entity);
    builder.setString(EEntity.Title, "solid");
    builder.beginArray(EEntity.Tags);
        builder.beginObject(); // Array elements omit fieldId
            builder.setInt32(ETag.Code, 1);
            builder.setString(ETag.Label, "primary");
        builder.endObject();
    builder.endArray();
builder.endObject();

const bytes = builder.finish(); // Or builder.finishView() for zero-copy borrowing

// 2. Read binary payload without parsing an object tree
const reader = Rapidbuf.openReader(bytes);
const id = reader.getInt32(ERoot.Id);               // 42
const name = reader.getString(ERoot.Name);          // "part-A"
const coords = reader.getFloat64View(ERoot.Coords); // Float64Array [10.5, 20.5, 30.5]

const entity = reader.getObject(ERoot.Entity);
const title = reader.getString(entity, EEntity.Title); // "solid"

const tags = reader.getArray(entity, EEntity.Tags);
for (let i = 0, n = reader.arraySize(tags); i < n; ++i) {
    const tag = reader.getArrayObject(tags, i);
    reader.getInt32(tag, ETag.Code);   // 1
    reader.getString(tag, ETag.Label); // "primary"
}
```

## Wire & Semantics Notes

- **Field IDs & Limits**: Object fields use unique integers in `0..32764` (`FWireMaxFieldId`). Sparse large IDs grow the vtable proportionally to the highest ID written; prefer compact sequential IDs for performance-sensitive protocols. Maximum container nesting depth is `64` (`FWireMaxDepth`), and maximum buffer size is `0x3fffffff` bytes (`FWireMaxBufferSize`, `< 1 GiB`).
- **Explicit Default Retention**: Explicitly written scalar defaults (`0` or `false`) are always written to the table and vtable (`reader.has(fieldId)` returns `true`). Unwritten scalar fields return `0` (or `false` for booleans) and `reader.has(fieldId)` returns `false`.
- **Missing Container / String / Bytes Behavior**:
  - `getString`, `getBytes`, `getObject`, and `getArray` throw `RapidbufError` with `ERapidbufStatus.kFieldMissing` when a field was not written (written empty strings still return `""`).
  - `get*View` and `get*Array` convenience readers on objects return an empty view / `[]` when the array field was omitted.
- **Homogeneous Arrays**: All elements in an array must share the same type (`bool`, `int32`, `uint32`, `int64`, `uint64`, `float32`, `float64`, `string`, `bytes`, `object`, or nested `array`). Empty arrays (`beginArray(id).endArray()` or `set*Array(id, [])`) serialize as native empty vectors without element type tags.
- **Buffer Lifetime**: `getBytes` and aligned `get*View` / `read*View` methods borrow the input `Uint8Array`'s underlying `ArrayBuffer` (unaligned views automatically copy into an aligned buffer). Keep the input buffer unmodified while views remain in use. `setBytes` / `addBytes` copy inputs immediately on write.
- **Untrusted Input**: `openReader` validates the root table header and performs bounds checking on every field and vector access, throwing `RapidbufError` on malformed data without leaking raw runtime errors.

## Scripts

```bash
npm run build
npm test
npm run pack:check
```

## License

Apache-2.0
