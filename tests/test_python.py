#!/usr/bin/env python3
import array
import ctypes
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "python"))

import rapidbuf  # noqa: E402
from rapidbuf import (  # noqa: E402
    ABI_VERSION,
    ERapidbufStatus,
    PROTO_VERSION,
    Rapidbuf,
    RapidbufError,
)


def expect_status(fn, expected_status):
    try:
        fn()
    except RapidbufError as error:
        assert error.status == expected_status, (
            f"expected status {expected_status}, got {error.status}"
        )
        assert error.status_code() == expected_status
        return
    raise AssertionError(f"expected RapidbufError({expected_status}), but succeeded")


def build_interop_sample(sparse: bool = True) -> bytes:
    with Rapidbuf.create_builder() as builder:
        builder.set_uint32(0, 17)
        builder.set_bool(1, False)
        builder.set_int32(2, -1234567)
        builder.set_uint32(3, 42)
        builder.set_int64(4, -8000000000)
        builder.set_uint64(5, 15000000000)
        builder.set_float32(6, 1.25)
        builder.set_float64(7, -123.5)
        builder.set_string(8, "a\0b")
        builder.set_string(9, "")
        builder.set_bytes(10, bytes([0, 1, 2, 255]))

        builder.set_float64_array(11, [1.5, -2.25, 1000.0])
        builder.set_int32_array(12, [-1, 0, 1])
        builder.begin_array(13).end_array()
        builder.set_float64_array(14, [])
        builder.set_bool_array(15, [True, False, True])
        builder.set_int64_array(16, [-9223372036854775808, 4])
        builder.set_uint64_array(17, [0, 18446744073709551615])
        builder.set_float32_array(18, [-0.0, 2.5])

        builder.begin_object(20)
        builder.set_string(100, "nested")
        builder.begin_array(101)
        builder.begin_object()
        builder.set_int32(1, 777)
        builder.end_object()
        builder.end_array()
        builder.end_object()

        builder.set_string_array(30, ["first", "", "a\0b"])
        builder.set_bytes_array(31, [bytes([0, 1, 2, 255]), b""])
        builder.begin_array(32)
        builder.begin_array().add_int32(1).add_int32(2).end_array()
        builder.begin_array().add_int32(3).end_array()
        builder.end_array()

        builder.set_int32(41, 0)
        builder.set_uint32(42, 0)
        builder.set_int64(43, 0)
        builder.set_uint64(44, 0)
        builder.set_float32(45, 0.0)
        builder.set_float64(46, 0.0)
        if sparse:
            builder.set_uint32(32764, 1234)
        return builder.finish()


def check_interop_sample(data, sparse: bool = True) -> None:
    with Rapidbuf.open_reader(data) as reader:
        assert not hasattr(reader, "root")
        assert reader.get_uint32(0) == 17
        assert reader.get_bool(1) is False
        assert reader.has(1) is True
        assert reader.get_int32(2) == -1234567
        assert reader.get_uint32(3) == 42
        assert reader.get_int64(4) == -8000000000
        assert reader.get_uint64(5) == 15000000000
        assert reader.get_float32(6) == 1.25
        assert reader.get_float64(7) == -123.5
        assert reader.get_string(8) == "a\0b"
        assert reader.get_string(9) == ""
        assert reader.has(9) is True
        assert reader.get_bytes(10) == bytes([0, 1, 2, 255])

        assert reader.get_float64_view(11).tolist() == [1.5, -2.25, 1000.0]
        assert reader.get_int32_view(12).tolist() == [-1, 0, 1]
        assert reader.array_size(reader.get_array(13)) == 0
        assert reader.get_float64_view(14).tolist() == []
        assert reader.get_bool_view(15).tolist() == [1, 0, 1]
        assert reader.get_bool_array(15) == [True, False, True]
        assert reader.get_int64_view(16).tolist() == [-9223372036854775808, 4]
        assert reader.get_uint64_view(17).tolist() == [0, 18446744073709551615]
        assert reader.get_float32_view(18).tolist() == [-0.0, 2.5]

        child = reader.get_object(20)
        assert reader.get_string(child, 100) == "nested"
        objects = reader.get_array(child, 101)
        item = reader.get_array_object(objects, 0)
        assert reader.get_int32(item, 1) == 777
        assert reader.get_string_array(30) == ["first", "", "a\0b"]
        assert reader.get_bytes_array(31) == [bytes([0, 1, 2, 255]), b""]

        nested = reader.get_array(32)
        first = reader.get_array_array(nested, 0)
        second = reader.get_array_array(nested, 1)
        assert reader.read_int32_view(first).tolist() == [1, 2]
        assert reader.read_int32_view(second).tolist() == [3]
        assert reader.read_int32_array(first) == [1, 2]
        assert reader.read_int32_array(second) == [3]

        for fid in (41, 42, 43, 44, 45, 46):
            assert reader.has(fid) is True
        assert reader.get_int32(41) == 0
        assert reader.get_uint32(42) == 0
        assert reader.get_int64(43) == 0
        assert reader.get_uint64(44) == 0
        assert reader.get_float32(45) == 0.0
        assert reader.get_float64(46) == 0.0
        assert reader.has(999) is False
        assert reader.get_int32(999) == 0
        assert reader.get_int32_array(999) == []
        assert reader.get_float64_view(999).nbytes == 0
        if sparse:
            assert reader.get_uint32(32764) == 1234


def check_c_cpp_header_parity() -> None:
    c_loader = (ROOT / "loader" / "c" / "rapidbuf-c.h").read_text(encoding="utf-8")
    cpp_loader = (ROOT / "loader" / "cpp" / "rapidbuf-cpp.h").read_text(encoding="utf-8")
    native_header = (ROOT / "include" / "rapidbuf.h").read_text(encoding="utf-8")
    declarations = set(
        re.findall(
            r"RAPIDBUF_EXPORT\s+(?:uint32_t|void|rapidbuf_status_t)\s+RAPIDBUF_CALL\s+"
            r"(rapidbuf_[a-z0-9_]+)\s*\(",
            native_header,
        )
    )
    wrappers = set(
        re.findall(
            r"^inline\s+(?:uint32_t|void|rapidbuf_status_t)\s+(rapidbuf_[a-z0-9_]+)\s*\(",
            cpp_loader,
            re.MULTILINE,
        )
    )
    wrappers -= {"rapidbuf_set_api_ptr", "rapidbuf_clear_api"}
    binding_rows = re.findall(
        r'\{"(rapidbuf_[a-z0-9_]+)", offsetof\(rapidbuf_api_t, (rapidbuf_[a-z0-9_]+)\), '
        r'sizeof\(\(\(rapidbuf_api_t \*\)NULL\)->(rapidbuf_[a-z0-9_]+)\)\}',
        c_loader,
    )
    assert all(row[0] == row[1] == row[2] for row in binding_rows)
    bindings = {row[0] for row in binding_rows}
    assert len(declarations) == 61
    assert declarations == wrappers == bindings


def probe_reader(reader: rapidbuf.RapidbufReader) -> None:
    for fn in (
        lambda: reader.get_bool(0),
        lambda: reader.get_int32(1),
        lambda: reader.get_uint32(2),
        lambda: reader.get_int64(3),
        lambda: reader.get_uint64(4),
        lambda: reader.get_float32(5),
        lambda: reader.get_float64(6),
        lambda: reader.get_string(7),
        lambda: reader.get_bytes(8),
    ):
        try:
            fn()
        except RapidbufError:
            pass
    try:
        obj = reader.get_object(20)
        reader.get_string(obj, 100)
        reader.get_int32(obj, 1)
    except RapidbufError:
        pass
    try:
        arr = reader.get_array(30)
        reader.array_size(arr)
        reader.get_array_string(arr, 0)
    except RapidbufError:
        pass
    try:
        arr = reader.get_array(12)
        reader.read_int32_view(arr)
        reader.read_int32_array(arr)
    except RapidbufError:
        pass


def run_unit_tests() -> None:
    assert Rapidbuf.abi_version() == ABI_VERSION == 1
    assert Rapidbuf.proto_version() == PROTO_VERSION == 1
    assert not hasattr(rapidbuf, "NO_FIELD")
    assert not hasattr(rapidbuf, "kRapidbufNoField")
    check_c_cpp_header_parity()

    # 1. Full interop sample roundtrip
    sample = build_interop_sample(True)
    check_interop_sample(sample, True)

    # 2. Zero-copy memoryview, unaligned slice, bytearray, get_bytes_view
    unaligned = memoryview(b"\xff" + sample)[1:]
    with Rapidbuf.open_reader(unaligned) as r_unaligned:
        assert r_unaligned.get_uint32(0) == 17
        assert r_unaligned.get_string(8) == "a\0b"
        f64_mv = r_unaligned.get_float64_view(11)
        assert f64_mv.readonly and f64_mv.format == "d" and f64_mv.tolist() == [1.5, -2.25, 1000.0]
        bytes_mv = r_unaligned.get_bytes_view(10)
        assert bytes_mv.readonly and bytes_mv.tobytes() == bytes([0, 1, 2, 255])

    with Rapidbuf.open_reader(bytearray(sample)) as r_ba:
        assert r_ba.get_bytes(10) == bytes([0, 1, 2, 255])
        r_ba.reset(sample)
        assert r_ba.get_uint32(3) == 42

    # 3. Typed array.array & sliced memoryview fast-path parity with Python lists
    i32_sub = memoryview(array.array(rapidbuf._TC_I32, [0, -10, 20, -30, 40, 50]))[1:5]
    u32_sub = memoryview(array.array(rapidbuf._TC_U32, [0, 1, 2, 3, 0xFFFFFFFF]))[1:5]
    i64_sub = memoryview(array.array(rapidbuf._TC_I64, [0, -10, 20, -30, 40]))[1:5]
    u64_sub = memoryview(array.array(rapidbuf._TC_U64, [0, 10, 20, 30, 40]))[1:5]
    f32_sub = memoryview(array.array("f", [0.0, 1.25, -2.5, 3.5, 4.75]))[1:5]
    f64_sub = memoryview(array.array("d", [-99.0, 1.5, -2.25, 3.75, 4.125, 5.5, 99.0]))[1:6]

    b_typed = Rapidbuf.create_builder()
    b_typed.set_int32_array(0, i32_sub)
    b_typed.set_uint32_array(1, u32_sub)
    b_typed.set_int64_array(2, i64_sub)
    b_typed.set_uint64_array(3, u64_sub)
    b_typed.set_float32_array(4, f32_sub)
    b_typed.set_float64_array(5, f64_sub)
    b_typed.set_float64_array(6, f64_sub[:3])
    b_typed.set_float64_array(7, array.array("d"))

    b_plain = Rapidbuf.create_builder()
    b_plain.set_int32_array(0, i32_sub.tolist())
    b_plain.set_uint32_array(1, u32_sub.tolist())
    b_plain.set_int64_array(2, i64_sub.tolist())
    b_plain.set_uint64_array(3, u64_sub.tolist())
    b_plain.set_float32_array(4, f32_sub.tolist())
    b_plain.set_float64_array(5, f64_sub.tolist())
    b_plain.set_float64_array(6, f64_sub[:3].tolist())
    b_plain.set_float64_array(7, [])

    bytes_typed = b_typed.finish()
    bytes_plain = b_plain.finish()
    assert bytes_typed == bytes_plain

    # 4. Snapshot safety for mutable bytearray inputs
    b_snap = Rapidbuf.create_builder()
    field_ba = bytearray([1, 2, 3])
    elem_ba = bytearray([4, 5, 6])
    b_snap.set_bytes(0, field_ba)
    b_snap.begin_array(1).add_bytes(elem_ba).end_array()
    field_ba[0] = 9
    elem_ba[0] = 9
    r_snap = Rapidbuf.open_reader(b_snap.finish())
    assert r_snap.get_bytes(0) == b"\x01\x02\x03"
    assert r_snap.get_array_bytes(r_snap.get_array(1), 0) == b"\x04\x05\x06"

    # 5. explicit zero/false retention, reset(), finish_view(), 2D bulk arrays, invalid UTF-8
    with Rapidbuf.create_builder() as b2:
        b2.set_bool(1, False)
        b2.set_int32(2, 0)
        b2.set_float64_array(3, array.array("d", [1.0, 2.0, 3.0]))
        b2.reset()

        b2.set_bool(1, False)
        b2.set_int32(2, 0)
        b2.set_float64_array(3, array.array("d", [10.0, 20.0, 30.0]))
        expect_status(lambda: b2.begin_object(), ERapidbufStatus.kInvalidArgument)
        expect_status(lambda: b2.begin_array(), ERapidbufStatus.kInvalidArgument)
        b2.begin_array(4)
        expect_status(lambda: b2.begin_object(0), ERapidbufStatus.kInvalidArgument)
        expect_status(lambda: b2.begin_object(0xFFFFFFFF), ERapidbufStatus.kInvalidArgument)
        expect_status(lambda: b2.begin_array(0), ERapidbufStatus.kInvalidArgument)
        expect_status(lambda: b2.set_int32_array(0, [1]), ERapidbufStatus.kInvalidState)
        expect_status(lambda: b2.set_int32_array(0xFFFFFFFF, [1]), ERapidbufStatus.kInvalidState)
        b2.begin_array().add_float64(1.5).add_float64(2.5).end_array()
        b2.begin_array().add_float64(3.5).add_float64(4.5).add_float64(5.5).end_array()
        b2.end_array()
        b2.set_string(5, b"\xff\xfe")
        view = b2.finish_view()
        assert view.readonly and len(view) > 0
        expect_status(lambda: b2.finish_view(), ERapidbufStatus.kInvalidState)
        expect_status(lambda: b2.finish(), ERapidbufStatus.kInvalidState)

        with Rapidbuf.open_reader(view) as r2:
            assert r2.has(1) and r2.get_bool(1) is False
            assert r2.has(2) and r2.get_int32(2) == 0
            assert not r2.has(99)
            assert r2.get_float64_view(3).tolist() == [10.0, 20.0, 30.0]
            mat = r2.get_array(4)
            assert r2.read_float64_view(r2.get_array_array(mat, 0)).tolist() == [1.5, 2.5]
            assert r2.read_float64_view(r2.get_array_array(mat, 1)).tolist() == [3.5, 4.5, 5.5]
            expect_status(lambda: r2.get_string(5), ERapidbufStatus.kInvalidBuffer)

    # 6. Validation & status code parity
    b_err = Rapidbuf.create_builder()
    b_err.set_uint32(0, 1)
    expect_status(lambda: b_err.set_uint32(0, 2), ERapidbufStatus.kInvalidArgument)
    expect_status(lambda: b_err.set_int32(1, True), ERapidbufStatus.kInvalidArgument)
    expect_status(lambda: b_err.set_int32(1, 0x80000000), ERapidbufStatus.kInvalidArgument)
    expect_status(lambda: b_err.set_uint32(1, -1), ERapidbufStatus.kInvalidArgument)
    expect_status(lambda: b_err.set_uint32(32765, 1), ERapidbufStatus.kOutOfRange)
    expect_status(lambda: b_err.set_uint32(-1, 1), ERapidbufStatus.kOutOfRange)
    b_err.begin_array(1)
    b_err.add_int32(1)
    expect_status(lambda: b_err.add_float64(1.0), ERapidbufStatus.kTypeMismatch)
    expect_status(lambda: b_err.finish(), ERapidbufStatus.kInvalidState)
    b_err.end_array()
    expect_status(lambda: b_err.end_object(), ERapidbufStatus.kInvalidState)

    deep = Rapidbuf.create_builder()
    for _ in range(63):
        deep.begin_object(1)
    expect_status(lambda: deep.begin_object(1), ERapidbufStatus.kOutOfRange)

    huge = Rapidbuf.create_builder()
    for i in range(8192):
        huge.set_float64(i, 1.0)
    expect_status(lambda: huge.finish(), ERapidbufStatus.kOutOfRange)
    expect_status(lambda: huge.finish(), ERapidbufStatus.kInvalidState)
    huge.reset()
    huge.set_int32(0, 7)
    assert Rapidbuf.open_reader(huge.finish()).get_int32(0) == 7

    expect_status(lambda: Rapidbuf.create_builder().set_float64(0, 10**400), ERapidbufStatus.kInvalidArgument)
    expect_status(lambda: Rapidbuf.create_builder().set_float32(0, 10**400), ERapidbufStatus.kInvalidArgument)

    # Multi-dimensional and 0-D format='B' memoryviews must flatten cleanly without desynchronizing offsets.
    mv_2d = memoryview(b"abcdefgh").cast("B", shape=[2, 4])
    mv_0d = memoryview(b"Z").cast("B", shape=[])
    mv_empty_2d = memoryview((ctypes.c_uint8 * 2 * 0)())
    assert mv_empty_2d.ndim == 2 and mv_empty_2d.nbytes == 0
    b_nd = Rapidbuf.create_builder()
    b_nd.set_string(0, "before")
    b_nd.set_bytes(1, mv_2d)
    b_nd.set_bytes(2, mv_0d)
    b_nd.set_bytes(3, mv_empty_2d)
    b_nd.set_string(4, "after")
    nd_payload = b_nd.finish()
    with Rapidbuf.open_reader(nd_payload) as r_nd:
        assert r_nd.get_string(0) == "before"
        assert r_nd.get_bytes(1) == b"abcdefgh"
        assert r_nd.get_bytes(2) == b"Z"
        assert r_nd.get_bytes(3) == b""
        assert r_nd.get_string(4) == "after"

    # Failed reader.reset() must release bytearray export locks immediately and clear stale state.
    r_reuse = Rapidbuf.open_reader(sample)
    bad_ba = bytearray(64)
    try:
        r_reuse.reset(bad_ba)
        raise AssertionError("expected kInvalidBuffer")
    except RapidbufError as err:
        assert err.status == ERapidbufStatus.kInvalidBuffer
        bad_ba.append(1)  # must not raise BufferError
    expect_status(lambda: r_reuse.get_int32(16, 0), ERapidbufStatus.kInvalidHandle)

    # Corrupted vtable slot offsets (< 4 overlapping soffset_t or > object_size) must raise kInvalidBuffer.
    corrupt_overlap = bytes([
        12, 0, 0, 0,
        6, 0,
        8, 0,
        2, 0,
        0, 0,
        8, 0, 0, 0,
        42, 0, 0, 0,
    ])
    r_overlap = Rapidbuf.open_reader(corrupt_overlap)
    expect_status(lambda: r_overlap.has(0), ERapidbufStatus.kInvalidBuffer)
    expect_status(lambda: r_overlap.get_int32(0), ERapidbufStatus.kInvalidBuffer)

    corrupt_past_obj = bytes([
        12, 0, 0, 0,
        6, 0,
        8, 0,
        6, 0,
        0, 0,
        8, 0, 0, 0,
        1, 2, 3, 4,
        5, 6, 7, 8,
    ])
    r_past = Rapidbuf.open_reader(corrupt_past_obj)
    expect_status(lambda: r_past.get_int32(0), ERapidbufStatus.kInvalidBuffer)

    expect_status(lambda: Rapidbuf.open_reader("not-bytes"), ERapidbufStatus.kInvalidBuffer)
    expect_status(lambda: Rapidbuf.open_reader(b""), ERapidbufStatus.kInvalidBuffer)

    r_err = Rapidbuf.open_reader(sample)
    arr_handle = r_err.get_array(11)
    obj_handle = r_err.get_object(20)
    expect_status(lambda: r_err.get_array_object(arr_handle, 3), ERapidbufStatus.kOutOfRange)
    expect_status(lambda: r_err.get_object(999), ERapidbufStatus.kFieldMissing)
    expect_status(lambda: r_err.get_string(999), ERapidbufStatus.kFieldMissing)
    expect_status(lambda: r_err.get_bytes(999), ERapidbufStatus.kFieldMissing)
    expect_status(lambda: r_err.get_uint32(32765), ERapidbufStatus.kOutOfRange)
    expect_status(lambda: r_err.get_int32(arr_handle, 0), ERapidbufStatus.kInvalidHandle)
    expect_status(lambda: r_err.array_size(obj_handle), ERapidbufStatus.kInvalidHandle)
    expect_status(lambda: r_err.array_size(0), ERapidbufStatus.kInvalidHandle)

    # 7. Malformed buffer truncation & XOR byte-flip fuzzing
    compact = build_interop_sample(False)
    for size in range(len(compact)):
        try:
            r_fuzz = Rapidbuf.open_reader(compact[:size])
            probe_reader(r_fuzz)
        except RapidbufError:
            pass

    mut = bytearray(compact)
    for i in range(len(compact)):
        orig = compact[i]
        for mask in (0x01, 0x7F, 0x80, 0xFF):
            mut[i] = orig ^ mask
            try:
                r_fuzz = Rapidbuf.open_reader(mut)
                probe_reader(r_fuzz)
            except RapidbufError:
                pass
        mut[i] = orig

    # 8. 'l' / 'L' buffer format fast-path parity & deep frame cache cleanup on reset()
    long_signed = array.array("l", [-10, 20, -30, 40])
    long_unsigned = array.array("L", [1, 2, 3, 4])
    if long_signed.itemsize == 8:
        assert rapidbuf._try_numeric_raw_bytes(long_signed, 8, rapidbuf._FMT_SIGNED_INT) is not None
        assert rapidbuf._try_numeric_raw_bytes(long_unsigned, 8, rapidbuf._FMT_UNSIGNED_INT) is not None
    elif long_signed.itemsize == 4:
        assert rapidbuf._try_numeric_raw_bytes(long_signed, 4, rapidbuf._FMT_SIGNED_INT) is not None
        assert rapidbuf._try_numeric_raw_bytes(long_unsigned, 4, rapidbuf._FMT_UNSIGNED_INT) is not None

    b_deep_reset = Rapidbuf.create_builder()
    b_deep_reset.begin_object(1)
    b_deep_reset.begin_array(1)
    for idx in range(100):
        b_deep_reset.add_int32(idx)
    b_deep_reset.end_array()
    b_deep_reset.end_object()
    _ = b_deep_reset.finish()
    assert all(len(f.array_values) == 0 and len(f.field_ids) == 0 for f in b_deep_reset._frames)
    b_deep_reset.reset()
    b_deep_reset.begin_object(1)
    b_deep_reset.set_int32(1, 10)
    expect_status(lambda: b_deep_reset.set_int32(1, 20), ERapidbufStatus.kInvalidArgument)
    b_deep_reset.reset()
    assert all(len(f.array_values) == 0 and len(f.field_ids) == 0 for f in b_deep_reset._frames)

    print("rapidbuf pure Python tests passed")


def main(argv: list[str]) -> int:
    if len(argv) == 3 and argv[1] == "write":
        Path(argv[2]).write_bytes(build_interop_sample(True))
        return 0
    if len(argv) == 3 and argv[1] == "check":
        check_interop_sample(Path(argv[2]).read_bytes(), True)
        return 0
    if len(argv) == 1:
        run_unit_tests()
        return 0
    sys.stderr.write("usage: test_python.py [write|check <path>]\n")
    return 2


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
