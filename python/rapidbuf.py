"""Rapidbuf 纯 Python 原生二进制对象编解码器（零原生动态库依赖）。

兼容 Python 3.9+，仅使用标准库（struct / array / memoryview），与 C++、TypeScript 和 C# 实现保持
1:1 的原生 FlatBuffers 线格式、状态码和 API 语义对齐。
"""

from __future__ import annotations

import array
import enum
import math
import struct
from typing import Any, Iterable, Sequence, Union, overload

ABI_VERSION = 1
PROTO_VERSION = 1

_NO_FIELD = -1

FWireMaxFieldId = 32764
FWireMaxDepth = 64
FWireMaxBufferSize = 0x7FFFFFFF
_ARRAY_HANDLE_FLAG = 0x80000000

BufferLike = Union[bytes, bytearray, memoryview]


class ERapidbufStatus(enum.IntEnum):
    """Rapidbuf 状态码（与 C ABI / TypeScript / C# 保持一致）。"""

    kOk = 0
    kInvalidArgument = 1
    kInvalidBuffer = 2
    kFieldMissing = 3
    kTypeMismatch = 4
    kOutOfRange = 5
    kInvalidHandle = 6
    kInvalidState = 7
    kBufferTooSmall = 8
    kOutOfMemory = 9
    kIncomplete = 10


OK = ERapidbufStatus.kOk
INVALID_ARGUMENT = ERapidbufStatus.kInvalidArgument
INVALID_BUFFER = ERapidbufStatus.kInvalidBuffer
FIELD_MISSING = ERapidbufStatus.kFieldMissing
TYPE_MISMATCH = ERapidbufStatus.kTypeMismatch
OUT_OF_RANGE = ERapidbufStatus.kOutOfRange
INVALID_HANDLE = ERapidbufStatus.kInvalidHandle
INVALID_STATE = ERapidbufStatus.kInvalidState
BUFFER_TOO_SMALL = ERapidbufStatus.kBufferTooSmall
OUT_OF_MEMORY = ERapidbufStatus.kOutOfMemory
INCOMPLETE = ERapidbufStatus.kIncomplete


class RapidbufError(Exception):
    """Rapidbuf 编解码异常。"""

    def __init__(self, status: ERapidbufStatus | int, message: str | None = None) -> None:
        code = ERapidbufStatus(status)
        super().__init__(message if message is not None else f"Rapidbuf 调用失败，状态码: {int(code)}")
        self.status: ERapidbufStatus = code

    def status_code(self) -> ERapidbufStatus:
        return self.status


# 预编译小端 struct 编解码器
_S_U16 = struct.Struct("<H")
_S_I32 = struct.Struct("<i")
_S_U32 = struct.Struct("<I")
_S_I64 = struct.Struct("<q")
_S_U64 = struct.Struct("<Q")
_S_F32 = struct.Struct("<f")
_S_F64 = struct.Struct("<d")

_UNPACK_U16 = _S_U16.unpack_from
_UNPACK_I32 = _S_I32.unpack_from
_UNPACK_U32 = _S_U32.unpack_from
_UNPACK_I64 = _S_I64.unpack_from
_UNPACK_U64 = _S_U64.unpack_from
_UNPACK_F32 = _S_F32.unpack_from
_UNPACK_F64 = _S_F64.unpack_from

_PACK_U16 = _S_U16.pack_into
_PACK_I32 = _S_I32.pack_into
_PACK_U32 = _S_U32.pack_into
_PACK_I64 = _S_I64.pack_into
_PACK_U64 = _S_U64.pack_into
_PACK_F32 = _S_F32.pack_into
_PACK_F64 = _S_F64.pack_into


def _pick_typecode(candidates: tuple[str, ...], expected_size: int) -> str:
    for code in candidates:
        if array.array(code).itemsize == expected_size:
            return code
    raise RuntimeError(f"当前平台不存在长度为 {expected_size} 字节的 array.array 类型码")


_TC_I32 = _pick_typecode(("i", "l"), 4)
_TC_U32 = _pick_typecode(("I", "L"), 4)
_TC_I64 = _pick_typecode(("q", "l"), 8)
_TC_U64 = _pick_typecode(("Q", "L"), 8)

# _try_numeric_raw_bytes 已校验 mv.itemsize == elem_size，LP64/LLP64 下的 'l'/'L' 与 'i'/'q' 均可安全零拷贝
_FMT_SIGNED_INT = ("i", "l", "q")
_FMT_UNSIGNED_INT = ("I", "L", "Q")

_EMPTY_MV_B = memoryview(b"").cast("B")
_EMPTY_MV_I32 = memoryview(b"").cast(_TC_I32)
_EMPTY_MV_U32 = memoryview(b"").cast(_TC_U32)
_EMPTY_MV_I64 = memoryview(b"").cast(_TC_I64)
_EMPTY_MV_U64 = memoryview(b"").cast(_TC_U64)
_EMPTY_MV_F32 = memoryview(b"").cast("f")
_EMPTY_MV_F64 = memoryview(b"").cast("d")


class _BuildType(enum.IntEnum):
    kBool = 1
    kInt32 = 2
    kUint32 = 3
    kInt64 = 4
    kUint64 = 5
    kFloat32 = 6
    kFloat64 = 7
    kString = 8
    kBytes = 9
    kObject = 10
    kArray = 11


def _is_strict_int(value: Any) -> bool:
    return type(value) is int or (isinstance(value, int) and not isinstance(value, bool))


def _is_strict_number(value: Any) -> bool:
    return type(value) is float or type(value) is int or (
        isinstance(value, (int, float)) and not isinstance(value, bool)
    )


def _check_field_id(field_id: Any) -> int:
    if not _is_strict_int(field_id):
        raise RapidbufError(ERapidbufStatus.kInvalidArgument, "fieldId 必须是整数")
    if field_id < 0 or field_id > FWireMaxFieldId:
        raise RapidbufError(ERapidbufStatus.kOutOfRange, "fieldId 超出合法范围")
    return int(field_id)


def _check_int32(value: Any) -> int:
    if not _is_strict_int(value):
        raise RapidbufError(ERapidbufStatus.kInvalidArgument, "int32 参数必须是整数")
    if value < -0x80000000 or value > 0x7FFFFFFF:
        raise RapidbufError(ERapidbufStatus.kInvalidArgument, "int32 值超出范围")
    return int(value)


def _check_uint32(value: Any) -> int:
    if not _is_strict_int(value):
        raise RapidbufError(ERapidbufStatus.kInvalidArgument, "uint32 参数必须是整数")
    if value < 0 or value > 0xFFFFFFFF:
        raise RapidbufError(ERapidbufStatus.kInvalidArgument, "uint32 值超出范围")
    return int(value)


def _check_int64(value: Any) -> int:
    if not _is_strict_int(value):
        raise RapidbufError(ERapidbufStatus.kInvalidArgument, "int64 参数必须是整数")
    if value < -0x8000000000000000 or value > 0x7FFFFFFFFFFFFFFF:
        raise RapidbufError(ERapidbufStatus.kInvalidArgument, "int64 值超出范围")
    return int(value)


def _check_uint64(value: Any) -> int:
    if not _is_strict_int(value):
        raise RapidbufError(ERapidbufStatus.kInvalidArgument, "uint64 参数必须是整数")
    if value < 0 or value > 0xFFFFFFFFFFFFFFFF:
        raise RapidbufError(ERapidbufStatus.kInvalidArgument, "uint64 值超出范围")
    return int(value)


def _check_float(value: Any) -> float:
    if not _is_strict_number(value):
        raise RapidbufError(ERapidbufStatus.kInvalidArgument, "浮点参数必须是数字")
    try:
        return float(value)
    except OverflowError as exc:
        raise RapidbufError(ERapidbufStatus.kInvalidArgument, "浮点数值超出范围") from exc


def _check_string(value: Any) -> bytes:
    if not isinstance(value, str):
        raise RapidbufError(ERapidbufStatus.kInvalidArgument, "字符串参数必须是 str")
    try:
        return value.encode("utf-8")
    except UnicodeEncodeError as exc:
        raise RapidbufError(ERapidbufStatus.kInvalidArgument, "字符串包含非法 Unicode 代理项") from exc


def _to_byte_view(value: Any, error_status: ERapidbufStatus = ERapidbufStatus.kInvalidArgument) -> memoryview:
    if isinstance(value, str):
        raise RapidbufError(error_status, "字节参数不支持 str")
    if isinstance(value, (bytes, bytearray)):
        return memoryview(value)
    try:
        mv = value if isinstance(value, memoryview) else memoryview(value)
    except (TypeError, BufferError) as exc:
        raise RapidbufError(error_status, "无效的字节缓冲区参数") from exc
    if mv.nbytes == 0:
        return _EMPTY_MV_B
    if not mv.c_contiguous:
        return memoryview(mv.tobytes())
    return mv if (mv.format == "B" and mv.ndim == 1) else mv.cast("B")


def _try_numeric_raw_bytes(
    values: Any,
    elem_size: int,
    accepted_formats: tuple[str, ...],
) -> tuple[memoryview, int] | None:
    if isinstance(values, (list, tuple)):
        return None
    try:
        mv = values if isinstance(values, memoryview) else memoryview(values)
    except (TypeError, BufferError):
        return None
    if mv.ndim != 1 or not mv.c_contiguous or mv.itemsize != elem_size:
        return None
    fmt = mv.format
    if fmt and fmt[0] in ("@", "=", "<"):
        code = fmt[1:]
    else:
        code = fmt
    if code not in accepted_formats:
        return None
    return mv.cast("B"), len(mv)


def _pack_numeric_sequence(
    values: Any,
    typecode: str,
    elem_size: int,
    accepted_formats: tuple[str, ...],
    is_float: bool = False,
) -> tuple[memoryview, int]:
    raw = _try_numeric_raw_bytes(values, elem_size, accepted_formats)
    if raw is not None:
        return raw

    if isinstance(values, (list, tuple)):
        if any(type(item) is bool for item in values):
            raise RapidbufError(ERapidbufStatus.kInvalidArgument, "数值数组元素不能是 bool")
        seq: Any = values
    else:
        try:
            seq = list(values)
        except TypeError as exc:
            raise RapidbufError(ERapidbufStatus.kInvalidArgument, "数组参数必须是可迭代对象") from exc
        if any(type(item) is bool for item in seq):
            raise RapidbufError(ERapidbufStatus.kInvalidArgument, "数值数组元素不能是 bool")

    if is_float and typecode == "f":
        # float32 溢出时对齐 IEEE-754 (float)d / Float32Array 行为
        try:
            packed = array.array("f", seq)
        except (TypeError, ValueError, OverflowError) as exc:
            raise RapidbufError(ERapidbufStatus.kInvalidArgument, "float32 数组元素非法") from exc
    else:
        try:
            packed = array.array(typecode, seq)
        except (TypeError, ValueError, OverflowError) as exc:
            raise RapidbufError(ERapidbufStatus.kInvalidArgument, "数值数组元素类型或范围非法") from exc

    return memoryview(packed).cast("B"), len(packed)


class _BuildFrame:
    __slots__ = ("kind", "parent_field", "field_ids", "field_types", "field_values", "array_element_type", "array_values")

    def __init__(self, kind: int, parent_field: int) -> None:
        self.kind: int = kind
        self.parent_field: int = parent_field
        self.field_ids: list[int] = []
        self.field_types: list[int] = []
        self.field_values: list[Any] = []
        self.array_element_type: int | None = None
        self.array_values: list[Any] = []

    def reset(self, kind: int, parent_field: int) -> None:
        self.kind = kind
        self.parent_field = parent_field
        self.field_ids.clear()
        self.field_types.clear()
        self.field_values.clear()
        self.array_element_type = None
        self.array_values.clear()


class _FlatWireWriter:
    """轻量原生 FlatBuffers 反向字节写入器（无中间节点树，vtable O(1) 去重）。"""

    _INITIAL_CAPACITY = 1024
    _MAX_RETAINED_CAPACITY = 4 * 1024 * 1024

    __slots__ = ("_buf", "_cap", "_space", "_minalign", "_object_start", "_vtable_offsets")

    def __init__(self) -> None:
        self._buf = bytearray(self._INITIAL_CAPACITY)
        self._cap = self._INITIAL_CAPACITY
        self._space = self._INITIAL_CAPACITY
        self._minalign = 1
        self._object_start = 0
        self._vtable_offsets: dict[bytes, int] = {}

    def clear(self) -> None:
        if self._cap > self._MAX_RETAINED_CAPACITY:
            self._buf = bytearray(self._INITIAL_CAPACITY)
            self._cap = self._INITIAL_CAPACITY
        self._space = self._cap
        self._minalign = 1
        self._object_start = 0
        self._vtable_offsets.clear()

    def _grow(self, min_space: int) -> None:
        new_cap = self._cap
        used = self._cap - self._space
        if used + min_space > FWireMaxBufferSize + 1:
            raise RapidbufError(ERapidbufStatus.kOutOfRange, "序列化结果超出缓冲区上限")
        while new_cap - used < min_space:
            if new_cap >= 0x40000000:
                new_cap = FWireMaxBufferSize + 1
                break
            new_cap <<= 1
        # 始终分配新 bytearray，避免调用方持有旧 finish_view() 时触发 BufferError
        next_buf = bytearray(new_cap)
        new_space = new_cap - used
        if used > 0:
            next_buf[new_space:new_cap] = self._buf[self._space:self._cap]
        self._buf = next_buf
        self._cap = new_cap
        self._space = new_space

    def prep(self, size: int, additional_bytes: int) -> None:
        if size > self._minalign:
            self._minalign = size
        used = self._cap - self._space + additional_bytes
        align_size = (~used + 1) & (size - 1)
        needed = align_size + size + additional_bytes
        if self._space < needed:
            self._grow(needed)
        if align_size:
            sp = self._space - align_size
            self._buf[sp:self._space] = b"\x00" * align_size
            self._space = sp

    def write_int8(self, value: int) -> None:
        sp = self._space - 1
        self._space = sp
        self._buf[sp] = value & 0xFF

    def write_int32(self, value: int) -> None:
        sp = self._space - 4
        self._space = sp
        _PACK_I32(self._buf, sp, value)

    def write_uint32(self, value: int) -> None:
        sp = self._space - 4
        self._space = sp
        _PACK_U32(self._buf, sp, value)

    def write_int64(self, value: int) -> None:
        sp = self._space - 8
        self._space = sp
        _PACK_I64(self._buf, sp, value)

    def write_uint64(self, value: int) -> None:
        sp = self._space - 8
        self._space = sp
        _PACK_U64(self._buf, sp, value)

    def write_float32(self, value: float) -> None:
        sp = self._space - 4
        self._space = sp
        try:
            _PACK_F32(self._buf, sp, value)
        except OverflowError:
            _PACK_F32(self._buf, sp, math.copysign(math.inf, value))

    def write_float64(self, value: float) -> None:
        sp = self._space - 8
        self._space = sp
        _PACK_F64(self._buf, sp, value)

    def add_int8(self, value: int) -> None:
        self.prep(1, 0)
        self.write_int8(value)

    def add_int32(self, value: int) -> None:
        self.prep(4, 0)
        self.write_int32(value)

    def add_uint32(self, value: int) -> None:
        self.prep(4, 0)
        self.write_uint32(value)

    def add_int64(self, value: int) -> None:
        self.prep(8, 0)
        self.write_int64(value)

    def add_uint64(self, value: int) -> None:
        self.prep(8, 0)
        self.write_uint64(value)

    def add_float32(self, value: float) -> None:
        self.prep(4, 0)
        self.write_float32(value)

    def add_float64(self, value: float) -> None:
        self.prep(8, 0)
        self.write_float64(value)

    def add_offset(self, off: int) -> None:
        self.prep(4, 0)
        sp = self._space - 4
        self._space = sp
        _PACK_U32(self._buf, sp, (self._cap - sp) - off)

    def create_string(self, raw: bytes) -> int:
        byte_len = len(raw)
        self.prep(4, byte_len + 1)
        sp = self._space - (byte_len + 1)
        self._space = sp
        if byte_len > 0:
            self._buf[sp:sp + byte_len] = raw
        self._buf[sp + byte_len] = 0
        self.write_uint32(byte_len)
        return self._cap - self._space

    def create_byte_vector(self, mv: memoryview) -> int:
        length = len(mv)
        self.prep(4, length)
        if length > 0:
            sp = self._space - length
            self._space = sp
            self._buf[sp:sp + length] = mv
        self.write_uint32(length)
        return self._cap - self._space

    def start_vector(self, elem_size: int, num_elems: int, alignment: int) -> None:
        align = alignment if alignment > 4 else 4
        self.prep(align, elem_size * num_elems)

    def end_vector(self, num_elems: int) -> int:
        self.write_uint32(num_elems)
        return self._cap - self._space

    def create_raw_vector(self, mv: memoryview, count: int, elem_size: int) -> int:
        byte_len = count * elem_size
        self.start_vector(elem_size, count, elem_size)
        if byte_len > 0:
            sp = self._space - byte_len
            self._space = sp
            self._buf[sp:sp + byte_len] = mv
        return self.end_vector(count)

    def begin_object(self) -> None:
        self._object_start = self._cap - self._space

    def finish_object(self, field_ids: list[int], field_offsets: list[int]) -> int:
        self.add_int32(0)
        vtable_loc = self._cap - self._space
        object_size = vtable_loc - self._object_start
        max_field = field_ids[-1] if field_ids else -1
        vtable_bytes = (max_field + 3) << 1
        if object_size > 0xFFFF or vtable_bytes > 0xFFFF:
            raise RapidbufError(ERapidbufStatus.kOutOfRange, "对象表内联大小超出 64 KiB 上限")

        vt = bytearray(vtable_bytes)
        _PACK_U16(vt, 0, vtable_bytes)
        _PACK_U16(vt, 2, object_size)
        for fid, field_off in zip(field_ids, field_offsets):
            rel_off = vtable_loc - field_off
            if rel_off > 0xFFFF:
                raise RapidbufError(ERapidbufStatus.kOutOfRange, "对象字段偏移超出 64 KiB 上限")
            _PACK_U16(vt, 4 + (fid << 1), rel_off)

        vt_key = bytes(vt)
        existing = self._vtable_offsets.get(vt_key)
        if existing is not None:
            _PACK_I32(self._buf, self._cap - vtable_loc, existing - vtable_loc)
        else:
            self.prep(2, vtable_bytes - 2)
            sp = self._space - vtable_bytes
            self._space = sp
            self._buf[sp:sp + vtable_bytes] = vt_key
            new_vtable_off = self._cap - sp
            self._vtable_offsets[vt_key] = new_vtable_off
            _PACK_I32(self._buf, self._cap - vtable_loc, new_vtable_off - vtable_loc)
        return vtable_loc

    def finish_view(self, root_table: int) -> memoryview:
        self.prep(self._minalign, 4)
        self.add_offset(root_table)
        size = self._cap - self._space
        if size > FWireMaxBufferSize:
            raise RapidbufError(ERapidbufStatus.kOutOfRange, "序列化结果超出缓冲区上限")
        return memoryview(self._buf)[self._space:self._cap].toreadonly()


class RapidbufBuilder:
    """栈式流式构建器；创建时自动打开根对象。"""

    _MAX_RETAINED_DEPTH = 32

    def __init__(self) -> None:
        self._frames: list[_BuildFrame] = [_BuildFrame(_BuildType.kObject, _NO_FIELD)]
        self._depth: int = 1
        self._finished: bool = False
        self._failed: bool = False
        self._writer: _FlatWireWriter = _FlatWireWriter()

    @classmethod
    def create(cls) -> RapidbufBuilder:
        return cls()

    def __enter__(self) -> RapidbufBuilder:
        return self

    def __exit__(self, exc_type: Any, exc: Any, tb: Any) -> None:
        self.close()

    def close(self) -> None:
        self._finished = True

    def reset(self) -> RapidbufBuilder:
        self._writer.clear()
        if len(self._frames) > self._MAX_RETAINED_DEPTH:
            del self._frames[self._MAX_RETAINED_DEPTH:]
        for frame in self._frames:
            frame.reset(_BuildType.kObject, _NO_FIELD)
        self._depth = 1
        self._finished = False
        self._failed = False
        return self

    def _ensure_active(self) -> None:
        if self._finished or self._failed:
            raise RapidbufError(
                ERapidbufStatus.kInvalidState,
                "builder 已完成序列化" if self._finished else "builder 编码中途溢出失败，请先调用 reset()",
            )

    def _require_object_frame(self) -> _BuildFrame:
        self._ensure_active()
        frame = self._frames[self._depth - 1]
        if frame.kind != _BuildType.kObject:
            raise RapidbufError(ERapidbufStatus.kInvalidState, "当前栈顶容器不是对象")
        return frame

    def _ensure_array_type(self, element_type: int) -> _BuildFrame:
        self._ensure_active()
        frame = self._frames[self._depth - 1]
        if frame.kind != _BuildType.kArray:
            raise RapidbufError(ERapidbufStatus.kInvalidState, "当前栈顶容器不是数组")
        if frame.array_element_type is not None and frame.array_element_type != element_type:
            raise RapidbufError(ERapidbufStatus.kTypeMismatch, "数组元素类型冲突")
        frame.array_element_type = element_type
        return frame

    @staticmethod
    def _find_insert_index(frame: _BuildFrame, field_id: int) -> int:
        ids = frame.field_ids
        count = len(ids)
        if count == 0 or field_id > ids[-1]:
            return count
        low = 0
        high = count - 1
        while low <= high:
            mid = (low + high) >> 1
            cur = ids[mid]
            if cur == field_id:
                raise RapidbufError(ERapidbufStatus.kInvalidArgument, "fieldId 重复")
            if cur < field_id:
                low = mid + 1
            else:
                high = mid - 1
        return low

    @staticmethod
    def _insert_field_at(frame: _BuildFrame, index: int, field_id: int, ftype: int, value: Any) -> None:
        if index == len(frame.field_ids):
            frame.field_ids.append(field_id)
            frame.field_types.append(ftype)
            frame.field_values.append(value)
        else:
            frame.field_ids.insert(index, field_id)
            frame.field_types.insert(index, ftype)
            frame.field_values.insert(index, value)

    def _set_object_field(self, field_id: Any, ftype: int, value: Any) -> None:
        frame = self._require_object_frame()
        fid = _check_field_id(field_id)
        index = self._find_insert_index(frame, fid)
        self._insert_field_at(frame, index, fid, ftype, value)

    def _push_container(self, kind: int, field_id: int | None) -> None:
        self._ensure_active()
        if self._depth >= FWireMaxDepth:
            raise RapidbufError(ERapidbufStatus.kOutOfRange, "容器嵌套深度超出上限")
        parent = self._frames[self._depth - 1]
        if parent.kind == _BuildType.kObject:
            if field_id is None:
                raise RapidbufError(ERapidbufStatus.kInvalidArgument, "对象子容器必须提供合法 fieldId")
            fid = _check_field_id(field_id)
            self._find_insert_index(parent, fid)
        else:
            if field_id is not None:
                raise RapidbufError(ERapidbufStatus.kInvalidArgument, "数组元素不应指定 fieldId")
            fid = _NO_FIELD
            self._ensure_array_type(kind)

        depth = self._depth
        if depth < len(self._frames):
            self._frames[depth].reset(kind, fid)
        else:
            self._frames.append(_BuildFrame(kind, fid))
        self._depth = depth + 1

    def _attach_child(self, field_id: int, kind: int, offset: int) -> None:
        parent = self._frames[self._depth - 1]
        if parent.kind == _BuildType.kObject:
            index = self._find_insert_index(parent, field_id)
            self._insert_field_at(parent, index, field_id, kind, offset)
        else:
            parent.array_values.append(offset)

    @overload
    def begin_object(self, field_id: int) -> RapidbufBuilder: ...

    @overload
    def begin_object(self) -> RapidbufBuilder: ...

    def begin_object(self, field_id: int | None = None) -> RapidbufBuilder:
        self._push_container(_BuildType.kObject, field_id)
        return self

    def end_object(self) -> RapidbufBuilder:
        self._ensure_active()
        if self._depth <= 1:
            raise RapidbufError(ERapidbufStatus.kInvalidState, "当前没有可关闭的嵌套对象")
        frame = self._frames[self._depth - 1]
        if frame.kind != _BuildType.kObject:
            raise RapidbufError(ERapidbufStatus.kInvalidState, "当前栈顶容器不是对象")
        try:
            offset = self._encode_object_frame(frame)
        except Exception:
            self._failed = True
            raise
        parent_field = frame.parent_field
        frame.reset(_BuildType.kObject, _NO_FIELD)
        self._depth -= 1
        self._attach_child(parent_field, _BuildType.kObject, offset)
        return self

    @overload
    def begin_array(self, field_id: int) -> RapidbufBuilder: ...

    @overload
    def begin_array(self) -> RapidbufBuilder: ...

    def begin_array(self, field_id: int | None = None) -> RapidbufBuilder:
        self._push_container(_BuildType.kArray, field_id)
        return self

    def end_array(self) -> RapidbufBuilder:
        self._ensure_active()
        if self._depth <= 1:
            raise RapidbufError(ERapidbufStatus.kInvalidState, "当前没有可关闭的嵌套数组")
        frame = self._frames[self._depth - 1]
        if frame.kind != _BuildType.kArray:
            raise RapidbufError(ERapidbufStatus.kInvalidState, "当前栈顶容器不是数组")
        try:
            offset = self._encode_array_frame(frame)
        except Exception:
            self._failed = True
            raise
        parent_field = frame.parent_field
        frame.reset(_BuildType.kObject, _NO_FIELD)
        self._depth -= 1
        self._attach_child(parent_field, _BuildType.kArray, offset)
        return self

    # ---- 当前对象标量、字符串与字节字段 ----

    def set_bool(self, field_id: int, value: Any) -> RapidbufBuilder:
        self._set_object_field(field_id, _BuildType.kBool, 1 if value else 0)
        return self

    def set_int32(self, field_id: int, value: int) -> RapidbufBuilder:
        self._set_object_field(field_id, _BuildType.kInt32, _check_int32(value))
        return self

    def set_uint32(self, field_id: int, value: int) -> RapidbufBuilder:
        self._set_object_field(field_id, _BuildType.kUint32, _check_uint32(value))
        return self

    def set_int64(self, field_id: int, value: int) -> RapidbufBuilder:
        self._set_object_field(field_id, _BuildType.kInt64, _check_int64(value))
        return self

    def set_uint64(self, field_id: int, value: int) -> RapidbufBuilder:
        self._set_object_field(field_id, _BuildType.kUint64, _check_uint64(value))
        return self

    def set_float32(self, field_id: int, value: float) -> RapidbufBuilder:
        self._set_object_field(field_id, _BuildType.kFloat32, _check_float(value))
        return self

    def set_float64(self, field_id: int, value: float) -> RapidbufBuilder:
        self._set_object_field(field_id, _BuildType.kFloat64, _check_float(value))
        return self

    def set_string(self, field_id: int, value: Union[str, bytes]) -> RapidbufBuilder:
        frame = self._require_object_frame()
        fid = _check_field_id(field_id)
        index = self._find_insert_index(frame, fid)
        raw = value if isinstance(value, bytes) else _check_string(value)
        try:
            offset = self._writer.create_string(raw)
        except Exception:
            self._failed = True
            raise
        self._insert_field_at(frame, index, fid, _BuildType.kString, offset)
        return self

    def set_bytes(self, field_id: int, value: BufferLike) -> RapidbufBuilder:
        frame = self._require_object_frame()
        fid = _check_field_id(field_id)
        index = self._find_insert_index(frame, fid)
        mv = _to_byte_view(value)
        try:
            offset = self._writer.create_byte_vector(mv)
        except Exception:
            self._failed = True
            raise
        self._insert_field_at(frame, index, fid, _BuildType.kBytes, offset)
        return self

    # ---- 一步对象数组字段 ----

    def _prepare_object_field(self, field_id: Any) -> tuple[_BuildFrame, int, int]:
        frame = self._require_object_frame()
        fid = _check_field_id(field_id)
        return frame, fid, self._find_insert_index(frame, fid)

    def _create_raw_array(self, mv: memoryview, count: int, elem_size: int) -> int:
        try:
            return self._writer.create_raw_vector(mv, count, elem_size)
        except Exception:
            self._failed = True
            raise

    def set_bool_array(self, field_id: int, values: Iterable[Any]) -> RapidbufBuilder:
        frame, fid, insert_index = self._prepare_object_field(field_id)
        raw = bytes(1 if v else 0 for v in values)
        offset = self._create_raw_array(memoryview(raw), len(raw), 1)
        self._insert_field_at(frame, insert_index, fid, _BuildType.kArray, offset)
        return self

    def set_int32_array(self, field_id: int, values: Any) -> RapidbufBuilder:
        frame, fid, insert_index = self._prepare_object_field(field_id)
        mv, count = _pack_numeric_sequence(values, _TC_I32, 4, _FMT_SIGNED_INT)
        offset = self._create_raw_array(mv, count, 4)
        self._insert_field_at(frame, insert_index, fid, _BuildType.kArray, offset)
        return self

    def set_uint32_array(self, field_id: int, values: Any) -> RapidbufBuilder:
        frame, fid, insert_index = self._prepare_object_field(field_id)
        mv, count = _pack_numeric_sequence(values, _TC_U32, 4, _FMT_UNSIGNED_INT)
        offset = self._create_raw_array(mv, count, 4)
        self._insert_field_at(frame, insert_index, fid, _BuildType.kArray, offset)
        return self

    def set_int64_array(self, field_id: int, values: Any) -> RapidbufBuilder:
        frame, fid, insert_index = self._prepare_object_field(field_id)
        mv, count = _pack_numeric_sequence(values, _TC_I64, 8, _FMT_SIGNED_INT)
        offset = self._create_raw_array(mv, count, 8)
        self._insert_field_at(frame, insert_index, fid, _BuildType.kArray, offset)
        return self

    def set_uint64_array(self, field_id: int, values: Any) -> RapidbufBuilder:
        frame, fid, insert_index = self._prepare_object_field(field_id)
        mv, count = _pack_numeric_sequence(values, _TC_U64, 8, _FMT_UNSIGNED_INT)
        offset = self._create_raw_array(mv, count, 8)
        self._insert_field_at(frame, insert_index, fid, _BuildType.kArray, offset)
        return self

    def set_float32_array(self, field_id: int, values: Any) -> RapidbufBuilder:
        frame, fid, insert_index = self._prepare_object_field(field_id)
        mv, count = _pack_numeric_sequence(values, "f", 4, ("f",), is_float=True)
        offset = self._create_raw_array(mv, count, 4)
        self._insert_field_at(frame, insert_index, fid, _BuildType.kArray, offset)
        return self

    def set_float64_array(self, field_id: int, values: Any) -> RapidbufBuilder:
        frame, fid, insert_index = self._prepare_object_field(field_id)
        mv, count = _pack_numeric_sequence(values, "d", 8, ("d",), is_float=True)
        offset = self._create_raw_array(mv, count, 8)
        self._insert_field_at(frame, insert_index, fid, _BuildType.kArray, offset)
        return self

    def set_string_array(self, field_id: int, values: Iterable[Union[str, bytes]]) -> RapidbufBuilder:
        frame, fid, insert_index = self._prepare_object_field(field_id)
        raw_items = [v if isinstance(v, bytes) else _check_string(v) for v in values]
        writer = self._writer
        try:
            offsets = [writer.create_string(raw) for raw in raw_items]
            count = len(offsets)
            writer.start_vector(4, count, 4)
            for off in reversed(offsets):
                writer.add_offset(off)
            vec_off = writer.end_vector(count)
        except Exception:
            self._failed = True
            raise
        self._insert_field_at(frame, insert_index, fid, _BuildType.kArray, vec_off)
        return self

    def set_bytes_array(self, field_id: int, values: Iterable[BufferLike]) -> RapidbufBuilder:
        frame, fid, insert_index = self._prepare_object_field(field_id)
        views = [_to_byte_view(v) for v in values]
        writer = self._writer
        try:
            offsets = [writer.create_byte_vector(mv) for mv in views]
            count = len(offsets)
            writer.start_vector(4, count, 4)
            for off in reversed(offsets):
                writer.add_offset(off)
            vec_off = writer.end_vector(count)
        except Exception:
            self._failed = True
            raise
        self._insert_field_at(frame, insert_index, fid, _BuildType.kArray, vec_off)
        return self

    # ---- 当前数组元素追加 ----

    def add_bool(self, value: Any) -> RapidbufBuilder:
        frame = self._ensure_array_type(_BuildType.kBool)
        frame.array_values.append(1 if value else 0)
        return self

    def add_int32(self, value: int) -> RapidbufBuilder:
        v = _check_int32(value)
        frame = self._ensure_array_type(_BuildType.kInt32)
        frame.array_values.append(v)
        return self

    def add_uint32(self, value: int) -> RapidbufBuilder:
        v = _check_uint32(value)
        frame = self._ensure_array_type(_BuildType.kUint32)
        frame.array_values.append(v)
        return self

    def add_int64(self, value: int) -> RapidbufBuilder:
        v = _check_int64(value)
        frame = self._ensure_array_type(_BuildType.kInt64)
        frame.array_values.append(v)
        return self

    def add_uint64(self, value: int) -> RapidbufBuilder:
        v = _check_uint64(value)
        frame = self._ensure_array_type(_BuildType.kUint64)
        frame.array_values.append(v)
        return self

    def add_float32(self, value: float) -> RapidbufBuilder:
        v = _check_float(value)
        frame = self._ensure_array_type(_BuildType.kFloat32)
        frame.array_values.append(v)
        return self

    def add_float64(self, value: float) -> RapidbufBuilder:
        v = _check_float(value)
        frame = self._ensure_array_type(_BuildType.kFloat64)
        frame.array_values.append(v)
        return self

    def add_string(self, value: Union[str, bytes]) -> RapidbufBuilder:
        frame = self._ensure_array_type(_BuildType.kString)
        raw = value if isinstance(value, bytes) else _check_string(value)
        try:
            off = self._writer.create_string(raw)
        except Exception:
            self._failed = True
            raise
        frame.array_values.append(off)
        return self

    def add_bytes(self, value: BufferLike) -> RapidbufBuilder:
        frame = self._ensure_array_type(_BuildType.kBytes)
        mv = _to_byte_view(value)
        try:
            off = self._writer.create_byte_vector(mv)
        except Exception:
            self._failed = True
            raise
        frame.array_values.append(off)
        return self

    # ---- 完成序列化 ----

    def finish_view(self) -> memoryview:
        self._ensure_active()
        if self._depth != 1:
            raise RapidbufError(ERapidbufStatus.kInvalidState, "builder 已完成或仍有未关闭的嵌套容器")
        root_frame = self._frames[0]
        try:
            root_offset = self._encode_object_frame(root_frame)
            view = self._writer.finish_view(root_offset)
        except Exception:
            self._failed = True
            raise
        root_frame.field_ids.clear()
        root_frame.field_types.clear()
        root_frame.field_values.clear()
        self._finished = True
        return view

    def finish(self) -> bytes:
        return self.finish_view().tobytes()

    def _encode_object_frame(self, frame: _BuildFrame) -> int:
        writer = self._writer
        writer.begin_object()
        out_ids: list[int] = []
        out_offsets: list[int] = []

        for fid, ftype, val in zip(frame.field_ids, frame.field_types, frame.field_values):
            if ftype == _BuildType.kBool:
                writer.add_int8(val)
                out_ids.append(fid)
                out_offsets.append(writer._cap - writer._space)
            elif ftype == _BuildType.kInt32:
                writer.add_int32(val)
                out_ids.append(fid)
                out_offsets.append(writer._cap - writer._space)
            elif ftype == _BuildType.kUint32:
                writer.add_uint32(val)
                out_ids.append(fid)
                out_offsets.append(writer._cap - writer._space)
            elif ftype == _BuildType.kInt64:
                writer.add_int64(val)
                out_ids.append(fid)
                out_offsets.append(writer._cap - writer._space)
            elif ftype == _BuildType.kUint64:
                writer.add_uint64(val)
                out_ids.append(fid)
                out_offsets.append(writer._cap - writer._space)
            elif ftype == _BuildType.kFloat32:
                writer.add_float32(val)
                out_ids.append(fid)
                out_offsets.append(writer._cap - writer._space)
            elif ftype == _BuildType.kFloat64:
                writer.add_float64(val)
                out_ids.append(fid)
                out_offsets.append(writer._cap - writer._space)
            elif ftype in (_BuildType.kString, _BuildType.kBytes, _BuildType.kObject, _BuildType.kArray):
                if val != 0:
                    writer.add_offset(val)
                    out_ids.append(fid)
                    out_offsets.append(writer._cap - writer._space)
            else:
                raise RapidbufError(ERapidbufStatus.kTypeMismatch, "字段类型非法")

        return writer.finish_object(out_ids, out_offsets)

    def _encode_array_frame(self, frame: _BuildFrame) -> int:
        writer = self._writer
        values = frame.array_values
        count = len(values)
        etype = frame.array_element_type
        if etype == _BuildType.kBool:
            writer.start_vector(1, count, 1)
            for v in reversed(values):
                writer.write_int8(v)
            return writer.end_vector(count)
        if etype == _BuildType.kInt32:
            writer.start_vector(4, count, 4)
            for v in reversed(values):
                writer.write_int32(v)
            return writer.end_vector(count)
        if etype == _BuildType.kUint32:
            writer.start_vector(4, count, 4)
            for v in reversed(values):
                writer.write_uint32(v)
            return writer.end_vector(count)
        if etype == _BuildType.kInt64:
            writer.start_vector(8, count, 8)
            for v in reversed(values):
                writer.write_int64(v)
            return writer.end_vector(count)
        if etype == _BuildType.kUint64:
            writer.start_vector(8, count, 8)
            for v in reversed(values):
                writer.write_uint64(v)
            return writer.end_vector(count)
        if etype == _BuildType.kFloat32:
            writer.start_vector(4, count, 4)
            for v in reversed(values):
                writer.write_float32(v)
            return writer.end_vector(count)
        if etype == _BuildType.kFloat64:
            writer.start_vector(8, count, 8)
            for v in reversed(values):
                writer.write_float64(v)
            return writer.end_vector(count)
        if etype in (_BuildType.kString, _BuildType.kBytes, _BuildType.kObject, _BuildType.kArray):
            writer.start_vector(4, count, 4)
            for v in reversed(values):
                writer.add_offset(v)
            return writer.end_vector(count)
        if etype is None:
            writer.start_vector(1, 0, 1)
            return writer.end_vector(0)
        raise RapidbufError(ERapidbufStatus.kTypeMismatch, "数组元素类型非法")


class RapidbufReader:
    """原生 FlatBuffers table/vector 只读读取器（零拷贝 memoryview）。"""

    __slots__ = ("_mv", "_size", "_root")

    def __init__(self, data: BufferLike) -> None:
        self._mv: memoryview = _EMPTY_MV_B
        self._size: int = 0
        self._root: int = 0
        self.reset(data)

    @classmethod
    def open(cls, data: BufferLike) -> RapidbufReader:
        return cls(data)

    def __enter__(self) -> RapidbufReader:
        return self

    def __exit__(self, exc_type: Any, exc: Any, tb: Any) -> None:
        self.close()

    def close(self) -> None:
        self._mv = _EMPTY_MV_B
        self._size = 0
        self._root = 0

    def reset(self, data: BufferLike) -> RapidbufReader:
        self._mv = _EMPTY_MV_B
        self._size = 0
        self._root = 0
        mv = _to_byte_view(data, ERapidbufStatus.kInvalidBuffer).toreadonly()
        size = len(mv)
        if size > FWireMaxBufferSize:
            mv = _EMPTY_MV_B
            raise RapidbufError(ERapidbufStatus.kInvalidBuffer, "缓冲区大小超出上限")
        self._mv = mv
        self._size = size
        try:
            root = self._root_table()
            self._verify_table(root)
            self._root = root
        except Exception:
            mv = _EMPTY_MV_B
            self._mv = _EMPTY_MV_B
            self._size = 0
            self._root = 0
            raise
        return self

    def _guard(self, pos: int, size: int) -> None:
        if pos < 0 or size < 0 or pos + size > self._size:
            raise RapidbufError(ERapidbufStatus.kInvalidBuffer, "缓冲越界")

    def _root_table(self) -> int:
        self._guard(0, 4)
        root = _UNPACK_U32(self._mv, 0)[0]
        if root < 4:
            raise RapidbufError(ERapidbufStatus.kInvalidBuffer, "根表位置非法")
        self._guard(root, 4)
        return root

    def _verify_table(self, table_pos: int) -> None:
        self._guard(table_pos, 4)
        vtable_pos = table_pos - _UNPACK_I32(self._mv, table_pos)[0]
        self._guard(vtable_pos, 4)
        vtable_size = _UNPACK_U16(self._mv, vtable_pos)[0]
        object_size = _UNPACK_U16(self._mv, vtable_pos + 2)[0]
        if vtable_size < 4 or (vtable_size & 1) != 0 or object_size < 4:
            raise RapidbufError(ERapidbufStatus.kInvalidBuffer, "表头非法")
        self._guard(vtable_pos, vtable_size)
        self._guard(table_pos, object_size)

    def _object_position(self, obj: Any) -> int:
        if not _is_strict_int(obj) or (obj & _ARRAY_HANDLE_FLAG) != 0 or obj < 4 or obj > self._size - 4:
            raise RapidbufError(ERapidbufStatus.kInvalidHandle, "无效的对象句柄")
        return int(obj)

    def _array_position(self, arr: Any) -> int:
        if not _is_strict_int(arr) or (arr & _ARRAY_HANDLE_FLAG) == 0:
            raise RapidbufError(ERapidbufStatus.kInvalidHandle, "容器句柄类型错误")
        pos = arr ^ _ARRAY_HANDLE_FLAG
        if pos < 4 or pos > self._size - 4:
            raise RapidbufError(ERapidbufStatus.kInvalidHandle, "无效的数组句柄")
        return int(pos)

    def _resolve_target(self, obj_or_field_id: int, field_id: int | None) -> tuple[int, int]:
        if field_id is None:
            return self._root, obj_or_field_id
        return obj_or_field_id, field_id

    def _resolve_field_pos(self, obj: Any, field_id: Any, min_width: int) -> int:
        table_pos = self._object_position(obj)
        fid = _check_field_id(field_id)
        slot = 4 + (fid << 1)
        self._guard(table_pos, 4)
        vtable_pos = table_pos - _UNPACK_I32(self._mv, table_pos)[0]
        self._guard(vtable_pos, 4)
        vtable_size = _UNPACK_U16(self._mv, vtable_pos)[0]
        object_size = _UNPACK_U16(self._mv, vtable_pos + 2)[0]
        if vtable_size < 4 or (vtable_size & 1) != 0 or object_size < 4:
            raise RapidbufError(ERapidbufStatus.kInvalidBuffer, "表头非法")
        if slot >= vtable_size:
            return 0
        self._guard(vtable_pos + slot, 2)
        offset = _UNPACK_U16(self._mv, vtable_pos + slot)[0]
        if offset == 0:
            return 0
        if offset < 4 or offset + min_width > object_size:
            raise RapidbufError(ERapidbufStatus.kInvalidBuffer, "字段偏移超出表内联边界")
        pos = table_pos + offset
        self._guard(pos, min_width)
        return pos

    def _field_data_position(self, obj: Any, field_id: Any, size: int) -> int:
        return self._resolve_field_pos(obj, field_id, size)

    def _field_pointer(self, obj: Any, field_id: Any) -> int:
        return self._resolve_field_pos(obj, field_id, 4)

    def _indirect(self, offset_pos: int) -> int:
        self._guard(offset_pos, 4)
        relative = _UNPACK_U32(self._mv, offset_pos)[0]
        if relative == 0:
            raise RapidbufError(ERapidbufStatus.kInvalidBuffer, "空偏移")
        target = offset_pos + relative
        self._guard(target, 4)
        return target

    def _field_target(self, obj: Any, field_id: Any) -> int:
        offset_pos = self._field_pointer(obj, field_id)
        return 0 if offset_pos == 0 else self._indirect(offset_pos)

    def _vector_count(self, vector_pos: int, element_size: int) -> int:
        self._guard(vector_pos, 4)
        count = _UNPACK_U32(self._mv, vector_pos)[0]
        self._guard(vector_pos + 4, count * element_size)
        return count

    def _resolve_array_field(self, obj_or_field_id: int, field_id: int | None) -> int:
        obj, fid = self._resolve_target(obj_or_field_id, field_id)
        position = self._field_target(obj, fid)
        if position == 0:
            return 0
        self._vector_count(position, 1)
        return position | _ARRAY_HANDLE_FLAG

    def _string_at(self, offset_pos: int) -> str:
        string_pos = self._indirect(offset_pos)
        size = _UNPACK_U32(self._mv, string_pos)[0]
        start = string_pos + 4
        self._guard(start, size + 1)
        if self._mv[start + size] != 0:
            raise RapidbufError(ERapidbufStatus.kInvalidBuffer, "字符串缺少终止符")
        if size == 0:
            return ""
        try:
            return bytes(self._mv[start:start + size]).decode("utf-8")
        except UnicodeDecodeError as exc:
            raise RapidbufError(ERapidbufStatus.kInvalidBuffer, "非法 UTF-8 字符串") from exc

    def _bytes_view_at(self, offset_pos: int) -> memoryview:
        vector_pos = self._indirect(offset_pos)
        count = self._vector_count(vector_pos, 1)
        if count == 0:
            return _EMPTY_MV_B
        data_pos = vector_pos + 4
        return self._mv[data_pos:data_pos + count]

    def _array_element_offset(self, arr: int, index: Any) -> int:
        vector_pos = self._array_position(arr)
        count = self._vector_count(vector_pos, 4)
        if not _is_strict_int(index) or index < 0 or index >= count:
            raise RapidbufError(ERapidbufStatus.kOutOfRange, "数组下标越界")
        return vector_pos + 4 + (int(index) << 2)

    def _read_scalar_view(self, arr: int, elem_size: int, typecode: str, empty: memoryview) -> memoryview:
        vector_pos = self._array_position(arr)
        count = self._vector_count(vector_pos, elem_size)
        if count == 0:
            return empty
        data_pos = vector_pos + 4
        byte_len = count * elem_size
        return self._mv[data_pos:data_pos + byte_len].cast(typecode)

    # ---- 字段存在性与嵌套容器（1 参读根对象，2 参读指定 obj） ----

    def has(self, obj_or_field_id: int, field_id: int | None = None) -> bool:
        obj, fid = self._resolve_target(obj_or_field_id, field_id)
        return self._resolve_field_pos(obj, fid, 1) != 0

    def get_object(self, obj_or_field_id: int, field_id: int | None = None) -> int:
        obj, fid = self._resolve_target(obj_or_field_id, field_id)
        position = self._field_target(obj, fid)
        if position == 0:
            raise RapidbufError(ERapidbufStatus.kFieldMissing, "对象字段不存在")
        self._verify_table(position)
        return position

    def get_array(self, obj_or_field_id: int, field_id: int | None = None) -> int:
        obj, fid = self._resolve_target(obj_or_field_id, field_id)
        position = self._field_target(obj, fid)
        if position == 0:
            raise RapidbufError(ERapidbufStatus.kFieldMissing, "数组字段不存在")
        self._vector_count(position, 1)
        return position | _ARRAY_HANDLE_FLAG

    # ---- 标量、字符串与字节字段 ----

    def get_bool(self, obj_or_field_id: int, field_id: int | None = None) -> bool:
        obj, fid = self._resolve_target(obj_or_field_id, field_id)
        pos = self._field_data_position(obj, fid, 1)
        return pos != 0 and self._mv[pos] != 0

    def get_int32(self, obj_or_field_id: int, field_id: int | None = None) -> int:
        obj, fid = self._resolve_target(obj_or_field_id, field_id)
        pos = self._field_data_position(obj, fid, 4)
        return 0 if pos == 0 else _UNPACK_I32(self._mv, pos)[0]

    def get_uint32(self, obj_or_field_id: int, field_id: int | None = None) -> int:
        obj, fid = self._resolve_target(obj_or_field_id, field_id)
        pos = self._field_data_position(obj, fid, 4)
        return 0 if pos == 0 else _UNPACK_U32(self._mv, pos)[0]

    def get_int64(self, obj_or_field_id: int, field_id: int | None = None) -> int:
        obj, fid = self._resolve_target(obj_or_field_id, field_id)
        pos = self._field_data_position(obj, fid, 8)
        return 0 if pos == 0 else _UNPACK_I64(self._mv, pos)[0]

    def get_uint64(self, obj_or_field_id: int, field_id: int | None = None) -> int:
        obj, fid = self._resolve_target(obj_or_field_id, field_id)
        pos = self._field_data_position(obj, fid, 8)
        return 0 if pos == 0 else _UNPACK_U64(self._mv, pos)[0]

    def get_float32(self, obj_or_field_id: int, field_id: int | None = None) -> float:
        obj, fid = self._resolve_target(obj_or_field_id, field_id)
        pos = self._field_data_position(obj, fid, 4)
        return 0.0 if pos == 0 else _UNPACK_F32(self._mv, pos)[0]

    def get_float64(self, obj_or_field_id: int, field_id: int | None = None) -> float:
        obj, fid = self._resolve_target(obj_or_field_id, field_id)
        pos = self._field_data_position(obj, fid, 8)
        return 0.0 if pos == 0 else _UNPACK_F64(self._mv, pos)[0]

    def get_string(self, obj_or_field_id: int, field_id: int | None = None) -> str:
        obj, fid = self._resolve_target(obj_or_field_id, field_id)
        offset_pos = self._field_pointer(obj, fid)
        if offset_pos == 0:
            raise RapidbufError(ERapidbufStatus.kFieldMissing, "字符串字段不存在")
        return self._string_at(offset_pos)

    def get_bytes_view(self, obj_or_field_id: int, field_id: int | None = None) -> memoryview:
        obj, fid = self._resolve_target(obj_or_field_id, field_id)
        offset_pos = self._field_pointer(obj, fid)
        if offset_pos == 0:
            raise RapidbufError(ERapidbufStatus.kFieldMissing, "字节字段不存在")
        return self._bytes_view_at(offset_pos)

    def get_bytes(self, obj_or_field_id: int, field_id: int | None = None) -> bytes:
        return self.get_bytes_view(obj_or_field_id, field_id).tobytes()

    # ---- 数组字段零拷贝 memoryview（缺失返回空视图） ----

    def get_bool_view(self, obj_or_field_id: int, field_id: int | None = None) -> memoryview:
        arr = self._resolve_array_field(obj_or_field_id, field_id)
        return _EMPTY_MV_B if arr == 0 else self.read_bool_view(arr)

    def get_int32_view(self, obj_or_field_id: int, field_id: int | None = None) -> memoryview:
        arr = self._resolve_array_field(obj_or_field_id, field_id)
        return _EMPTY_MV_I32 if arr == 0 else self.read_int32_view(arr)

    def get_uint32_view(self, obj_or_field_id: int, field_id: int | None = None) -> memoryview:
        arr = self._resolve_array_field(obj_or_field_id, field_id)
        return _EMPTY_MV_U32 if arr == 0 else self.read_uint32_view(arr)

    def get_int64_view(self, obj_or_field_id: int, field_id: int | None = None) -> memoryview:
        arr = self._resolve_array_field(obj_or_field_id, field_id)
        return _EMPTY_MV_I64 if arr == 0 else self.read_int64_view(arr)

    def get_uint64_view(self, obj_or_field_id: int, field_id: int | None = None) -> memoryview:
        arr = self._resolve_array_field(obj_or_field_id, field_id)
        return _EMPTY_MV_U64 if arr == 0 else self.read_uint64_view(arr)

    def get_float32_view(self, obj_or_field_id: int, field_id: int | None = None) -> memoryview:
        arr = self._resolve_array_field(obj_or_field_id, field_id)
        return _EMPTY_MV_F32 if arr == 0 else self.read_float32_view(arr)

    def get_float64_view(self, obj_or_field_id: int, field_id: int | None = None) -> memoryview:
        arr = self._resolve_array_field(obj_or_field_id, field_id)
        return _EMPTY_MV_F64 if arr == 0 else self.read_float64_view(arr)

    # ---- 数组字段读取为 Python list（缺失返回 []） ----

    def get_bool_array(self, obj_or_field_id: int, field_id: int | None = None) -> list[bool]:
        arr = self._resolve_array_field(obj_or_field_id, field_id)
        return [] if arr == 0 else self.read_bool_array(arr)

    def get_int32_array(self, obj_or_field_id: int, field_id: int | None = None) -> list[int]:
        arr = self._resolve_array_field(obj_or_field_id, field_id)
        return [] if arr == 0 else self.read_int32_array(arr)

    def get_uint32_array(self, obj_or_field_id: int, field_id: int | None = None) -> list[int]:
        arr = self._resolve_array_field(obj_or_field_id, field_id)
        return [] if arr == 0 else self.read_uint32_array(arr)

    def get_int64_array(self, obj_or_field_id: int, field_id: int | None = None) -> list[int]:
        arr = self._resolve_array_field(obj_or_field_id, field_id)
        return [] if arr == 0 else self.read_int64_array(arr)

    def get_uint64_array(self, obj_or_field_id: int, field_id: int | None = None) -> list[int]:
        arr = self._resolve_array_field(obj_or_field_id, field_id)
        return [] if arr == 0 else self.read_uint64_array(arr)

    def get_float32_array(self, obj_or_field_id: int, field_id: int | None = None) -> list[float]:
        arr = self._resolve_array_field(obj_or_field_id, field_id)
        return [] if arr == 0 else self.read_float32_array(arr)

    def get_float64_array(self, obj_or_field_id: int, field_id: int | None = None) -> list[float]:
        arr = self._resolve_array_field(obj_or_field_id, field_id)
        return [] if arr == 0 else self.read_float64_array(arr)

    def get_string_array(self, obj_or_field_id: int, field_id: int | None = None) -> list[str]:
        arr = self._resolve_array_field(obj_or_field_id, field_id)
        return [] if arr == 0 else self.read_string_array(arr)

    def get_bytes_array(self, obj_or_field_id: int, field_id: int | None = None) -> list[bytes]:
        arr = self._resolve_array_field(obj_or_field_id, field_id)
        return [] if arr == 0 else self.read_bytes_array(arr)

    # ---- 数组句柄访问 ----

    def array_size(self, arr: int) -> int:
        vector_pos = self._array_position(arr)
        return self._vector_count(vector_pos, 1)

    def get_array_string(self, arr: int, index: int) -> str:
        return self._string_at(self._array_element_offset(arr, index))

    def get_array_bytes_view(self, arr: int, index: int) -> memoryview:
        return self._bytes_view_at(self._array_element_offset(arr, index))

    def get_array_bytes(self, arr: int, index: int) -> bytes:
        return self.get_array_bytes_view(arr, index).tobytes()

    def get_array_object(self, arr: int, index: int) -> int:
        target = self._indirect(self._array_element_offset(arr, index))
        self._verify_table(target)
        return target

    def get_array_array(self, arr: int, index: int) -> int:
        target = self._indirect(self._array_element_offset(arr, index))
        self._vector_count(target, 1)
        return target | _ARRAY_HANDLE_FLAG

    def read_bool_view(self, arr: int) -> memoryview:
        vector_pos = self._array_position(arr)
        count = self._vector_count(vector_pos, 1)
        if count == 0:
            return _EMPTY_MV_B
        data_pos = vector_pos + 4
        return self._mv[data_pos:data_pos + count]

    def read_int32_view(self, arr: int) -> memoryview:
        return self._read_scalar_view(arr, 4, _TC_I32, _EMPTY_MV_I32)

    def read_uint32_view(self, arr: int) -> memoryview:
        return self._read_scalar_view(arr, 4, _TC_U32, _EMPTY_MV_U32)

    def read_int64_view(self, arr: int) -> memoryview:
        return self._read_scalar_view(arr, 8, _TC_I64, _EMPTY_MV_I64)

    def read_uint64_view(self, arr: int) -> memoryview:
        return self._read_scalar_view(arr, 8, _TC_U64, _EMPTY_MV_U64)

    def read_float32_view(self, arr: int) -> memoryview:
        return self._read_scalar_view(arr, 4, "f", _EMPTY_MV_F32)

    def read_float64_view(self, arr: int) -> memoryview:
        return self._read_scalar_view(arr, 8, "d", _EMPTY_MV_F64)

    def read_bool_array(self, arr: int) -> list[bool]:
        mv = self.read_bool_view(arr)
        return [b != 0 for b in mv] if len(mv) else []

    def read_int32_array(self, arr: int) -> list[int]:
        return self.read_int32_view(arr).tolist()

    def read_uint32_array(self, arr: int) -> list[int]:
        return self.read_uint32_view(arr).tolist()

    def read_int64_array(self, arr: int) -> list[int]:
        return self.read_int64_view(arr).tolist()

    def read_uint64_array(self, arr: int) -> list[int]:
        return self.read_uint64_view(arr).tolist()

    def read_float32_array(self, arr: int) -> list[float]:
        return self.read_float32_view(arr).tolist()

    def read_float64_array(self, arr: int) -> list[float]:
        return self.read_float64_view(arr).tolist()

    def read_string_array(self, arr: int) -> list[str]:
        vector_pos = self._array_position(arr)
        count = self._vector_count(vector_pos, 4)
        if count == 0:
            return []
        data_pos = vector_pos + 4
        return [self._string_at(data_pos + (i << 2)) for i in range(count)]

    def read_bytes_array(self, arr: int) -> list[bytes]:
        vector_pos = self._array_position(arr)
        count = self._vector_count(vector_pos, 4)
        if count == 0:
            return []
        data_pos = vector_pos + 4
        return [self._bytes_view_at(data_pos + (i << 2)).tobytes() for i in range(count)]


class Rapidbuf:
    """纯 Python 二进制协议入口（对齐 C++ / TypeScript / C# 接口风格）。"""

    @staticmethod
    def abi_version() -> int:
        return ABI_VERSION

    @staticmethod
    def proto_version() -> int:
        return PROTO_VERSION

    @staticmethod
    def create_builder() -> RapidbufBuilder:
        return RapidbufBuilder.create()

    @staticmethod
    def open_reader(data: BufferLike) -> RapidbufReader:
        return RapidbufReader.open(data)


Builder = RapidbufBuilder
Reader = RapidbufReader

__all__ = [
    "ABI_VERSION",
    "PROTO_VERSION",
    "FWireMaxFieldId",
    "FWireMaxDepth",
    "FWireMaxBufferSize",
    "ERapidbufStatus",
    "OK",
    "INVALID_ARGUMENT",
    "INVALID_BUFFER",
    "FIELD_MISSING",
    "TYPE_MISMATCH",
    "OUT_OF_RANGE",
    "INVALID_HANDLE",
    "INVALID_STATE",
    "BUFFER_TOO_SMALL",
    "OUT_OF_MEMORY",
    "INCOMPLETE",
    "RapidbufError",
    "RapidbufBuilder",
    "RapidbufReader",
    "Builder",
    "Reader",
    "Rapidbuf",
]
