[English](./README.md) | 简体中文

# rapidbuf

`rapidbuf` 是**零第三方运行时依赖**的纯 TypeScript 二进制对象构建与读取库，无需预编译 `.fbs` Schema 或代码生成器，即可直接读写标准 FlatBuffers `table` 与 `vector` 二进制数据。

面向小端平台下的现代浏览器、Web Worker、Electron、Node.js（`>=18`）、Deno 与 Bun 设计，结合栈式流式构建器（`RapidbufBuilder`）与零解析、零对象分配按需读取器（`RapidbufReader`）。

## 特性

- **类 RapidJSON 的流式读写体验**：采用自顶向下的栈式流式构建（`beginObject`/`endObject`、`beginArray`/`endArray`、`set*`/`add*`）与按字段读取方式，使用习惯与 `RapidJSON` 高度相似（仅以整型枚举 `fieldId` 替代字符串 Key），无需像原生 `FlatBufferBuilder` 那样自底向上预构建子节点偏移。
- **零运行时依赖**：直接基于 `Uint8Array` 实现反向二进制写入与读取，不依赖官方 `flatbuffers` 运行时、`DataView` 或任何 Node 专属模块。
- **免编译兼容 FlatBuffers 线格式**：业务 `fieldId`（`0..32764`）直接映射到 FlatBuffers `vtable` 槽位，产出结果与原生 C/C++ FlatBuffers 字节级互通。
- **零解析 `O(1)` 按需读取**：`openReader` 仅校验根表头，不构建中间 DOM 对象树；按字段偏移直接跳转读取，字节对齐的数值向量（`Float64Array`、`Int32Array` 等）直接零拷贝借用输入缓冲区。
- **实例零分配复用**：`RapidbufBuilder.reset()` 与 `RapidbufReader.reset(data)` 支持复用内部缓冲区与栈帧，适合高频消息编解码热路径。

## 安装

```bash
npm install rapidbuf
```

## 快速上手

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

// 1. 流式构建二进制负载（创建时自动打开根对象）
const builder = Rapidbuf.createBuilder();
builder.setInt32(ERoot.Id, 42);
builder.setString(ERoot.Name, "part-A");
builder.setFloat64Array(ERoot.Coords, [10.5, 20.5, 30.5]);

builder.beginObject(ERoot.Entity);
    builder.setString(EEntity.Title, "solid");
    builder.beginArray(EEntity.Tags);
        builder.beginObject(); // 数组元素不传 fieldId
            builder.setInt32(ETag.Code, 1);
            builder.setString(ETag.Label, "primary");
        builder.endObject();
    builder.endArray();
builder.endObject();

const bytes = builder.finish(); // 或使用 builder.finishView() 获取零拷贝只读视图

// 2. 零解析按需读取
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

## 编码与读写语义

- **字段 ID 与边界上限**：对象字段使用唯一的非负整数 `0..32764`（`FWireMaxFieldId`）。稀疏大 ID 会使 `vtable` 按最大 ID 增长，性能敏感协议建议使用连续小 ID。最大容器嵌套深度为 `64`（`FWireMaxDepth`），单缓冲区上限为 `0x3fffffff` 字节（`FWireMaxBufferSize`，`< 1 GiB`）。
- **显式默认值保留**：显式调用 `set*` 写入的标量默认值（`0` 或 `false`）会完整写入二进制表与 `vtable`，`reader.has(fieldId)` 返回 `true`；未写入的标量字段读取时返回 `0`（布尔返回 `false`），`reader.has(fieldId)` 返回 `false`。
- **缺失字段行为**：
  - `getString`、`getBytes`、`getObject`、`getArray` 在字段未写入时抛出状态码为 `ERapidbufStatus.kFieldMissing` 的 `RapidbufError`（已写入的空字符串仍正常返回 `""`）。
  - 对象上的 `get*View` 与 `get*Array` 数组便捷读取接口在字段未写入时统一返回空视图或空数组 `[]`。
- **同构数组约束**：同一数组内元素必须为相同类型（支持 `bool`、有符号/无符号 32/64 位整数、`float32`、`float64`、`string`、`bytes`、`object` 及嵌套 `array`）。空数组（`beginArray(id).endArray()` 或 `set*Array(id, [])`）统一编码为原生空 `vector`，不携带元素类型标记。
- **视图生命周期**：`getBytes` 及字节对齐时的 `get*View` / `read*View` 直接借用输入 `Uint8Array` 的底层内存（未对齐时自动复制为对齐数组），使用视图期间输入缓冲区应保持有效且不被修改；`setBytes` / `addBytes` 在写入时立即复制字节内容。
- **异常与边界校验**：`openReader` 验证根表头并在每次读取字段或数组时执行严格边界检查，遇到截断或损坏数据统一抛出携带 `ERapidbufStatus` 的 `RapidbufError`。

## 构建与校验

```bash
npm run build
npm test
npm run pack:check
```

## 许可证

Apache-2.0
