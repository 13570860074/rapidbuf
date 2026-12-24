[English](./README.md) | 简体中文

# Rapidbuf

`Rapidbuf` 是二进制对象读写库。核心通过稳定的 C ABI 提供流式对象、数组和标量编解码，
业务字段由调用方使用 `field_id` 定义。C、C++ 通过动态库调用同一实现，TypeScript、C# 和 Python 则采用各语言的纯原生零依赖实现，
核心原生实现使用 FlatBuffers，但公开头文件和调用方不依赖 C++ 或 FlatBuffers 类型。

## 核心特性与机制

- **类 RapidJSON 的免编译流式体验**：无需编写 `.fbs` / `.proto` Schema 或接入代码生成管线。写入侧采用与 `RapidJSON` `Writer`（`StartObject`/`EndObject`、`StartArray`/`EndArray`）高度相似的自顶向下栈式流式 API（`beginObject`/`endObject`、`beginArray`/`endArray`、`set*`/`add*`），消除了原生 `FlatBufferBuilder` 必须“先序列化子节点再打开父表”的自底向上限制；只需将 JSON 的字符串 Key 替换为整型枚举 `field_id`，即可低成本将既有 RapidJSON / JSON 业务代码迁移至高性能二进制协议。
- **标准 FlatBuffers 线格式互通**：业务 `field_id`（`0..32764`）直映 FlatBuffers `vtable` 槽位，零字符串 Key 开销；产出数据与原生 C/C++ FlatBuffers `Table` / `vector` 及 `.fbs` 生成代码字节级双向兼容。
- **零解析 `O(1)` 随机跳读与零拷贝视图**：区别于 `RapidJSON` `Document::Parse` 需要完整扫描并分配整棵 DOM 树，`Reader` 打开时仅校验根表头、全程零堆内存分配；读取任意字段通过 `vtable` 偏移 `O(1)` 直达，字符串、字节块与数值数组（`double[]` / `int32[]` 等）可直接零拷贝借用输入缓冲区视图。
- **跨语言统一 API 与零依赖多端实现**：C / C++ 共享同一稳定 C ABI 核心（支持静态链接与运行时动态加载，兼容 C99 / C++03）；TypeScript（npm 包 `rapidbuf`）、C#（`net20..net8.0`）与 Python（`3.9+`）均提供接口对齐的纯原生零第三方依赖实现。
- **热路径零分配复用**：原生核心内置线程本地 `Builder` 复用槽与 `finishView` 零拷贝输出视图，C++ / TypeScript / C# / Python 封装均支持 `reset()` 实例复用。

## 目录

```text
rapidbuf/
├── CMakeLists.txt
├── CMakePresets.json
├── 3rdparty/
│   └── flatbuffers-25.12.19/ # 内置 FlatBuffers C++ 头文件依赖（仅供原生核心私有实现使用）
├── include/
│   ├── rapidbuf.h          # 公开 C ABI、状态码、句柄和视图
│   └── rapidbuf.hpp        # C++03 面向对象封装（rapidbuf::Builder / Reader，静态/动态双模式通用）
├── src/
│   ├── detail.h            # 内部辅助与版本常量声明
│   ├── rapidbuf.cpp        # 公共版本入口
│   ├── builder.cpp         # 流式 Builder 和写入 C ABI
│   └── reader.cpp          # Reader、数据验证和读取 C ABI
├── tests/                  # C++/C ABI/Python/C# 单元测试与基准测试
├── csharp/
│   └── Rapidbuf.cs         # 纯 C# 零依赖实现（兼容 net20..net8.0，对齐 C++ / TS）
├── python/
│   └── rapidbuf.py         # 纯 Python 零依赖实现（兼容 Python 3.9+，对齐 C++ / TS / C#）
├── typescript/             # 纯 TypeScript 零依赖实现（npm 包 rapidbuf，对齐 C++ / C# / Python）
└── loader/
    ├── c/rapidbuf-c.h      # C99 动态加载和函数表
    └── cpp/rapidbuf-cpp.h  # C++03 同名 inline 适配层
```

## 编码布局

当前实现使用 FlatBuffers 作为底层编码，不写入 Rapidbuf 专属文件标识，也不在缓冲区内写入 wire 版本。
业务协议版本由外层消息或调用方管理；`rapidbuf_get_abi_version()` 用于匹配动态库的 C ABI，`rapidbuf_get_proto_version()` 返回当前 Rapidbuf 协议版本号（两者当前均为 `1`）。
每次 `rapidbuf_builder_finish` 都生成一个独立根对象。

对象字段使用 `uint32_t field_id` 寻址。同一对象内重复写入 field ID 会返回错误。数组元素类型一致，
首个元素确定类型，也支持尚未确定元素类型的空数组。支持以下值类型：

```text
bool, int32, uint32, int64, uint64, float, double
UTF-8 string, byte[], object, array
```

字符串和字节字段显式携带长度，字符串允许包含 `\0`。对象与数组可以嵌套。
field id 和字段类型的具体含义由调用双方约定，缓冲区不保存额外的类型目录。

业务字段 `N` 直接写入 FlatBuffers vtable 槽位 `N`，不需要 Entry 数组或二分查找。
槽位 `0` 也是普通业务字段，有效 ID 为 `0..32764`。所有显式调用 `set_*` 写入的标量字段（包括 `false` / `0`）都会完整写入缓冲区并占用 vtable 槽位，因此 `rapidbuf_obj_has` 严格表示“发送方是否写入了该字段”；未写入的标量字段在读取时返回默认值 `0` / `false`。

数组字段直接保存 FlatBuffers vector，没有包装 table。空数组写为空 vector，不携带元素类型。
`rapidbuf_reader_open` 只验证根 table 结构；Reader 保存输入指针和长度，对象与数组使用带内部
标记的缓冲区偏移作为句柄，getter 直接按小端布局读取 vtable 槽位、间接偏移与 vector 并做边界校验。
读取统一使用 `rapidbuf_obj_get_*`、`rapidbuf_obj_get_object/array` 和 `rapidbuf_get_arr_*`。

稀疏大 ID 会使 vtable 按最大 ID 增长，性能敏感协议应使用连续的小 ID。
Rapidbuf 输出就是普通 FlatBuffers 数据；原生 `Table` 以及字段编号、类型和默认值都匹配的
`.fbs` 生成代码可以直接读取，反向读取也同样成立。当前 API 的标量默认值固定为 `0`，
包含非零默认值的 schema 应由调用方另行处理。测试包含 Rapidbuf 与原生构建结果的双向互读。

没有 schema 就无法递归推断任意 table/vector 的类型，因此 Reader 不提供运行时字段类型查询。
处理不受信任的数据时，应先按业务 schema 使用 FlatBuffers Verifier 完整验证；根结构校验
不能代替业务字段和嵌套对象验证。

## 流式构建

`rapidbuf_builder_create` 自动打开根对象。标量直接写入当前对象；嵌套对象和数组使用 begin/end
限定作用域，`finish` 自动关闭根对象。字符串和批量数组立即写入 FlatBuffers，当前对象只暂存
标量字段和已完成子对象的 offset，不再保存完整业务对象树。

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

若发送层在当前作用域内立即消费缓冲区且希望避免一次分配与拷贝，可使用零拷贝视图完成接口 `rapidbuf_builder_finish_view(builder, &view)`（借用 Builder 内部缓冲区，在 `rapidbuf_builder_destroy(builder)` 之前有效）。

对象或数组作为数组元素时，begin 的 field ID 使用 `RAPIDBUF_NO_FIELD`。`finish` 时仍存在
未关闭的嵌套对象或数组会返回 `RAPIDBUF_INVALID_STATE`。

## 直接读取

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

标量缺失时返回 `0`，与原生 `GetField` 的默认行为一致；字符串、bytes、对象和数组缺失时返回
`RAPIDBUF_FIELD_MISSING`。字符串、字节和嵌套数组元素分别使用
`rapidbuf_get_arr_string/bytes/object/array` 按索引读取，调用方必须按协议选择正确类型。

## 构建

需要 CMake 3.14 或更高版本（使用 `CMakePresets.json` 预设时需 CMake 3.20+）以及 C++11 编译器。构建系统默认使用仓库顶层的 `3rdparty/flatbuffers-25.12.19/include`（也可通过 `-DRAPIDBUF_FLATBUFFERS_INCLUDE_DIR=/path/to/include` 指定外部 FlatBuffers 头文件路径）。

| 预设 | 平台 | 动态库文件名 |
| --- | --- | --- |
| `debug-dll-x64` | Windows MSVC x64 Debug | `rapidbuf_win_x64_v1.0.0.dll` |
| `release-dll-x64` | Windows MSVC x64 Release | `rapidbuf_win_x64_v1.0.0.dll` |
| `release-dll-x86` | Windows MSVC x86 Release | `rapidbuf_win_x86_v1.0.0.dll` |
| `release-dylib-macos-arm64` | macOS arm64 | `rapidbuf_macos_arm64_v1.0.0.dylib` |
| `release-dylib-macos-x86_64` | macOS x86_64 | `rapidbuf_macos_x64_v1.0.0.dylib` |
| `release-so-linux` | Linux x64 | `rapidbuf_linux_x64_v1.0.0.so` |

Windows 示例：

```powershell
cmake --preset release-dll-x64
cmake --build --preset release-dll-x64
```

macOS arm64 示例：

```sh
cmake --preset release-dylib-macos-arm64
cmake --build --preset release-dylib-macos-arm64 --parallel
```

Linux 示例：

```sh
cmake --preset release-so-linux
cmake --build --preset release-so-linux --parallel
```

产物生成在对应 preset 的 `build` 子目录。Visual Studio 等多配置生成器会再增加配置名子目录。
也可通过 `cmake --install` 安装动态库和 `include/rapidbuf.h`。

测试（预设 build 仅构建 `rapidbuf` 目标，运行 `ctest` 前需先构建测试目标）：

```sh
cmake --build build/macos-release-arm64 --parallel
ctest --test-dir build/macos-release-arm64 --output-on-failure
```

## 性能测试报告

测试环境：Apple M4 arm64、Apple Clang 21（Release `-O3 -DNDEBUG`）、Node.js（V8）、CPython 3 标准库；每项测试均经预热后自动校准迭代次数，取 **7 轮中位数**。以下数据仅代表对应样本与测试机表现，实际吞吐随字段分布与硬件而异。

### 1. C++ 核心 vs 原生 FlatBuffers / FlexBuffers

`tests/benchmark.cpp` 使用 `FlatBufferBuilder`、`Table` 和 `Verifier` 直接构建与读取相同逻辑数据（标量、字符串、64 字节二进制、128 个 `double`、32 个 `int32` 及嵌套子对象，包体 **1,376 B**）：

| 操作 | Rapidbuf（动态库） | Rapidbuf（静态库） | 原生 FlatBuffers | 比值（动态库/原生） |
| --- | ---: | ---: | ---: | ---: |
| 构建 + 独立拷贝（`finish`） | 177.0 ns | 174.8 ns | 163.9 ns | **1.08x** |
| 零拷贝视图构建（`finishView`） | **139.8 ns** | — | — | 省去 `malloc` + `memcpy`（约 715 万次/秒） |
| 打开 + 根表校验 + 读取整组字段 | 41.0 ns | 38.5 ns | 2.5 ns | 16.38x |
| 缓存 Reader 读取整组字段 | 34.0 ns | 31.8 ns | 2.5 ns | 13.59x（约 2,940 万次/秒） |
| 包体大小 | **1,376 B** | **1,376 B** | **1,376 B** | **1.00x（字节级一致）** |

- **构建开销**：得益于线程本地 `Builder` 复用槽、`field_id < 256` 的 256 位位图 `O(1)` 判重及未初始化连续向量直写，带独立拷贝的构建耗时仅比原生手写慢约 **8%**。
- **读取差异说明**：原生 `Table::GetField` 为无边界检查的头文件中内联指针偏移访问；Rapidbuf 每次读取跨越 C ABI 调用并执行完整的 `vtable`、`object_size` 内联区间与缓冲区越界校验，打开和读取全程零堆内存分配。
- **对比 Google FlexBuffers（同为免 `.fbs` 无 Schema 二进制方案）**：在相同 1,376 B 真实 64 位浮点混合负载下，FlexBuffers 包体为 `1,379 B`、写入 `1,870.1 ns`、读取 `104.4 ns`；Rapidbuf 写入**快 13.5x**（省去字符串 Key 排序与动态位宽探测），读取**快 2.0x**（整数槽位 `O(1)` 寻址 vs 字符串 Key 二分查找）。

### 2. C++ 核心 vs RapidJSON

对标同机 `-O3` 编译的 `RapidJSON`（复用 `StringBuffer` + `Writer` 流式写入 vs `rapidbuf::Builder::finishView`；`Document::Parse` vs `rapidbuf::Reader`）：

| 场景 | 指标 | Rapidbuf | RapidJSON | Rapidbuf 优势 |
| --- | --- | ---: | ---: | ---: |
| **纯控制信令小对象**<br>（无数组：6 标量 + 2 字符串 + 嵌套对象） | 包体大小<br>流式写入<br>全字段读取<br>仅读头部 1 个路由字段 | **136 B**<br>**102.9 ns**<br>**57.5 ns**<br>**9.1 ns** | 139 B<br>305.7 ns<br>413.5 ns<br>413.5 ns（需全解析） | 体积相当<br>**快 3.0x**<br>**快 7.2x**<br>**快 46x**（`O(1)` 局部跳读） |
| **标准混合业务包**<br>（标量 + 64B 字节 + 128×`f64` + 32×`i32` + 子对象） | 包体大小<br>流式写入<br>整包读取 | **1,376 B**<br>**139.1 ns**<br>**58.1 ns** | 2,103 B<br>4,069.0 ns<br>2,894.3 ns | **体积小 35%**<br>**快 29.3x**<br>**快 49.8x** |
| **CAD 几何网格坐标**<br>（元数据 + 16,384 个 `double` 顶点） | 包体大小<br>流式写入<br>读取（零拷贝视图） | **131.1 KB**<br>**1.82 µs**<br>**14.1 ns** | 258.8 KB<br>583.4 µs<br>242.7 µs | **体积减半（IEEE-754 零精度损失）**<br>**快 321x**<br>**快 17,240x** |

### 3. TypeScript 与 Python 纯原生实现表现

两门动态语言均采用零原生动态库依赖实现，支持实例 `reset()` 复用与对齐数值数组的零拷贝视图（`TypedArray` / `memoryview`）：

| 语言与测试项 | Rapidbuf | 语言内置 `JSON` 基线 | 对比结果 |
| --- | ---: | ---: | ---: |
| **TypeScript** 1,376 B 构建（`TypedArray` + `finishView` 复用） | **449.1 ns** | 2,964.9 ns (`JSON.stringify`) | **快 6.6x**（约 222 万次/秒） |
| **TypeScript** 1,376 B 构建（普通 `Array` + `finish` 拷贝） | **2,082.7 ns** | 2,964.9 ns (`JSON.stringify`) | **快 1.4x** |
| **TypeScript** 1,376 B 读取（`reset` + 零拷贝 `View`） | **362.7 ns** | 2,572.8 ns (`JSON.parse`) | **快 7.1x**（约 275 万次/秒） |
| **TypeScript** 3,000 对象数组构建（同构 / 异构 `vtable` 哈希去重） | **0.186 ms / 1.12 ms** | — | 同构平均 **62 ns/对象** |
| **Python** 1.3 KB 复合小包（构建 / 读取） | 30.8 µs / 17.6 µs | 18.0 µs / 10.8 µs (`json`) | 多标量字段受限于纯 Python 调用开销，略慢于 C 扩展 `json` |
| **Python** 128 KB 几何数组（16,384×`f64` 构建 / `memoryview` 读取） | **13.0 µs / 5.25 µs** | 2,098.9 µs / 741.7 µs (`json`) | 构建**快 161x**，读取**快 141x** |

运行 C++ 基准测试：

```sh
cmake -S . -B build/stream-release -DCMAKE_BUILD_TYPE=Release
cmake --build build/stream-release --target rapidbuf_benchmark --parallel
build/stream-release/rapidbuf_benchmark
```

## 原生 CMake 链接

```cmake
add_subdirectory(path/to/rapidbuf)
target_link_libraries(vendor PRIVATE Rapidbuf::Rapidbuf)
```

静态链接使用 `Rapidbuf::RapidbufStatic`。链接目标会向调用方传递 `RAPIDBUF_BUILD`，
业务代码包含 `rapidbuf.h` 后直接调用原生导出，不经过函数表或全局加载状态。

## 动态加载

加载器要求传入动态库绝对路径，按函数名解析全部 61 个导出并在打开时自动校验 `rapidbuf_get_abi_version() == 1`（不匹配时卸载并返回/抛出 `RAPIDBUF_ABI_MISMATCH`）。C / C++ 加载器与动态库按同一发布包配套使用；C# 版 `csharp/Rapidbuf.cs` 与 Python 版 `python/rapidbuf.py` 则采用纯托管/标准库零依赖实现（无需动态库）。
宿主进程架构必须与动态库架构一致。

### C99

保留 `loader/c/rapidbuf-c.h` 与 `include/rapidbuf.h` 的相对目录结构，包含前者即可：

```c
rapidbuf_library_t library = {0};
rapidbuf_builder_t *builder = NULL;
rapidbuf_buf_t output = { NULL, 0 };

if (rapidbuf_open(&library, "/absolute/path/rapidbuf.dylib") == RAPIDBUF_OK) {
    if (library.api.rapidbuf_builder_create(&builder) == RAPIDBUF_OK) {
        library.api.rapidbuf_set_obj_u32(builder, 1, 42);
        if (library.api.rapidbuf_builder_finish(builder, &output) == RAPIDBUF_OK) {
            /* 使用 output.data / output.size */
            library.api.rapidbuf_buf_free(&output);
        }
        library.api.rapidbuf_builder_destroy(builder);
    }
    rapidbuf_close(&library);
}
```

纯 C 通过 `library.api.rapidbuf_*` 成员调用。加载器必须零初始化，打开后不能移动或复制。

### C++03

包含 `loader/cpp/rapidbuf-cpp.h`，通过 `rapidbuf_loader::open` 打开：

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

打开成功后，可以直接调用 `rapidbuf_builder_create`、
`rapidbuf_set_obj_u32` 等同名函数，与原生 CMake 链接的业务代码完全一致。
这些 inline 包装定义在 `rapidbuf-cpp.h`，动态 C++ 的业务翻译单元统一包含该头文件，
同一调用模块的多个翻译单元共享当前函数表。原生链接只需要包含 `rapidbuf.h`。
非构建模式下 `RAPIDBUF_EXPORT` 为空，因此原生声明可以与动态 inline 定义共存；`RAPIDBUF_CALL` 始终保留。
`rapidbuf_loader::close` 会先解除对应的函数表引用再卸载 DLL，此后状态接口返回 `RAPIDBUF_NOT_LOADING`。

设置和清空函数表不加锁，应在工作线程启动前或退出后执行。
如果注入过自定义函数表，关闭动态库前应恢复该加载器的表或清空自定义表。

### C++ 面向对象封装（`include/rapidbuf.hpp`）

无论是静态链接（直接包含 `rapidbuf.hpp`）还是动态加载（先包含 `loader/cpp/rapidbuf-cpp.h` 再包含 `rapidbuf.hpp`），均推荐使用与 TS / C# / Python 接口风格一致的栈上 `rapidbuf::Builder` 与无公开 `root` 的 `rapidbuf::Reader`。`get*Array` / `get*View` 在字段缺失时与 TS / C# / Python 统一返回空容器/`true`（仅缓冲区损坏或无效句柄返回 `false`），同时提供 `reset()` 与零拷贝 `getStringView` / `getBytesView`：

```cpp
#include "rapidbuf.hpp"

rapidbuf::Builder builder;
builder.setString(1, "liao");
builder.setUint32(2, 10086U);
builder.setInt32Array(3, std::vector<int32_t>{10, 20}); // C++03 下传入 std::vector 即可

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

将 `csharp/Rapidbuf.cs` 加入项目（零原生 DLL 依赖，接口与 C++ `rapidbuf.hpp` / TypeScript `rapidbuf` 对齐）：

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

将 `python/rapidbuf.py` 加入模块搜索路径（零原生动态库依赖，兼容 Python 3.9+，接口与 C++ / TypeScript / C# 对齐）：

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

## 生命周期与视图

- Builder 使用 `rapidbuf_builder_destroy` 释放，创建时自动打开根对象，`finish` 后不能继续写入或再次完成。
- `rapidbuf_buf_t` 使用 `rapidbuf_buf_free` 释放。C# 和 Python 采用纯本地实现，无需手动释放原生缓冲区。
- C Reader 是无所有权的值类型，不需要 `close`；读取期间必须保持输入缓冲区地址和内容有效，句柄只能使用本 Reader 返回的值。
- 字符串、字节字段和数值数组视图借用 Reader 的输入数据，其有效期受输入缓冲区和 Reader 生命周期约束。
- 所有 C / C++ 原生 Builder、视图和原生输出都应在卸载动态库前完成清理。C# 的 `Dispose` 用于归还线程本地复用实例；Python 的 `Reader.close()`（或 `with` 上下文）用于释放底层 `memoryview` 引用。

## 许可证

[Apache-2.0](./LICENSE)
