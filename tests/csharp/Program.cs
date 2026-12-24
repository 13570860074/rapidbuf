using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using RapidbufNet;

namespace RapidbufNet.Tests
{
    internal static class Program
    {
        private static int s_failures;

        private static void Check(bool condition, string message)
        {
            if (!condition)
            {
                Console.Error.WriteLine("check failed: " + message);
                ++s_failures;
            }
        }

        private static void ExpectStatus(Action action, ERapidbufStatus expected, string label)
        {
            try
            {
                action();
                Console.Error.WriteLine("expected RapidbufException(" + expected + ") for: " + label);
                ++s_failures;
            }
            catch (RapidbufException ex)
            {
                if (ex.StatusCode != expected)
                {
                    Console.Error.WriteLine("unexpected status for " + label + ": got " + ex.StatusCode + ", expected " + expected);
                    ++s_failures;
                }
            }
        }

        private static bool BytesEqual(byte[] a, byte[] b)
        {
            if (a == null || b == null) return a == b;
            if (a.Length != b.Length) return false;
            for (int i = 0; i < a.Length; ++i)
            {
                if (a[i] != b[i]) return false;
            }
            return true;
        }

        private static byte[] BuildInteropSample(bool sparse)
        {
            using (RapidbufBuilder builder = Rapidbuf.CreateBuilder())
            {
                builder.SetUint32(0, 17u);
                builder.SetBool(1, false);
                builder.SetInt32(2, -1234567);
                builder.SetUint32(3, 42u);
                builder.SetInt64(4, -8000000000L);
                builder.SetUint64(5, 15000000000ul);
                builder.SetFloat32(6, 1.25f);
                builder.SetFloat64(7, -123.5);
                builder.SetString(8, "a\0b");
                builder.SetString(9, string.Empty);
                builder.SetBytes(10, new byte[] { 0, 1, 2, 255 });

                builder.SetFloat64Array(11, new double[] { 1.5, -2.25, 1000.0 });
                builder.SetInt32Array(12, new int[] { -1, 0, 1 });
                builder.BeginArray(13).EndArray();
                builder.SetFloat64Array(14, new double[0]);
                builder.SetBoolArray(15, new bool[] { true, false, true });
                builder.SetInt64Array(16, new long[] { long.MinValue, 4L });
                builder.SetUint64Array(17, new ulong[] { 0ul, ulong.MaxValue });
                builder.SetFloat32Array(18, new float[] { -0.0f, 2.5f });

                builder.BeginObject(20);
                builder.SetString(100, "nested");
                builder.BeginArray(101);
                builder.BeginObject();
                builder.SetInt32(1, 777);
                builder.EndObject();
                builder.EndArray();
                builder.EndObject();

                builder.SetStringArray(30, new string[] { "first", "", "a\0b" });
                builder.SetBytesArray(31, new byte[][] { new byte[] { 0, 1, 2, 255 }, new byte[0] });
                builder.BeginArray(32);
                builder.BeginArray().AddInt32(1).AddInt32(2).EndArray();
                builder.BeginArray().AddInt32(3).EndArray();
                builder.EndArray();

                builder.SetInt32(41, 0);
                builder.SetUint32(42, 0u);
                builder.SetInt64(43, 0L);
                builder.SetUint64(44, 0ul);
                builder.SetFloat32(45, 0.0f);
                builder.SetFloat64(46, 0.0);
                if (sparse) builder.SetUint32(32764, 1234u);
                return builder.Finish();
            }
        }

        private static void CheckInteropSample(byte[] data, bool sparse)
        {
            using (RapidbufReader reader = Rapidbuf.OpenReader(data))
            {
                Check(reader.GetUint32(0) == 17u, "field 0");
                Check(!reader.GetBool(1), "field 1");
                Check(reader.Has(1), "field 1 explicit false present");
                Check(reader.GetInt32(2) == -1234567, "field 2");
                Check(reader.GetUint32(3) == 42u, "field 3");
                Check(reader.GetInt64(4) == -8000000000L, "field 4");
                Check(reader.GetUint64(5) == 15000000000ul, "field 5");
                Check(reader.GetFloat32(6) == 1.25f, "field 6");
                Check(reader.GetFloat64(7) == -123.5, "field 7");
                Check(reader.GetString(8) == "a\0b", "field 8");
                Check(reader.GetString(9) == string.Empty, "field 9");
                Check(reader.Has(9), "field 9 present");
                Check(BytesEqual(reader.GetBytes(10), new byte[] { 0, 1, 2, 255 }), "field 10");

                double[] f64 = reader.GetFloat64Array(11);
                Check(f64.Length == 3 && f64[0] == 1.5 && f64[1] == -2.25 && f64[2] == 1000.0, "field 11");
                int[] i32 = reader.GetInt32Array(12);
                Check(i32.Length == 3 && i32[0] == -1 && i32[1] == 0 && i32[2] == 1, "field 12");
                Check(reader.ArraySize(reader.GetArray(13)) == 0u, "field 13");
                Check(reader.GetFloat64Array(14).Length == 0, "field 14");
                bool[] bools = reader.GetBoolArray(15);
                Check(bools.Length == 3 && bools[0] && !bools[1] && bools[2], "field 15");
                long[] i64 = reader.GetInt64Array(16);
                Check(i64.Length == 2 && i64[0] == long.MinValue && i64[1] == 4L, "field 16");
                ulong[] u64 = reader.GetUint64Array(17);
                Check(u64.Length == 2 && u64[0] == 0ul && u64[1] == ulong.MaxValue, "field 17");
                float[] f32 = reader.GetFloat32Array(18);
                Check(f32.Length == 2 && f32[1] == 2.5f, "field 18");

                uint child = reader.GetObject(20);
                Check(reader.GetString(child, 100) == "nested", "nested string");
                uint objects = reader.GetArray(child, 101);
                uint item = reader.GetArrayObject(objects, 0);
                Check(reader.GetInt32(item, 1) == 777, "nested array object");

                string[] strs = reader.GetStringArray(30);
                Check(strs.Length == 3 && strs[0] == "first" && strs[1] == "" && strs[2] == "a\0b", "field 30");
                byte[][] blobs = reader.GetBytesArray(31);
                Check(blobs.Length == 2 && BytesEqual(blobs[0], new byte[] { 0, 1, 2, 255 }) && blobs[1].Length == 0, "field 31");

                uint nested = reader.GetArray(32);
                uint first = reader.GetArrayArray(nested, 0);
                uint second = reader.GetArrayArray(nested, 1);
                int[] r0 = reader.ReadInt32Array(first);
                int[] r1 = reader.ReadInt32Array(second);
                Check(r0.Length == 2 && r0[0] == 1 && r0[1] == 2, "2d array row 0");
                Check(r1.Length == 1 && r1[0] == 3, "2d array row 1");

                for (uint id = 41; id <= 46; ++id) Check(reader.Has(id), "explicit zero scalar present " + id);
                Check(reader.GetInt32(41) == 0, "default 41");
                Check(reader.GetUint32(42) == 0u, "default 42");
                Check(reader.GetInt64(43) == 0L, "default 43");
                Check(reader.GetUint64(44) == 0ul, "default 44");
                Check(reader.GetFloat32(45) == 0.0f, "default 45");
                Check(reader.GetFloat64(46) == 0.0, "default 46");
                Check(!reader.Has(999), "missing 999");
                if (sparse) Check(reader.GetUint32(32764) == 1234u, "sparse 32764");
            }
        }

        private static void TestRoundTripAndViews()
        {
            byte[] data = BuildInteropSample(true);
            CheckInteropSample(data, true);

            // Offset slice + zero-copy Span views
            byte[] padded = new byte[data.Length + 13];
            Buffer.BlockCopy(data, 0, padded, 7, data.Length);
            using (RapidbufReader reader = Rapidbuf.OpenReader(padded, 7, data.Length))
            {
                Check(reader.GetString(8) == "a\0b", "sliced string");
#if NETCOREAPP3_0_OR_GREATER || NETSTANDARD2_1
                ReadOnlySpan<double> f64Span = reader.GetFloat64View(11);
                Check(f64Span.Length == 3 && f64Span[1] == -2.25, "ReadOnlySpan<double> view");
                ReadOnlySpan<byte> bytesSpan = reader.GetBytesSpan(10);
                Check(bytesSpan.Length == 4 && bytesSpan[3] == 255, "ReadOnlySpan<byte> view");
                Check(reader.GetInt32View(999).Length == 0, "missing span view");
#endif
                Check(reader.GetInt32Array(999).Length == 0, "missing int32 array");
                Check(reader.GetStringArray(999).Length == 0, "missing string array");
                Check(reader.GetBytesArray(999).Length == 0, "missing bytes array");
            }

            // IntPtr unmanaged buffer open + reset
            IntPtr unmanaged = Marshal.AllocHGlobal(data.Length);
            try
            {
                Marshal.Copy(data, 0, unmanaged, data.Length);
                using (RapidbufReader reader = Rapidbuf.OpenReader(unmanaged, (uint)data.Length))
                {
                    Check(reader.GetUint32(3) == 42u, "IntPtr reader");
                    reader.Reset(data);
                    Check(reader.GetUint32(32764) == 1234u, "Reset to byte[]");
                }
            }
            finally
            {
                Marshal.FreeHGlobal(unmanaged);
            }
        }

        private static void TestExplicitZeroesAndValidation()
        {
            using (RapidbufBuilder builder = Rapidbuf.CreateBuilder())
            {
                builder.SetBool(1, false);
                builder.SetInt32(2, 0);
                builder.SetString(3, "中文UTF8-hello");
                builder.BeginArray(4).AddInt32(-42).AddInt32(0).AddInt32(256).EndArray();

                ArraySegment<byte> view = builder.FinishView();
                ExpectStatus(() => builder.FinishView(), ERapidbufStatus.kInvalidState, "double FinishView");
                ExpectStatus(() => builder.Finish(), ERapidbufStatus.kInvalidState, "Finish after FinishView");

                using (RapidbufReader reader = Rapidbuf.OpenReader(view))
                {
                    Check(reader.Has(1) && !reader.GetBool(1), "explicit bool false");
                    Check(reader.Has(2) && reader.GetInt32(2) == 0, "explicit int32 0");
                    Check(!reader.Has(99), "unwritten field 99");
                    Check(reader.GetString(3) == "中文UTF8-hello", "utf8 string");
                    int[] arr = reader.GetInt32Array(4);
                    Check(arr.Length == 3 && arr[0] == -42 && arr[2] == 256, "BeginArray + AddInt32");
                }

                builder.Reset();
                ExpectStatus(() => builder.BeginObject(), ERapidbufStatus.kInvalidArgument, "BeginObject without fieldId in object");
                ExpectStatus(() => builder.BeginArray(), ERapidbufStatus.kInvalidArgument, "BeginArray without fieldId in object");
                builder.SetUint32(0, 1u);
                ExpectStatus(() => builder.SetUint32(0, 2u), ERapidbufStatus.kInvalidArgument, "duplicate fieldId");
                ExpectStatus(() => builder.SetUint32(32765, 1u), ERapidbufStatus.kOutOfRange, "fieldId > 32764");
                builder.BeginArray(1);
                ExpectStatus(() => builder.BeginObject(0u), ERapidbufStatus.kInvalidArgument, "BeginObject with fieldId in array");
                ExpectStatus(() => builder.BeginObject(uint.MaxValue), ERapidbufStatus.kInvalidArgument, "BeginObject with uint.MaxValue in array");
                ExpectStatus(() => builder.BeginArray(0u), ERapidbufStatus.kInvalidArgument, "BeginArray with fieldId in array");
                ExpectStatus(() => builder.SetInt32Array(0u, new int[] { 1 }), ERapidbufStatus.kInvalidState, "SetInt32Array inside array");
                builder.AddInt32(1);
                ExpectStatus(() => builder.AddFloat64(1.0), ERapidbufStatus.kTypeMismatch, "mixed array type");
                ExpectStatus(() => builder.Finish(), ERapidbufStatus.kInvalidState, "unclosed array");
                builder.EndArray();
                ExpectStatus(() => builder.EndObject(), ERapidbufStatus.kInvalidState, "endObject on root");
            }

            using (RapidbufBuilder deep = Rapidbuf.CreateBuilder())
            {
                for (int i = 0; i < 63; ++i) deep.BeginObject(1);
                ExpectStatus(() => deep.BeginObject(1), ERapidbufStatus.kOutOfRange, "depth > 64");
            }

            using (RapidbufBuilder huge = Rapidbuf.CreateBuilder())
            {
                for (uint i = 0; i < 8192; ++i) huge.SetFloat64(i, 1.0);
                ExpectStatus(() => huge.Finish(), ERapidbufStatus.kOutOfRange, ">64 KiB inline table");
                ExpectStatus(() => huge.Finish(), ERapidbufStatus.kInvalidState, "second Finish after overflow");
                huge.Reset();
                huge.SetInt32(0, 7);
                using (RapidbufReader r = Rapidbuf.OpenReader(huge.Finish()))
                {
                    Check(r.GetInt32(0) == 7, "Reset after overflow recovery");
                }
            }

            // Failed Reset() must clear retained buffer state and reject stale handles.
            using (RapidbufReader reusable = Rapidbuf.OpenReader(BuildInteropSample(false)))
            {
                byte[] badHuge = new byte[4096];
                ExpectStatus(() => reusable.Reset(badHuge), ERapidbufStatus.kInvalidBuffer, "failed Reset");
                ExpectStatus(() => reusable.GetInt32(16u, 0u), ERapidbufStatus.kInvalidHandle, "stale handle after failed Reset");
            }

            // Corrupted vtable slot offsets (< 4 overlapping soffset_t or > objectSize) must throw kInvalidBuffer.
            byte[] corruptOverlap = new byte[]
            {
                12, 0, 0, 0,
                6, 0,
                8, 0,
                2, 0,
                0, 0,
                8, 0, 0, 0,
                42, 0, 0, 0,
            };
            using (RapidbufReader rOverlap = Rapidbuf.OpenReader(corruptOverlap))
            {
                ExpectStatus(() => rOverlap.Has(0u), ERapidbufStatus.kInvalidBuffer, "corrupt overlap Has");
                ExpectStatus(() => rOverlap.GetInt32(0u), ERapidbufStatus.kInvalidBuffer, "corrupt overlap GetInt32");
            }

            byte[] corruptPastObj = new byte[]
            {
                12, 0, 0, 0,
                6, 0,
                8, 0,
                6, 0,
                0, 0,
                8, 0, 0, 0,
                1, 2, 3, 4,
                5, 6, 7, 8,
            };
            using (RapidbufReader rPast = Rapidbuf.OpenReader(corruptPastObj))
            {
                ExpectStatus(() => rPast.GetInt32(0u), ERapidbufStatus.kInvalidBuffer, "corrupt past objectSize GetInt32");
            }

            // Vtable hash deduplication across >100 distinct schemas + duplicates (exercises bucket rehash).
            using (RapidbufBuilder het = Rapidbuf.CreateBuilder())
            {
                het.BeginArray(0);
                for (int i = 0; i < 200; ++i)
                {
                    uint f1 = (uint)(1 + (i % 13));
                    uint f2 = (uint)(20 + ((i / 13) % 11));
                    het.BeginObject().SetInt32(0, i).SetInt32(f1, i * 2).SetInt32(f2, i * 3).EndObject();
                }
                het.EndArray();
                using (RapidbufReader rHet = Rapidbuf.OpenReader(het.Finish()))
                {
                    uint arr = rHet.GetArray(0);
                    Check(rHet.ArraySize(arr) == 200u, "heterogeneous vtable count");
                    for (uint i = 0; i < 200u; ++i)
                    {
                        uint item = rHet.GetArrayObject(arr, i);
                        uint f1 = 1u + (i % 13u);
                        uint f2 = 20u + ((i / 13u) % 11u);
                        Check(rHet.GetInt32(item, 0u) == (int)i &&
                              rHet.GetInt32(item, f1) == (int)(i * 2u) &&
                              rHet.GetInt32(item, f2) == (int)(i * 3u),
                              "heterogeneous vtable item " + i);
                    }
                }
            }
        }

        private static void ProbeReader(RapidbufReader reader)
        {
            try { reader.GetBool(0); } catch (RapidbufException) { }
            try { reader.GetInt32(1); } catch (RapidbufException) { }
            try { reader.GetUint32(2); } catch (RapidbufException) { }
            try { reader.GetInt64(3); } catch (RapidbufException) { }
            try { reader.GetUint64(4); } catch (RapidbufException) { }
            try { reader.GetFloat32(5); } catch (RapidbufException) { }
            try { reader.GetFloat64(6); } catch (RapidbufException) { }
            try { reader.GetString(7); } catch (RapidbufException) { }
            try { reader.GetBytes(8); } catch (RapidbufException) { }
            try
            {
                uint obj = reader.GetObject(20);
                reader.GetString(obj, 100);
                reader.GetInt32(obj, 1);
            }
            catch (RapidbufException) { }
            try
            {
                uint arr = reader.GetArray(32);
                reader.ArraySize(arr);
                reader.ReadInt32Array(arr);
                reader.GetArrayString(arr, 0);
                reader.GetArrayBytes(arr, 0);
                uint child = reader.GetArrayObject(arr, 0);
                reader.GetInt32(child, 1);
            }
            catch (RapidbufException) { }
        }

        private static void TestMalformedInputSweep()
        {
            byte[] source = BuildInteropSample(false);
            for (int size = 0; size < source.Length; ++size)
            {
                try
                {
                    using (RapidbufReader reader = Rapidbuf.OpenReader(source, 0, size))
                    {
                        ProbeReader(reader);
                    }
                }
                catch (RapidbufException) { }
            }
            byte[] changed = new byte[source.Length];
            byte[] masks = new byte[] { 0x01, 0x7f, 0x80, 0xff };
            for (int i = 0; i < source.Length; ++i)
            {
                for (int m = 0; m < masks.Length; ++m)
                {
                    Buffer.BlockCopy(source, 0, changed, 0, source.Length);
                    changed[i] ^= masks[m];
                    try
                    {
                        using (RapidbufReader reader = Rapidbuf.OpenReader(changed))
                        {
                            ProbeReader(reader);
                        }
                    }
                    catch (RapidbufException) { }
                }
            }
        }

        private static int Main(string[] args)
        {
            if (args.Length == 2 && args[0] == "write")
            {
                File.WriteAllBytes(args[1], BuildInteropSample(true));
                return 0;
            }
            if (args.Length == 2 && args[0] == "check")
            {
                CheckInteropSample(File.ReadAllBytes(args[1]), true);
                return s_failures == 0 ? 0 : 1;
            }

            TestRoundTripAndViews();
            TestExplicitZeroesAndValidation();
            TestMalformedInputSweep();

            if (s_failures != 0)
            {
                Console.Error.WriteLine(s_failures + " checks failed");
                return 1;
            }
            Console.WriteLine("rapidbuf C# tests passed");
            return 0;
        }
    }
}
