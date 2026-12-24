English | [简体中文](./README.zh-CN.md)

# Rapidbuf

`Rapidbuf` is a binary object serialization and random-access reading library. Its native core exposes a stable C ABI for streaming object, array, and scalar encoding/decoding, where business fields are addressed by caller-defined `field_id`s. C and C++ share the same native implementation via a dynamic (or static) library, while TypeScript, C#, and Python provide pure native zero-dependency implementations in each language. Internally, the native core uses FlatBuffers for wire encoding, without exposing C++ or FlatBuffers types in public headers or to callers.

## Core Features & Mechanisms

- **RapidJSON-like Schema-less Streaming Ergonomics**: No `.fbs` / `.proto` schema files or code-generation build steps required. Writing uses a top-down stack-based streaming API (`beginObject`/`endObject`, `beginArray`/`endArray`, `set*`/`add*`) closely modeled after `RapidJSON`'s `Writer` (`StartObject`/`EndObject`, `StartArray`/`EndArray`), eliminating raw `FlatBufferBuilder`'s bottom-up constraint of serializing child strings, vectors, and sub-tables before opening the parent table. Existing RapidJSON / JSON serialization code can migrate to high-speed binary encoding simply by replacing string keys with integer `field_id` enums.
- **Standard FlatBuffers Wire Compatibility**: Business `field_id`s (`0..32764`) map directly to FlatBuffers `vtable` slots with zero string-key overhead; buffers are byte-for-byte bidirectionally compatible with native C/C++ FlatBuffers `Table` / `vector` accessors and `.fbs`-generated code.
- **Zero-Parse `O(1)` Random Access & Zero-Copy Views**: Unlike `RapidJSON`'s `Document::Parse`, which scans the entire payload to allocate an in-memory DOM tree, `Reader` validates only the root table header on open with zero heap allocations. Fields resolve in `O(1)` via `vtable` offsets, and strings, byte slices, and numeric arrays (`double[]`, `int32[]`, etc.) borrow zero-copy views directly from the input buffer.
- **Unified Cross-Language API**: C and C++ share a stable C ABI native core (supporting both static/shared CMake linking and runtime dynamic loading, compatible down to C99 / C++03), while TypeScript (npm `rapidbuf`), C# (`net20..net8.0`), and Python (`3.9+`) provide API-aligned, pure native implementations with zero third-party runtime dependencies.
- **Zero-Allocation Hot-Path Reuse**: The native core includes thread-local `Builder` reuse slots and zero-copy `finishView` output borrowing, and the C++, TypeScript, C#, and Python APIs all support `reset()` instance reuse.

## Directory Layout

```text
rapidbuf/
├── CMakeLists.txt
├── CMakePresets.json
├── 3rdparty/
│   └── flatbuffers-25.12.19/ # Vendored FlatBuffers C++ headers (private to the native core)
├── include/
│   ├── rapidbuf.h          # Public C ABI, status codes, handles, and views
│   └── rapidbuf.hpp        # C++03 OOP wrapper (rapidbuf::Builder / Reader, static & dynamic modes)
├── src/
│   ├── detail.h            # Internal helpers and version constant declarations
│   ├── rapidbuf.cpp        # Public version entry points
│   ├── builder.cpp         # Streaming Builder and write C ABI
│   └── reader.cpp          # Reader, validation, and read C ABI
├── tests/                  # C++ / C ABI / Python / C# unit tests and benchmarks
├── csharp/
│   └── Rapidbuf.cs         # Pure C# zero-dependency implementation (net20..net8.0, aligned with C++ / TS)
├── python/
│   └── rapidbuf.py         # Pure Python zero-dependency implementation (Python 3.9+, aligned with C++ / TS / C#)
├── typescript/             # Pure TypeScript zero-dependency implementation (npm package rapidbuf, aligned with C++ / C# / Python)
└── loader/
    ├── c/rapidbuf-c.h      # C99 dynamic loader and function table
    └── cpp/rapidbuf-cpp.h  # C++03 drop-in inline adapter layer
```

## Wire Format & Layout

The current implementation uses FlatBuffers as its underlying wire encoding, writing neither a Rapidbuf-specific file identifier nor an embedded wire version into the buffer.
Application protocol versioning is managed by the outer message or caller; `rapidbuf_get_abi_version()` matches the C ABI of the dynamic library, and `rapidbuf_get_proto_version()` returns the current Rapidbuf protocol version (both are currently `1`).
Each `rapidbuf_builder_finish` produces an independent root object.

Object fields are addressed using `uint32_t field_id`. Writing duplicate field IDs within the same object returns an error. Arrays are homogeneous—the first element determines the element type—and empty arrays without an element type are also supported. Supported value types:

```text
bool, int32, uint32, int64, uint64, float, double
UTF-8 string, byte[], object, array
```

String and byte fields carry explicit lengths, and strings may contain `\0`. Objects and arrays can be nested.
The semantics of each `field_id` and its type are agreed upon by the communicating parties; no extra type catalog is stored in the buffer.

Business field `N` is written directly to FlatBuffers vtable slot `N`, without an entry array or binary search.
Slot `0` is a regular business field as well; valid IDs range from `0..32764`. Every scalar field explicitly written via `set_*` (including `false` / `0`) is written to the buffer and occupies a vtable slot, so `rapidbuf_obj_has` strictly indicates whether the sender wrote that field; unwritten scalar fields return the default value `0` / `false` when read.

Array fields are stored directly as FlatBuffers vectors without a wrapper table. Empty arrays are written as empty vectors without an element type tag.
`rapidbuf_reader_open` validates only the root table structure; `Reader` stores the input pointer and length, uses tagged buffer offsets as handles for objects and arrays, and getters read vtable slots, indirect offsets, and vectors directly in little-endian layout with bounds checking.
Reading is performed uniformly via `rapidbuf_obj_get_*`, `rapidbuf_obj_get_object/array`, and `rapidbuf_get_arr_*`.

Sparse large IDs grow the vtable proportionally to the highest ID written, so performance-sensitive protocols should use compact sequential IDs.
Rapidbuf output is standard FlatBuffers data; native `Table` accessors and `.fbs`-generated code with matching field numbers, types, and default values can read it directly, and vice versa. The current API fixes scalar defaults to `0`; schemas with non-zero defaults should be handled separately by the caller. The test suite verifies bidirectional interoperability between Rapidbuf and native FlatBuffers builders.

Without a schema, arbitrary table/vector types cannot be inferred recursively, so `Reader` does not provide runtime field type reflection.
When handling untrusted input, validate the buffer against your business schema using a FlatBuffers `Verifier`; root-table validation alone does not replace field-level and nested-object validation.

## Streaming Build

`rapidbuf_builder_create` automatically opens the root object. Scalars are written directly to the current object; nested objects and arrays use `begin`/`end` scopes, and `finish` automatically closes the root object. Strings and bulk arrays are written into FlatBuffers immediately; the current object only stages scalar fields and offsets of completed child objects rather than holding a full in-memory object tree.

```c
rapidbuf_builder_t *builder = NULL;
rapidbuf_buf_t output = {NULL, 0};

rapidbuf_builder_create(&builder);
rapidbuf_set_obj_string(builder, 1, "liao", 4);
rapidbuf_set_obj_u32(builder, 2, 10086);

rapidbuf_object_begin(builder, 3);
rapidbuf_set_obj_u32(builder, 1, 7);
rapidbuf_object_end(builder);

rapidbuf_array_begin(builder, 4);
rapidbuf_add_arr_i32(builder, 10);
rapidbuf_add_arr_i32(builder, 20);
rapidbuf_array_end(builder);

rapidbuf_builder_finish(builder, &output);
rapidbuf_buf_free(&output);
rapidbuf_builder_destroy(builder);
```

If the transport layer consumes the buffer immediately within the current scope and wants to avoid an extra allocation and copy, use the zero-copy view completion API `rapidbuf_builder_finish_view(builder, &view)` (borrows the Builder's internal buffer and remains valid until `rapidbuf_builder_destroy(builder)`).

When an object or array is an array element, pass `RAPIDBUF_NO_FIELD` as the `field_id` to `begin`. Calling `finish` while nested objects or arrays remain unclosed returns `RAPIDBUF_INVALID_STATE`.

## Direct Reading

```c
rapidbuf_reader_t reader = {NULL, 0};
rapidbuf_offset_t root = 0, child = 0, values = 0;
rapidbuf_str_view_t name = {NULL, 0};
uint32_t count = 0;

rapidbuf_reader_open(output.data, output.size, &reader, &root);
rapidbuf_obj_get_string(&reader, root, 1, &name);
rapidbuf_obj_get_u32(&reader, root, 2, &count);
rapidbuf_obj_get_object(&reader, root, 3, &child);
rapidbuf_obj_get_u32(&reader, child, 1, &count);

rapidbuf_obj_get_array(&reader, root, 4, &values);
rapidbuf_i32_view_t view = {NULL, 0};
rapidbuf_get_arr_i32_view(&reader, values, &view);
```

Missing scalars return `0`, matching native `GetField` default behavior; missing strings, bytes, objects, and arrays return `RAPIDBUF_FIELD_MISSING`. String, bytes, and nested array elements are read by index via `rapidbuf_get_arr_string/bytes/object/array`, and callers must select the matching type per their protocol.

## Building

Requires CMake 3.14 or higher (CMake 3.20+ when using `CMakePresets.json`) and a C++11 compiler. By default, the build uses the vendored `3rdparty/flatbuffers-25.12.19/include` at the repository root (or specify an external FlatBuffers include path via `-DRAPIDBUF_FLATBUFFERS_INCLUDE_DIR=/path/to/include`).

| Preset | Platform | Shared Library Filename |
| --- | --- | --- |
| `debug-dll-x64` | Windows MSVC x64 Debug | `rapidbuf_win_x64_v1.0.0.dll` |
| `release-dll-x64` | Windows MSVC x64 Release | `rapidbuf_win_x64_v1.0.0.dll` |
| `release-dll-x86` | Windows MSVC x86 Release | `rapidbuf_win_x86_v1.0.0.dll` |
| `release-dylib-macos-arm64` | macOS arm64 | `rapidbuf_macos_arm64_v1.0.0.dylib` |
| `release-dylib-macos-x86_64` | macOS x86_64 | `rapidbuf_macos_x64_v1.0.0.dylib` |
| `release-so-linux` | Linux x64 | `rapidbuf_linux_x64_v1.0.0.so` |

Windows example:

```powershell
cmake --preset release-dll-x64
cmake --build --preset release-dll-x64
```

macOS arm64 example:

```sh
cmake --preset release-dylib-macos-arm64
cmake --build --preset release-dylib-macos-arm64 --parallel
```

Linux example:

```sh
cmake --preset release-so-linux
cmake --build --preset release-so-linux --parallel
```

Artifacts are generated in the corresponding preset's `build` subdirectory. Multi-config generators such as Visual Studio add an extra configuration subdirectory.
You can also install the shared library and `include/rapidbuf.h` via `cmake --install`.

Tests (preset builds only build the `rapidbuf` target; build all targets before running `ctest`):

```sh
cmake --build build/macos-release-arm64 --parallel
ctest --test-dir build/macos-release-arm64 --output-on-failure
```

## Benchmark Report

Test environment: Apple M4 arm64, Apple Clang 21 (Release `-O3 -DNDEBUG`), Node.js (V8), CPython 3 standard library. Each test calibrates its iteration count after warmup and reports the **median of 7 runs**. Results reflect the sampled payloads and test machine; actual throughput varies with field layout and hardware.

### 1. C++ Core vs Native FlatBuffers / FlexBuffers

`tests/benchmark.cpp` builds and reads the same logical payload (scalars, string, 64-byte binary, 128 `double`s, 32 `int32`s, and a nested child object, **1,376 B** total) using `FlatBufferBuilder`, `Table`, and `Verifier`:

| Operation | Rapidbuf (Shared) | Rapidbuf (Static) | Native FlatBuffers | Ratio (Shared / Native) |
| --- | ---: | ---: | ---: | ---: |
| Build + independent copy (`finish`) | 177.0 ns | 174.8 ns | 163.9 ns | **1.08x** |
| Zero-copy view build (`finishView`) | **139.8 ns** | — | — | Avoids `malloc` + `memcpy` (~7.15M ops/s) |
| Open + root verify + read all fields | 41.0 ns | 38.5 ns | 2.5 ns | 16.38x |
| Cached Reader read all fields | 34.0 ns | 31.8 ns | 2.5 ns | 13.59x (~29.4M ops/s) |
| Payload size | **1,376 B** | **1,376 B** | **1,376 B** | **1.00x (byte-identical)** |

- **Build overhead**: With thread-local `Builder` reuse slots, a 256-bit bitmap `O(1)` duplicate check for `field_id < 256`, and direct uninitialized contiguous vector writes, `finish` with an independent copy is only ~**8%** slower than handwritten native FlatBuffers.
- **Read difference**: Native `Table::GetField` is an unchecked header-inlined pointer offset read; Rapidbuf crosses the C ABI per read and performs full `vtable`, inline `object_size` range, and buffer bounds checks, with zero heap allocations during open and read.
- **vs. Google FlexBuffers (also a schema-less `.fbs`-free binary format)**: On the same 1,376 B mixed 64-bit float payload, FlexBuffers produces `1,379 B`, writes in `1,870.1 ns`, and reads in `104.4 ns`; Rapidbuf writes **13.5x faster** (no string key sorting or dynamic bit-width probing) and reads **2.0x faster** (integer slot `O(1)` indexing vs. string key binary search).

### 2. C++ Core vs RapidJSON

Compared against `-O3` compiled `RapidJSON` on the same machine (reused `StringBuffer` + `Writer` streaming write vs. `rapidbuf::Builder::finishView`; `Document::Parse` vs. `rapidbuf::Reader`):

| Scenario | Metric | Rapidbuf | RapidJSON | Rapidbuf Advantage |
| --- | --- | ---: | ---: | ---: |
| **Control Signaling Small Object**<br>(no arrays: 6 scalars + 2 strings + nested object) | Payload size<br>Streaming write<br>Full-object read<br>Read 1 routing header field | **136 B**<br>**102.9 ns**<br>**57.5 ns**<br>**9.1 ns** | 139 B<br>305.7 ns<br>413.5 ns<br>413.5 ns (full parse required) | Comparable size<br>**3.0x faster**<br>**7.2x faster**<br>**46x faster** (`O(1)` partial jump read) |
| **Standard Mixed Business Payload**<br>(scalars + 64B bytes + 128×`f64` + 32×`i32` + child object) | Payload size<br>Streaming write<br>Full-payload read | **1,376 B**<br>**139.1 ns**<br>**58.1 ns** | 2,103 B<br>4,069.0 ns<br>2,894.3 ns | **35% smaller**<br>**29.3x faster**<br>**49.8x faster** |
| **CAD Geometry Mesh Coordinates**<br>(metadata + 16,384 `double` vertices) | Payload size<br>Streaming write<br>Read (zero-copy view) | **131.1 KB**<br>**1.82 µs**<br>**14.1 ns** | 258.8 KB<br>583.4 µs<br>242.7 µs | **50% smaller (zero IEEE-754 precision loss)**<br>**321x faster**<br>**17,240x faster** |

### 3. TypeScript & Python Pure Native Implementations

Both dynamic languages use zero-native-dependency implementations with instance `reset()` reuse and zero-copy views (`TypedArray` / `memoryview`) for aligned numeric arrays:

| Language & Benchmark | Rapidbuf | Built-in `JSON` Baseline | Comparison |
| --- | ---: | ---: | --- |
| **TypeScript** 1,376 B build (`TypedArray` + `finishView` reuse) | **449.1 ns** | 2,964.9 ns (`JSON.stringify`) | **6.6x faster** (~2.22M ops/s) |
| **TypeScript** 1,376 B build (plain `Array` + `finish` copy) | **2,082.7 ns** | 2,964.9 ns (`JSON.stringify`) | **1.4x faster** |
| **TypeScript** 1,376 B read (`reset` + zero-copy `View`) | **362.7 ns** | 2,572.8 ns (`JSON.parse`) | **7.1x faster** (~2.75M ops/s) |
| **TypeScript** 3,000-object array build (homogeneous / heterogeneous `vtable` hash dedup) | **0.186 ms / 1.12 ms** | — | **62 ns/object** avg (homogeneous) |
| **Python** 1.3 KB mixed payload (build / read) | 30.8 µs / 17.6 µs | 18.0 µs / 10.8 µs (`json`) | Pure-Python call overhead on many scalar fields makes it slightly slower than C-extension `json` |
| **Python** 128 KB geometry array (16,384×`f64` build / `memoryview` read) | **13.0 µs / 5.25 µs** | 2,098.9 µs / 741.7 µs (`json`) | **161x faster** build, **141x faster** read |

Run the C++ benchmark:

```sh
cmake -S . -B build/stream-release -DCMAKE_BUILD_TYPE=Release
cmake --build build/stream-release --target rapidbuf_benchmark --parallel
build/stream-release/rapidbuf_benchmark
```

## Native CMake Linking

```cmake
add_subdirectory(path/to/rapidbuf)
target_link_libraries(vendor PRIVATE Rapidbuf::Rapidbuf)
```

For static linking, use `Rapidbuf::RapidbufStatic`. Linking targets propagate `RAPIDBUF_BUILD` to consumers; application code includes `rapidbuf.h` and calls native exports directly without a function table or global loader state.

## Dynamic Loading

The loader requires an absolute path to the shared library, resolves all 61 exports by symbol name, and automatically verifies `rapidbuf_get_abi_version() == 1` on open (unloading and returning/setting `RAPIDBUF_ABI_MISMATCH` on mismatch). The C/C++ loaders must match the shared library release; C# (`csharp/Rapidbuf.cs`) and Python (`python/rapidbuf.py`) are pure managed/stdlib zero-dependency implementations requiring no shared library.
The host process architecture must match the shared library architecture.

### C99

Preserve the relative directory structure between `loader/c/rapidbuf-c.h` and `include/rapidbuf.h`, then include the former:

```c
rapidbuf_library_t library = {0};
rapidbuf_builder_t *builder = NULL;
rapidbuf_buf_t output = { NULL, 0 };

if (rapidbuf_open(&library, "/absolute/path/rapidbuf.dylib") == RAPIDBUF_OK) {
    if (library.api.rapidbuf_builder_create(&builder) == RAPIDBUF_OK) {
        library.api.rapidbuf_set_obj_u32(builder, 1, 42);
        if (library.api.rapidbuf_builder_finish(builder, &output) == RAPIDBUF_OK) {
            /* Use output.data / output.size */
            library.api.rapidbuf_buf_free(&output);
        }
        library.api.rapidbuf_builder_destroy(builder);
    }
    rapidbuf_close(&library);
}
```

Pure C callers invoke functions through `library.api.rapidbuf_*`. The loader struct must be zero-initialized and must not be moved or copied after opening.

### C++03

Include `loader/cpp/rapidbuf-cpp.h` and open via `rapidbuf_loader::open`:

```cpp
rapidbuf_library_t library = {0};
if (rapidbuf_loader::open(&library, "/absolute/path/rapidbuf.dylib") == RAPIDBUF_OK)
{
    rapidbuf_builder_t *builder = NULL;
    rapidbuf_builder_create(&builder);
    rapidbuf_set_obj_u32(builder, 1, 42);
    rapidbuf_builder_destroy(builder);
    rapidbuf_loader::close(&library);
}
```

Once opened, you can call `rapidbuf_builder_create`, `rapidbuf_set_obj_u32`, and all other functions directly by the same names as in native CMake-linked code.
These inline wrappers are defined in `rapidbuf-cpp.h`; all dynamic-C++ translation units in a module should include it so they share the active function table. Native linking only needs `rapidbuf.h`.
Outside build mode `RAPIDBUF_EXPORT` is empty, allowing native declarations to coexist with dynamic inline definitions; `RAPIDBUF_CALL` is always preserved.
`rapidbuf_loader::close` clears the matching function table reference before unloading the DLL, after which status APIs return `RAPIDBUF_NOT_LOADING`.

Setting and clearing the function table is unlocked and should happen before worker threads start or after they exit.
If a custom function table was injected, restore the loader's table or clear the custom table before closing the library.

### C++ Object-Oriented Wrapper (`include/rapidbuf.hpp`)

Works identically in both static linking (include `rapidbuf.hpp` directly) and dynamic loading (include `loader/cpp/rapidbuf-cpp.h` before `rapidbuf.hpp`). Provides stack-allocated `rapidbuf::Builder` and `rapidbuf::Reader` (without an exposed `root` handle) aligned with the TS / C# / Python APIs. `get*Array` / `get*View` return empty containers and `true` when a field is missing (returning `false` only on corrupted buffers or invalid handles), and also provide `reset()` and zero-copy `getStringView` / `getBytesView`:

```cpp
#include "rapidbuf.hpp"

rapidbuf::Builder builder;
builder.setString(1, "liao");
builder.setUint32(2, 10086U);
builder.setInt32Array(3, std::vector<int32_t>{10, 20}); // Pass a std::vector in C++03

uint8_t *data = NULL;
uint32_t size = 0U;
if (builder.finish(data, size)) {
    rapidbuf::Reader reader(data, size);
    std::string name;
    uint32_t count = 0U;
    reader.getString(1, name);
    reader.getUint32(2, count);
    rapidbuf::Builder::freeBuffer(data);
}
```

### C#

Add `csharp/Rapidbuf.cs` to your project (zero native DLL dependencies, API aligned with C++ `rapidbuf.hpp` / TypeScript `rapidbuf`):

```csharp
using RapidbufNet;

using (var builder = Rapidbuf.CreateBuilder())
{
    builder.BeginArray(1);
    builder.AddInt32(10);
    builder.AddInt32(20);
    builder.EndArray();
    byte[] data = builder.Finish();

    using (var reader = Rapidbuf.OpenReader(data))
    {
        int[] valuesRead = reader.GetInt32Array(1);
    }
}
```

### Python

Add `python/rapidbuf.py` to your module search path (zero native library dependencies, Python 3.9+, API aligned with C++ / TypeScript / C#):

```python
from rapidbuf import Rapidbuf

with Rapidbuf.create_builder() as builder:
    builder.begin_array(1)
    builder.add_int32(10)
    builder.add_int32(20)
    builder.end_array()
    data = builder.finish()

with Rapidbuf.open_reader(data) as reader:
    values_read = reader.get_int32_array(1)
```

## Lifecycle & Views

- Destroy Builders with `rapidbuf_builder_destroy`. The root object opens on creation, and no further writes or finishes are allowed after `finish`.
- Free `rapidbuf_buf_t` with `rapidbuf_buf_free`. C# and Python use pure native implementations and require no manual native buffer deallocation.
- The C `Reader` is a non-owning value type and needs no `close`; keep the input buffer address and contents valid while reading, and only use handles returned by that `Reader`.
- String, bytes, and numeric array views borrow the `Reader`'s input buffer; their validity is bounded by the input buffer and `Reader` lifetime.
- Clean up all C/C++ native Builders, views, and native output buffers before unloading the shared library. C#'s `Dispose` returns thread-local pooled instances; Python's `Reader.close()` (or `with` context) releases underlying `memoryview` references.

## License

[Apache-2.0](./LICENSE)
