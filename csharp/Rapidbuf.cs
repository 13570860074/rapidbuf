using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

namespace RapidbufNet
{
    /// <summary>Rapidbuf 状态码（与 C ABI / TypeScript ERapidbufStatus 保持一致）。</summary>
    public enum ERapidbufStatus
    {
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

    /// <summary>Rapidbuf 编解码异常。</summary>
    public sealed class RapidbufException : Exception
    {
        public RapidbufException(ERapidbufStatus status, string message)
            : base(message)
        {
            StatusCode = status;
        }

        public RapidbufException(int status)
            : base("Rapidbuf 调用失败，状态码: " + status)
        {
            StatusCode = (ERapidbufStatus)status;
        }

        public ERapidbufStatus StatusCode { get; }
        public int Status { get { return (int)StatusCode; } }
    }

    internal static class EmptyArray<T>
    {
        public static readonly T[] Value = new T[0];
    }

    internal static class RapidbufWire
    {
        public const uint NoField = uint.MaxValue;
        public const uint MaxFieldId = 32764u;
        public const int MaxDepth = 64;
        public const int MaxBufferSize = 0x7fffffff;
        public const uint ArrayHandleFlag = 0x80000000u;

        public static int WireSlot(uint fieldId)
        {
            return fieldId <= MaxFieldId ? (int)(4u + (fieldId << 1)) : 0;
        }

        [StructLayout(LayoutKind.Explicit)]
        internal struct FloatIntUnion
        {
            [FieldOffset(0)] public float FloatValue;
            [FieldOffset(0)] public int IntValue;
        }

        public static int SingleToInt32Bits(float value)
        {
#if NETCOREAPP3_0_OR_GREATER || NETSTANDARD2_1
            return BitConverter.SingleToInt32Bits(value);
#else
            FloatIntUnion u = default(FloatIntUnion);
            u.FloatValue = value;
            return u.IntValue;
#endif
        }

        public static float Int32BitsToSingle(int bits)
        {
#if NETCOREAPP3_0_OR_GREATER || NETSTANDARD2_1
            return BitConverter.Int32BitsToSingle(bits);
#else
            FloatIntUnion u = default(FloatIntUnion);
            u.IntValue = bits;
            return u.FloatValue;
#endif
        }
    }

    /// <summary>轻量原生 FlatBuffers 反向字节写入器（零 P/Invoke、零中间节点树）。</summary>
    internal sealed class FlatWireWriter
    {
        private const int InitialBufferCapacity = 1024;
        private const int MaxRetainedBufferCapacity = 4 * 1024 * 1024;
        private const int MaxByteArrayLength = 0x7fffffc7;
        private const int InitialVtableSlots = 64;
        private const int MaxRetainedVtableSlots = 512;
        private const int InitialVtableHistory = 16;
        private const int InitialVtableBuckets = 64;
        private const int MaxRetainedVtableBuckets = 1024;

        private byte[] m_bytes = new byte[InitialBufferCapacity];
        private int m_cap = InitialBufferCapacity;
        private int m_space = InitialBufferCapacity;
        private int m_minalign = 1;
        private int[] m_vtable = new int[InitialVtableSlots];
        private int m_vtableInUse;
        private int m_objectStart;
        private int[] m_vtables = new int[InitialVtableHistory];
        private uint[] m_vtableHashes = new uint[InitialVtableHistory];
        private int[] m_vtableBuckets = new int[InitialVtableBuckets];
        private int m_vtableCount;

        public bool IsOversized
        {
            get { return m_cap > MaxRetainedBufferCapacity || m_vtable.Length > MaxRetainedVtableSlots; }
        }

        public void Clear()
        {
            if (m_cap > MaxRetainedBufferCapacity)
            {
                m_bytes = new byte[InitialBufferCapacity];
                m_cap = InitialBufferCapacity;
            }
            if (m_vtable.Length > MaxRetainedVtableSlots)
            {
                m_vtable = new int[InitialVtableSlots];
            }
            if (m_vtables.Length > 256)
            {
                m_vtables = new int[InitialVtableHistory];
                m_vtableHashes = new uint[InitialVtableHistory];
            }
            if (m_vtableBuckets.Length > MaxRetainedVtableBuckets)
            {
                m_vtableBuckets = new int[InitialVtableBuckets];
            }
            else if (m_vtableCount > 0)
            {
                Array.Clear(m_vtableBuckets, 0, m_vtableBuckets.Length);
            }
            m_space = m_cap;
            m_minalign = 1;
            m_vtableInUse = 0;
            m_objectStart = 0;
            m_vtableCount = 0;
        }

        private void Grow(long minSpace)
        {
            long newCap = m_cap;
            int used = m_cap - m_space;
            long neededCap = (long)used + minSpace;
            if (neededCap > MaxByteArrayLength)
            {
                throw new RapidbufException(ERapidbufStatus.kOutOfRange, "序列化结果超出缓冲区上限");
            }
            while (newCap - used < minSpace)
            {
                if (newCap >= 0x40000000L)
                {
                    newCap = MaxByteArrayLength;
                    break;
                }
                newCap <<= 1;
            }
            int allocCap = (int)newCap;
            byte[] next = new byte[allocCap];
            int newSpace = allocCap - used;
            if (used > 0)
            {
                Buffer.BlockCopy(m_bytes, m_space, next, newSpace, used);
            }
            m_bytes = next;
            m_cap = allocCap;
            m_space = newSpace;
        }

        public void Prep(int size, long additionalBytes)
        {
            if (size > m_minalign)
            {
                m_minalign = size;
            }
            long used = (long)(m_cap - m_space) + additionalBytes;
            int alignSize = (int)((~used + 1L) & (size - 1));
            long needed = (long)alignSize + size + additionalBytes;
            if (m_space < needed)
            {
                Grow(needed);
            }
            int sp = m_space;
            byte[] b = m_bytes;
            for (int i = 0; i < alignSize; ++i)
            {
                b[--sp] = 0;
            }
            m_space = sp;
        }

        public void WriteInt8(byte value)
        {
            int sp = m_space - 1;
            m_space = sp;
            m_bytes[sp] = value;
        }

        public void WriteUint16(int value)
        {
            int sp = m_space - 2;
            m_space = sp;
            byte[] b = m_bytes;
            b[sp] = (byte)(value & 0xff);
            b[sp + 1] = (byte)((value >> 8) & 0xff);
        }

        public void WriteInt32(int value)
        {
            int sp = m_space - 4;
            m_space = sp;
            byte[] b = m_bytes;
            uint v = unchecked((uint)value);
            b[sp] = (byte)(v & 0xffu);
            b[sp + 1] = (byte)((v >> 8) & 0xffu);
            b[sp + 2] = (byte)((v >> 16) & 0xffu);
            b[sp + 3] = (byte)((v >> 24) & 0xffu);
        }

        public void WriteFloat32(float value)
        {
            WriteInt32(RapidbufWire.SingleToInt32Bits(value));
        }

        public void WriteInt64(long value)
        {
            int sp = m_space - 8;
            m_space = sp;
            byte[] b = m_bytes;
            ulong v = unchecked((ulong)value);
            b[sp] = (byte)(v & 0xfful);
            b[sp + 1] = (byte)((v >> 8) & 0xfful);
            b[sp + 2] = (byte)((v >> 16) & 0xfful);
            b[sp + 3] = (byte)((v >> 24) & 0xfful);
            b[sp + 4] = (byte)((v >> 32) & 0xfful);
            b[sp + 5] = (byte)((v >> 40) & 0xfful);
            b[sp + 6] = (byte)((v >> 48) & 0xfful);
            b[sp + 7] = (byte)((v >> 56) & 0xfful);
        }

        public void WriteUint64(ulong value)
        {
            WriteInt64(unchecked((long)value));
        }

        public void WriteFloat64(double value)
        {
            WriteInt64(BitConverter.DoubleToInt64Bits(value));
        }

        public void AddInt8(byte value)
        {
            Prep(1, 0);
            WriteInt8(value);
        }

        public void AddInt32(int value)
        {
            Prep(4, 0);
            WriteInt32(value);
        }

        public void AddFloat32(float value)
        {
            Prep(4, 0);
            WriteFloat32(value);
        }

        public void AddFloat64(double value)
        {
            Prep(8, 0);
            WriteFloat64(value);
        }

        public void AddInt64(long value)
        {
            Prep(8, 0);
            WriteInt64(value);
        }

        public void AddUint64(ulong value)
        {
            Prep(8, 0);
            WriteUint64(value);
        }

        public void AddOffset(int off)
        {
            Prep(4, 0);
            WriteInt32(m_cap - m_space - off + 4);
        }

        public int CreateString(string value)
        {
            if (string.IsNullOrEmpty(value))
            {
                Prep(4, 1);
                WriteInt8(0);
                WriteInt32(0);
                return m_cap - m_space;
            }
            int len = value.Length;
            bool isAscii = true;
            for (int i = 0; i < len; ++i)
            {
                if (value[i] >= 0x80)
                {
                    isAscii = false;
                    break;
                }
            }
            if (isAscii)
            {
                Prep(4, (long)len + 1);
                int sp = m_space - (len + 1);
                m_space = sp;
                byte[] b = m_bytes;
                for (int i = 0; i < len; ++i)
                {
                    b[sp + i] = (byte)value[i];
                }
                b[sp + len] = 0;
                WriteInt32(len);
                return m_cap - m_space;
            }
            int byteLen = Encoding.UTF8.GetByteCount(value);
            Prep(4, (long)byteLen + 1);
            int utf8Sp = m_space - (byteLen + 1);
            m_space = utf8Sp;
            Encoding.UTF8.GetBytes(value, 0, len, m_bytes, utf8Sp);
            m_bytes[utf8Sp + byteLen] = 0;
            WriteInt32(byteLen);
            return m_cap - m_space;
        }

        public int CreateByteVector(byte[] src, int offset, int count)
        {
            Prep(4, count);
            if (count > 0)
            {
                int sp = m_space - count;
                m_space = sp;
                Buffer.BlockCopy(src, offset, m_bytes, sp, count);
            }
            WriteInt32(count);
            return m_cap - m_space;
        }

#if NETCOREAPP3_0_OR_GREATER || NETSTANDARD2_1
        public int CreateByteVector(ReadOnlySpan<byte> src)
        {
            int count = src.Length;
            Prep(4, count);
            if (count > 0)
            {
                int sp = m_space - count;
                m_space = sp;
                src.CopyTo(new Span<byte>(m_bytes, sp, count));
            }
            WriteInt32(count);
            return m_cap - m_space;
        }

        public int CreateSpanVector<T>(ReadOnlySpan<T> src, int elemSize) where T : struct
        {
            int count = src.Length;
            long byteLen = (long)count * elemSize;
            StartVector(elemSize, count, elemSize);
            if (count > 0)
            {
                int sp = m_space - (int)byteLen;
                m_space = sp;
                MemoryMarshal.AsBytes(src).CopyTo(new Span<byte>(m_bytes, sp, (int)byteLen));
            }
            return EndVector(count);
        }
#endif

        public int CreatePrimitiveVector(Array src, int count, int elemSize)
        {
            long byteLen = (long)count * elemSize;
            StartVector(elemSize, count, elemSize);
            if (byteLen > 0)
            {
                int sp = m_space - (int)byteLen;
                m_space = sp;
                Buffer.BlockCopy(src, 0, m_bytes, sp, (int)byteLen);
            }
            return EndVector(count);
        }

        public void StartVector(int elemSize, int numElems, int alignment)
        {
            int align = alignment > 4 ? alignment : 4;
            Prep(align, (long)elemSize * numElems);
        }

        public int EndVector(int numElems)
        {
            WriteInt32(numElems);
            return m_cap - m_space;
        }

        public void StartObject(int numFields)
        {
            if (numFields > m_vtable.Length)
            {
                int nextLen = m_vtable.Length;
                while (nextLen < numFields)
                {
                    nextLen <<= 1;
                }
                m_vtable = new int[nextLen];
            }
            Array.Clear(m_vtable, 0, numFields);
            m_vtableInUse = numFields;
            m_objectStart = m_cap - m_space;
        }

        public void Slot(int voffset)
        {
            m_vtable[voffset] = m_cap - m_space;
        }

        public int EndObject()
        {
            AddInt32(0);
            int vtableLoc = m_cap - m_space;
            int[] vt = m_vtable;
            int i = m_vtableInUse - 1;
            while (i >= 0 && vt[i] == 0)
            {
                --i;
            }
            int trimmedSize = i + 1;
            int vtableBytes = (trimmedSize + 2) << 1;
            int objectSize = vtableLoc - m_objectStart;
            if (objectSize > 0xffff || vtableBytes > 0xffff)
            {
                throw new RapidbufException(ERapidbufStatus.kOutOfRange, "对象表内联大小超出 64 KiB 上限");
            }
            Prep(2, vtableBytes - 2);
            for (; i >= 0; --i)
            {
                int fieldOff = vt[i];
                int relOff = fieldOff != 0 ? vtableLoc - fieldOff : 0;
                if (relOff > 0xffff)
                {
                    throw new RapidbufException(ERapidbufStatus.kOutOfRange, "对象字段偏移超出 64 KiB 上限");
                }
                WriteUint16(relOff);
            }
            WriteUint16(objectSize);
            WriteUint16(vtableBytes);

            byte[] b = m_bytes;
            int cap = m_cap;
            int vt1 = m_space;
            uint hash = 2166136261u;
            for (int j = 0; j < vtableBytes; ++j)
            {
                hash = unchecked((hash ^ b[vt1 + j]) * 16777619u);
            }

            int existing = 0;
            int vtableCount = m_vtableCount;
            int[] vtables = m_vtables;
            int[] buckets = m_vtableBuckets;
            int mask = buckets.Length - 1;
            int slot = (int)(hash & (uint)mask);
            if (vtableCount > 0)
            {
                uint[] hashes = m_vtableHashes;
                for (; ; )
                {
                    int entry = buckets[slot];
                    if (entry == 0) break;
                    int k = entry - 1;
                    if (hashes[k] == hash)
                    {
                        int vt2 = cap - vtables[k];
                        int len2 = b[vt2] | (b[vt2 + 1] << 8);
                        if (len2 == vtableBytes)
                        {
                            bool same = true;
                            for (int j = 2; j < vtableBytes; j += 2)
                            {
                                if (b[vt1 + j] != b[vt2 + j] || b[vt1 + j + 1] != b[vt2 + j + 1])
                                {
                                    same = false;
                                    break;
                                }
                            }
                            if (same)
                            {
                                existing = vtables[k];
                                break;
                            }
                        }
                    }
                    slot = (slot + 1) & mask;
                }
            }

            int tablePos = cap - vtableLoc;
            int soffset;
            if (existing != 0)
            {
                m_space = tablePos;
                soffset = existing - vtableLoc;
            }
            else
            {
                int newVtableOff = cap - m_space;
                if (vtableCount == vtables.Length)
                {
                    int[] nextVtables = new int[vtables.Length << 1];
                    uint[] nextHashes = new uint[vtables.Length << 1];
                    Array.Copy(vtables, nextVtables, vtableCount);
                    Array.Copy(m_vtableHashes, nextHashes, vtableCount);
                    vtables = nextVtables;
                    m_vtables = vtables;
                    m_vtableHashes = nextHashes;
                }
                vtables[vtableCount] = newVtableOff;
                m_vtableHashes[vtableCount] = hash;
                int nextCount = vtableCount + 1;
                m_vtableCount = nextCount;
                if ((nextCount << 1) > buckets.Length)
                {
                    int[] nextBuckets = new int[buckets.Length << 1];
                    int nextMask = nextBuckets.Length - 1;
                    uint[] hashes = m_vtableHashes;
                    for (int k = 0; k < nextCount; ++k)
                    {
                        int s = (int)(hashes[k] & (uint)nextMask);
                        while (nextBuckets[s] != 0) s = (s + 1) & nextMask;
                        nextBuckets[s] = k + 1;
                    }
                    m_vtableBuckets = nextBuckets;
                }
                else
                {
                    buckets[slot] = nextCount;
                }
                soffset = newVtableOff - vtableLoc;
            }
            uint su = unchecked((uint)soffset);
            b[tablePos] = (byte)(su & 0xffu);
            b[tablePos + 1] = (byte)((su >> 8) & 0xffu);
            b[tablePos + 2] = (byte)((su >> 16) & 0xffu);
            b[tablePos + 3] = (byte)((su >> 24) & 0xffu);
            return vtableLoc;
        }

        public ArraySegment<byte> Finish(int rootTable)
        {
            Prep(m_minalign, 4);
            AddOffset(rootTable);
            int size = m_cap - m_space;
            if (size <= 0 || size > RapidbufWire.MaxBufferSize)
            {
                throw new RapidbufException(ERapidbufStatus.kOutOfRange, "序列化结果超出缓冲区上限");
            }
            return new ArraySegment<byte>(m_bytes, m_space, size);
        }
    }

    /// <summary>
    /// 栈式流式 Rapidbuf 构建器（与 C++ rapidbuf::Builder / TS RapidbufBuilder 同构）：
    /// 根对象在创建/Reset 时自动打开，字符串、字节与批量标量数组当场写入反向 FlatBuffers 字节流。
    /// </summary>
    public class RapidbufBuilder : IDisposable
    {
        private enum BuildType : byte
        {
            kBool = 1,
            kInt32 = 2,
            kUint32 = 3,
            kInt64 = 4,
            kUint64 = 5,
            kFloat32 = 6,
            kFloat64 = 7,
            kString = 8,
            kBytes = 9,
            kObject = 10,
            kArray = 11,
        }

        private enum FrameKind : byte
        {
            kObject = 0,
            kArray = 1,
        }

        [StructLayout(LayoutKind.Explicit)]
        private struct PendingValue
        {
            [FieldOffset(0)] public byte BoolValue;
            [FieldOffset(0)] public int Int32Value;
            [FieldOffset(0)] public uint Uint32Value;
            [FieldOffset(0)] public long Int64Value;
            [FieldOffset(0)] public ulong Uint64Value;
            [FieldOffset(0)] public float Float32Value;
            [FieldOffset(0)] public double Float64Value;
            [FieldOffset(0)] public int Offset;
        }

        private struct PendingField
        {
            public uint FieldId;
            public BuildType Type;
            public PendingValue Value;
        }

        private struct BuildFrame
        {
            public FrameKind Kind;
            public uint ParentField;
            public int First;
            public int Count;
            public uint MaxFieldId;
            public BuildType ElementType;
            public ulong LowMask0;
            public ulong LowMask1;
            public ulong LowMask2;
            public ulong LowMask3;

            public void Init(FrameKind kind, uint parentField, int first)
            {
                Kind = kind;
                ParentField = parentField;
                First = first;
                Count = 0;
                MaxFieldId = 0;
                ElementType = 0;
                LowMask0 = 0;
                LowMask1 = 0;
                LowMask2 = 0;
                LowMask3 = 0;
            }
        }

        private const int MaxRetainedPendingCount = 8192;
        [ThreadStatic] private static RapidbufBuilder s_pooled;

        private readonly FlatWireWriter m_writer = new FlatWireWriter();
        private readonly BuildFrame[] m_frames = new BuildFrame[RapidbufWire.MaxDepth];
        private PendingField[] m_fields = new PendingField[64];
        private int m_fieldCount;
        private PendingValue[] m_elements = new PendingValue[64];
        private int m_elementCount;
        private int[] m_tempOffsets = new int[32];
        private int m_depth;
        private bool m_finished;
        private bool m_failed;
        private bool m_disposed;

        /// <summary>受保护构造；通过 Create() 工厂或业务子类创建。</summary>
        protected RapidbufBuilder()
        {
            m_frames[0].Init(FrameKind.kObject, RapidbufWire.NoField, 0);
            m_depth = 1;
        }

        /// <summary>创建栈式构建器（同线程自动复用池化缓冲），创建时自动打开根对象。</summary>
        public static RapidbufBuilder Create()
        {
            RapidbufBuilder builder = s_pooled;
            if (builder != null)
            {
                s_pooled = null;
                builder.m_disposed = false;
                builder.Reset();
                return builder;
            }
            return new RapidbufBuilder();
        }

        /// <summary>重置构建器以便复用，清空内部状态并重新打开根对象。</summary>
        public RapidbufBuilder Reset()
        {
            EnsureNotDisposed();
            m_writer.Clear();
            m_fieldCount = 0;
            m_elementCount = 0;
            if (m_fields.Length > MaxRetainedPendingCount) m_fields = new PendingField[64];
            if (m_elements.Length > 65536) m_elements = new PendingValue[64];
            if (m_tempOffsets.Length > 4096) m_tempOffsets = new int[32];
            m_frames[0].Init(FrameKind.kObject, RapidbufWire.NoField, 0);
            m_depth = 1;
            m_finished = false;
            m_failed = false;
            return this;
        }

        /* ---- 嵌套容器（对象内传 fieldId，数组内调用无参重载） ---- */

        /// <summary>在当前对象内打开子对象字段。</summary>
        public RapidbufBuilder BeginObject(uint fieldId)
        {
            PushContainer(FrameKind.kObject, fieldId, true);
            return this;
        }

        /// <summary>在当前数组内追加子对象元素。</summary>
        public RapidbufBuilder BeginObject()
        {
            PushContainer(FrameKind.kObject, RapidbufWire.NoField, false);
            return this;
        }

        public RapidbufBuilder EndObject()
        {
            EnsureActive();
            if (m_depth <= 1)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidState, "当前没有可关闭的子对象");
            }
            BuildFrame frame = m_frames[m_depth - 1];
            if (frame.Kind != FrameKind.kObject)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidState, "当前栈顶不是对象容器");
            }
            int offset;
            try
            {
                offset = EncodeObjectFrame(ref frame);
            }
            catch
            {
                m_failed = true;
                throw;
            }
            m_fieldCount = frame.First;
            --m_depth;
            AttachChild(frame.ParentField, BuildType.kObject, offset);
            return this;
        }

        /// <summary>在当前对象内打开子数组字段。</summary>
        public RapidbufBuilder BeginArray(uint fieldId)
        {
            PushContainer(FrameKind.kArray, fieldId, true);
            return this;
        }

        /// <summary>在当前数组内追加子数组元素。</summary>
        public RapidbufBuilder BeginArray()
        {
            PushContainer(FrameKind.kArray, RapidbufWire.NoField, false);
            return this;
        }

        public RapidbufBuilder EndArray()
        {
            EnsureActive();
            if (m_depth <= 1)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidState, "当前没有可关闭的数组");
            }
            BuildFrame frame = m_frames[m_depth - 1];
            if (frame.Kind != FrameKind.kArray)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidState, "当前栈顶不是数组容器");
            }
            int offset;
            try
            {
                offset = EncodeArrayFrame(ref frame);
            }
            catch
            {
                m_failed = true;
                throw;
            }
            m_elementCount = frame.First;
            --m_depth;
            AttachChild(frame.ParentField, BuildType.kArray, offset);
            return this;
        }

        /* ---- 对象标量、字符串与字节字段 ---- */

        public RapidbufBuilder SetBool(uint fieldId, bool value)
        {
            PendingValue v = default(PendingValue);
            v.BoolValue = value ? (byte)1 : (byte)0;
            SetObjectField(fieldId, BuildType.kBool, v);
            return this;
        }

        public RapidbufBuilder SetInt32(uint fieldId, int value)
        {
            PendingValue v = default(PendingValue);
            v.Int32Value = value;
            SetObjectField(fieldId, BuildType.kInt32, v);
            return this;
        }

        public RapidbufBuilder SetUint32(uint fieldId, uint value)
        {
            PendingValue v = default(PendingValue);
            v.Uint32Value = value;
            SetObjectField(fieldId, BuildType.kUint32, v);
            return this;
        }

        public RapidbufBuilder SetInt64(uint fieldId, long value)
        {
            PendingValue v = default(PendingValue);
            v.Int64Value = value;
            SetObjectField(fieldId, BuildType.kInt64, v);
            return this;
        }

        public RapidbufBuilder SetUint64(uint fieldId, ulong value)
        {
            PendingValue v = default(PendingValue);
            v.Uint64Value = value;
            SetObjectField(fieldId, BuildType.kUint64, v);
            return this;
        }

        public RapidbufBuilder SetFloat32(uint fieldId, float value)
        {
            PendingValue v = default(PendingValue);
            v.Float32Value = value;
            SetObjectField(fieldId, BuildType.kFloat32, v);
            return this;
        }

        public RapidbufBuilder SetFloat64(uint fieldId, double value)
        {
            PendingValue v = default(PendingValue);
            v.Float64Value = value;
            SetObjectField(fieldId, BuildType.kFloat64, v);
            return this;
        }

        public RapidbufBuilder SetString(uint fieldId, string value)
        {
            CheckObjectField(fieldId);
            PendingValue v = default(PendingValue);
            try
            {
                v.Offset = m_writer.CreateString(value);
            }
            catch
            {
                m_failed = true;
                throw;
            }
            AppendField(fieldId, BuildType.kString, v);
            return this;
        }

        public RapidbufBuilder SetBytes(uint fieldId, byte[] value)
        {
            CheckObjectField(fieldId);
            PendingValue v = default(PendingValue);
            try
            {
                v.Offset = value == null || value.Length == 0
                    ? m_writer.CreateByteVector(EmptyArray<byte>.Value, 0, 0)
                    : m_writer.CreateByteVector(value, 0, value.Length);
            }
            catch
            {
                m_failed = true;
                throw;
            }
            AppendField(fieldId, BuildType.kBytes, v);
            return this;
        }

        public RapidbufBuilder SetBytes(uint fieldId, byte[] value, int offset, int count)
        {
            ValidateSlice(value, offset, count);
            CheckObjectField(fieldId);
            PendingValue v = default(PendingValue);
            try
            {
                v.Offset = count == 0
                    ? m_writer.CreateByteVector(EmptyArray<byte>.Value, 0, 0)
                    : m_writer.CreateByteVector(value, offset, count);
            }
            catch
            {
                m_failed = true;
                throw;
            }
            AppendField(fieldId, BuildType.kBytes, v);
            return this;
        }

#if NETCOREAPP3_0_OR_GREATER || NETSTANDARD2_1
        public RapidbufBuilder SetBytes(uint fieldId, ReadOnlySpan<byte> value)
        {
            CheckObjectField(fieldId);
            PendingValue v = default(PendingValue);
            try
            {
                v.Offset = m_writer.CreateByteVector(value);
            }
            catch
            {
                m_failed = true;
                throw;
            }
            AppendField(fieldId, BuildType.kBytes, v);
            return this;
        }
#endif

        /* ---- 对象批量数组字段 ---- */

        public RapidbufBuilder SetBoolArray(uint fieldId, bool[] values)
        {
            CheckObjectField(fieldId);
            int count = values == null ? 0 : values.Length;
            int offset;
            try
            {
                m_writer.StartVector(1, count, 1);
                for (int i = count - 1; i >= 0; --i)
                {
                    m_writer.WriteInt8(values[i] ? (byte)1 : (byte)0);
                }
                offset = m_writer.EndVector(count);
            }
            catch
            {
                m_failed = true;
                throw;
            }
            return CommitObjectArray(fieldId, offset);
        }

        private RapidbufBuilder SetPrimitiveArray(uint fieldId, Array values, int count, int elemSize)
        {
            CheckObjectField(fieldId);
            int offset;
            try
            {
                offset = m_writer.CreatePrimitiveVector(values, count, elemSize);
            }
            catch
            {
                m_failed = true;
                throw;
            }
            return CommitObjectArray(fieldId, offset);
        }

        public RapidbufBuilder SetInt32Array(uint fieldId, int[] values)
        {
            return SetPrimitiveArray(fieldId, values, values == null ? 0 : values.Length, 4);
        }

        public RapidbufBuilder SetUint32Array(uint fieldId, uint[] values)
        {
            return SetPrimitiveArray(fieldId, values, values == null ? 0 : values.Length, 4);
        }

        public RapidbufBuilder SetInt64Array(uint fieldId, long[] values)
        {
            return SetPrimitiveArray(fieldId, values, values == null ? 0 : values.Length, 8);
        }

        public RapidbufBuilder SetUint64Array(uint fieldId, ulong[] values)
        {
            return SetPrimitiveArray(fieldId, values, values == null ? 0 : values.Length, 8);
        }

        public RapidbufBuilder SetFloat32Array(uint fieldId, float[] values)
        {
            return SetPrimitiveArray(fieldId, values, values == null ? 0 : values.Length, 4);
        }

        public RapidbufBuilder SetFloat64Array(uint fieldId, double[] values)
        {
            return SetPrimitiveArray(fieldId, values, values == null ? 0 : values.Length, 8);
        }

#if NETCOREAPP3_0_OR_GREATER || NETSTANDARD2_1
        public RapidbufBuilder SetInt32Array(uint fieldId, ReadOnlySpan<int> values)
        {
            return SetSpanArray(fieldId, values, 4);
        }

        public RapidbufBuilder SetUint32Array(uint fieldId, ReadOnlySpan<uint> values)
        {
            return SetSpanArray(fieldId, values, 4);
        }

        public RapidbufBuilder SetInt64Array(uint fieldId, ReadOnlySpan<long> values)
        {
            return SetSpanArray(fieldId, values, 8);
        }

        public RapidbufBuilder SetUint64Array(uint fieldId, ReadOnlySpan<ulong> values)
        {
            return SetSpanArray(fieldId, values, 8);
        }

        public RapidbufBuilder SetFloat32Array(uint fieldId, ReadOnlySpan<float> values)
        {
            return SetSpanArray(fieldId, values, 4);
        }

        public RapidbufBuilder SetFloat64Array(uint fieldId, ReadOnlySpan<double> values)
        {
            return SetSpanArray(fieldId, values, 8);
        }

        private RapidbufBuilder SetSpanArray<T>(uint fieldId, ReadOnlySpan<T> values, int elemSize) where T : struct
        {
            CheckObjectField(fieldId);
            int offset;
            try
            {
                offset = m_writer.CreateSpanVector(values, elemSize);
            }
            catch
            {
                m_failed = true;
                throw;
            }
            return CommitObjectArray(fieldId, offset);
        }
#endif

        public RapidbufBuilder SetStringArray(uint fieldId, string[] values)
        {
            CheckObjectField(fieldId);
            int count = values == null ? 0 : values.Length;
            if (count > m_tempOffsets.Length)
            {
                m_tempOffsets = new int[count];
            }
            int[] offsets = m_tempOffsets;
            int vecOffset;
            try
            {
                for (int i = 0; i < count; ++i)
                {
                    offsets[i] = m_writer.CreateString(values[i]);
                }
                m_writer.StartVector(4, count, 4);
                for (int i = count - 1; i >= 0; --i)
                {
                    m_writer.AddOffset(offsets[i]);
                }
                vecOffset = m_writer.EndVector(count);
            }
            catch
            {
                m_failed = true;
                throw;
            }
            return CommitObjectArray(fieldId, vecOffset);
        }

        public RapidbufBuilder SetBytesArray(uint fieldId, byte[][] values)
        {
            CheckObjectField(fieldId);
            int count = values == null ? 0 : values.Length;
            if (count > m_tempOffsets.Length)
            {
                m_tempOffsets = new int[count];
            }
            int[] offsets = m_tempOffsets;
            int vecOffset;
            try
            {
                for (int i = 0; i < count; ++i)
                {
                    byte[] item = values[i];
                    offsets[i] = item == null || item.Length == 0
                        ? m_writer.CreateByteVector(EmptyArray<byte>.Value, 0, 0)
                        : m_writer.CreateByteVector(item, 0, item.Length);
                }
                m_writer.StartVector(4, count, 4);
                for (int i = count - 1; i >= 0; --i)
                {
                    m_writer.AddOffset(offsets[i]);
                }
                vecOffset = m_writer.EndVector(count);
            }
            catch
            {
                m_failed = true;
                throw;
            }
            return CommitObjectArray(fieldId, vecOffset);
        }

        /* ---- 当前数组元素追加 ---- */

        public RapidbufBuilder AddBool(bool value)
        {
            EnsureArrayType(BuildType.kBool);
            PendingValue v = default(PendingValue);
            v.BoolValue = value ? (byte)1 : (byte)0;
            AppendElement(v);
            return this;
        }

        public RapidbufBuilder AddInt32(int value)
        {
            EnsureArrayType(BuildType.kInt32);
            PendingValue v = default(PendingValue);
            v.Int32Value = value;
            AppendElement(v);
            return this;
        }

        public RapidbufBuilder AddUint32(uint value)
        {
            EnsureArrayType(BuildType.kUint32);
            PendingValue v = default(PendingValue);
            v.Uint32Value = value;
            AppendElement(v);
            return this;
        }

        public RapidbufBuilder AddInt64(long value)
        {
            EnsureArrayType(BuildType.kInt64);
            PendingValue v = default(PendingValue);
            v.Int64Value = value;
            AppendElement(v);
            return this;
        }

        public RapidbufBuilder AddUint64(ulong value)
        {
            EnsureArrayType(BuildType.kUint64);
            PendingValue v = default(PendingValue);
            v.Uint64Value = value;
            AppendElement(v);
            return this;
        }

        public RapidbufBuilder AddFloat32(float value)
        {
            EnsureArrayType(BuildType.kFloat32);
            PendingValue v = default(PendingValue);
            v.Float32Value = value;
            AppendElement(v);
            return this;
        }

        public RapidbufBuilder AddFloat64(double value)
        {
            EnsureArrayType(BuildType.kFloat64);
            PendingValue v = default(PendingValue);
            v.Float64Value = value;
            AppendElement(v);
            return this;
        }

        public RapidbufBuilder AddString(string value)
        {
            EnsureArrayType(BuildType.kString);
            PendingValue v = default(PendingValue);
            try
            {
                v.Offset = m_writer.CreateString(value);
            }
            catch
            {
                m_failed = true;
                throw;
            }
            AppendElement(v);
            return this;
        }

        public RapidbufBuilder AddBytes(byte[] value)
        {
            EnsureArrayType(BuildType.kBytes);
            PendingValue v = default(PendingValue);
            try
            {
                v.Offset = value == null || value.Length == 0
                    ? m_writer.CreateByteVector(EmptyArray<byte>.Value, 0, 0)
                    : m_writer.CreateByteVector(value, 0, value.Length);
            }
            catch
            {
                m_failed = true;
                throw;
            }
            AppendElement(v);
            return this;
        }

        public RapidbufBuilder AddBytes(byte[] value, int offset, int count)
        {
            ValidateSlice(value, offset, count);
            EnsureArrayType(BuildType.kBytes);
            PendingValue v = default(PendingValue);
            try
            {
                v.Offset = count == 0
                    ? m_writer.CreateByteVector(EmptyArray<byte>.Value, 0, 0)
                    : m_writer.CreateByteVector(value, offset, count);
            }
            catch
            {
                m_failed = true;
                throw;
            }
            AppendElement(v);
            return this;
        }

#if NETCOREAPP3_0_OR_GREATER || NETSTANDARD2_1
        public RapidbufBuilder AddBytes(ReadOnlySpan<byte> value)
        {
            EnsureArrayType(BuildType.kBytes);
            PendingValue v = default(PendingValue);
            try
            {
                v.Offset = m_writer.CreateByteVector(value);
            }
            catch
            {
                m_failed = true;
                throw;
            }
            AppendElement(v);
            return this;
        }
#endif

        /* ---- 完成序列化 ---- */

        /// <summary>零拷贝完成序列化，返回借用内部缓冲区的只读视图（在下次 Reset() / Dispose() 前有效）。</summary>
        public ArraySegment<byte> FinishView()
        {
            EnsureActive();
            if (m_depth != 1)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidState, "builder 已完成或仍有未关闭的嵌套容器");
            }
            ArraySegment<byte> view;
            try
            {
                int rootOffset = EncodeObjectFrame(ref m_frames[0]);
                view = m_writer.Finish(rootOffset);
            }
            catch
            {
                m_failed = true;
                throw;
            }
            m_fieldCount = 0;
            m_finished = true;
            return view;
        }

#if NETCOREAPP3_0_OR_GREATER || NETSTANDARD2_1
        /// <summary>零拷贝完成序列化，返回只读 Span 视图（在下次 Reset() / Dispose() 前有效）。</summary>
        public ReadOnlySpan<byte> FinishSpan()
        {
            ArraySegment<byte> view = FinishView();
            return new ReadOnlySpan<byte>(view.Array, view.Offset, view.Count);
        }
#endif

        /// <summary>完成序列化，返回一份独立拥有的字节数组。</summary>
        public byte[] Finish()
        {
            ArraySegment<byte> view = FinishView();
            byte[] result = new byte[view.Count];
            Buffer.BlockCopy(view.Array, view.Offset, result, 0, view.Count);
            return result;
        }

        public void Dispose()
        {
            if (m_disposed) return;
            m_disposed = true;
            if (GetType() == typeof(RapidbufBuilder) && s_pooled == null && !m_writer.IsOversized)
            {
                m_writer.Clear();
                m_fieldCount = 0;
                m_elementCount = 0;
                if (m_fields.Length > MaxRetainedPendingCount) m_fields = new PendingField[64];
                if (m_elements.Length > 65536) m_elements = new PendingValue[64];
                if (m_tempOffsets.Length > 4096) m_tempOffsets = new int[32];
                m_depth = 1;
                m_finished = false;
                m_failed = false;
                s_pooled = this;
            }
        }

        /* ---- 内部栈帧与编码辅助 ---- */

        private void EnsureNotDisposed()
        {
            if (m_disposed) throw new ObjectDisposedException("RapidbufBuilder");
        }

        private void EnsureActive()
        {
            EnsureNotDisposed();
            if (m_finished || m_failed || m_depth <= 0)
            {
                throw new RapidbufException(
                    ERapidbufStatus.kInvalidState,
                    m_finished ? "builder 已完成序列化" : "builder 编码中途溢出失败，请先调用 Reset()");
            }
        }

        private static void ValidateSlice(byte[] value, int offset, int count)
        {
            if (count < 0 || offset < 0) throw new RapidbufException(ERapidbufStatus.kInvalidArgument, "切片范围非法");
            if (value == null)
            {
                if (count != 0 || offset != 0) throw new RapidbufException(ERapidbufStatus.kInvalidArgument, "输入数组为 null");
                return;
            }
            if (offset > value.Length - count) throw new RapidbufException(ERapidbufStatus.kInvalidArgument, "切片超出数组边界");
        }

        private void CheckObjectField(uint fieldId)
        {
            EnsureActive();
            BuildFrame frame = m_frames[m_depth - 1];
            if (frame.Kind != FrameKind.kObject)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidState, "当前栈顶容器不是对象");
            }
            if (fieldId > RapidbufWire.MaxFieldId)
            {
                throw new RapidbufException(ERapidbufStatus.kOutOfRange, "fieldId 超出合法范围");
            }
            if (fieldId < 256u)
            {
                ulong bit = 1ul << (int)(fieldId & 63u);
                ulong mask;
                switch (fieldId >> 6)
                {
                    case 0: mask = frame.LowMask0; break;
                    case 1: mask = frame.LowMask1; break;
                    case 2: mask = frame.LowMask2; break;
                    default: mask = frame.LowMask3; break;
                }
                if ((mask & bit) != 0ul)
                {
                    throw new RapidbufException(ERapidbufStatus.kInvalidArgument, "fieldId 重复");
                }
                return;
            }
            int end = frame.First + frame.Count;
            for (int i = frame.First; i < end; ++i)
            {
                if (m_fields[i].FieldId == fieldId)
                {
                    throw new RapidbufException(ERapidbufStatus.kInvalidArgument, "fieldId 重复");
                }
            }
        }

        private void AppendField(uint fieldId, BuildType type, PendingValue value)
        {
            if (m_fieldCount == m_fields.Length)
            {
                PendingField[] next = new PendingField[m_fields.Length << 1];
                Array.Copy(m_fields, next, m_fieldCount);
                m_fields = next;
            }
            m_fields[m_fieldCount++] = new PendingField
            {
                FieldId = fieldId,
                Type = type,
                Value = value,
            };
            int top = m_depth - 1;
            if (fieldId < 256u)
            {
                ulong bit = 1ul << (int)(fieldId & 63u);
                switch (fieldId >> 6)
                {
                    case 0: m_frames[top].LowMask0 |= bit; break;
                    case 1: m_frames[top].LowMask1 |= bit; break;
                    case 2: m_frames[top].LowMask2 |= bit; break;
                    default: m_frames[top].LowMask3 |= bit; break;
                }
            }
            if (m_frames[top].Count == 0 || fieldId > m_frames[top].MaxFieldId)
            {
                m_frames[top].MaxFieldId = fieldId;
            }
            ++m_frames[top].Count;
        }

        private void EnsureArrayType(BuildType type)
        {
            EnsureActive();
            int top = m_depth - 1;
            if (m_frames[top].Kind != FrameKind.kArray)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidState, "当前栈顶容器不是数组");
            }
            BuildType cur = m_frames[top].ElementType;
            if (cur != 0 && cur != type)
            {
                throw new RapidbufException(ERapidbufStatus.kTypeMismatch, "数组元素类型冲突");
            }
            m_frames[top].ElementType = type;
        }

        private void AppendElement(PendingValue value)
        {
            if (m_elementCount == m_elements.Length)
            {
                PendingValue[] next = new PendingValue[m_elements.Length << 1];
                Array.Copy(m_elements, next, m_elementCount);
                m_elements = next;
            }
            m_elements[m_elementCount++] = value;
            ++m_frames[m_depth - 1].Count;
        }

        private void PushContainer(FrameKind kind, uint fieldId, bool hasFieldId)
        {
            EnsureActive();
            if (m_depth >= RapidbufWire.MaxDepth)
            {
                throw new RapidbufException(ERapidbufStatus.kOutOfRange, "容器嵌套深度超出上限");
            }
            if (m_frames[m_depth - 1].Kind == FrameKind.kObject)
            {
                if (!hasFieldId)
                {
                    throw new RapidbufException(ERapidbufStatus.kInvalidArgument, "对象子容器必须提供合法 fieldId");
                }
                CheckObjectField(fieldId);
            }
            else
            {
                if (hasFieldId)
                {
                    throw new RapidbufException(ERapidbufStatus.kInvalidArgument, "数组元素不应指定 fieldId");
                }
                EnsureArrayType(kind == FrameKind.kObject ? BuildType.kObject : BuildType.kArray);
            }
            int first = kind == FrameKind.kObject ? m_fieldCount : m_elementCount;
            m_frames[m_depth++].Init(kind, fieldId, first);
        }

        private void AttachChild(uint fieldId, BuildType type, int offset)
        {
            PendingValue v = default(PendingValue);
            v.Offset = offset;
            if (m_frames[m_depth - 1].Kind == FrameKind.kObject)
            {
                AppendField(fieldId, type, v);
            }
            else
            {
                EnsureArrayType(type);
                AppendElement(v);
            }
        }

        private void SetObjectField(uint fieldId, BuildType type, PendingValue value)
        {
            CheckObjectField(fieldId);
            AppendField(fieldId, type, value);
        }

        private RapidbufBuilder CommitObjectArray(uint fieldId, int offset)
        {
            PendingValue v = default(PendingValue);
            v.Offset = offset;
            AppendField(fieldId, BuildType.kArray, v);
            return this;
        }

        private int EncodeObjectFrame(ref BuildFrame frame)
        {
            FlatWireWriter writer = m_writer;
            int count = frame.Count;
            int slots = count == 0 ? 0 : (int)frame.MaxFieldId + 1;
            writer.StartObject(slots);
            int end = frame.First + count;
            for (int i = frame.First; i < end; ++i)
            {
                PendingField field = m_fields[i];
                int slot = (int)field.FieldId;
                switch (field.Type)
                {
                    case BuildType.kBool:
                        writer.AddInt8(field.Value.BoolValue);
                        writer.Slot(slot);
                        break;
                    case BuildType.kInt32:
                        writer.AddInt32(field.Value.Int32Value);
                        writer.Slot(slot);
                        break;
                    case BuildType.kUint32:
                        writer.AddInt32(unchecked((int)field.Value.Uint32Value));
                        writer.Slot(slot);
                        break;
                    case BuildType.kInt64:
                        writer.AddInt64(field.Value.Int64Value);
                        writer.Slot(slot);
                        break;
                    case BuildType.kUint64:
                        writer.AddUint64(field.Value.Uint64Value);
                        writer.Slot(slot);
                        break;
                    case BuildType.kFloat32:
                        writer.AddFloat32(field.Value.Float32Value);
                        writer.Slot(slot);
                        break;
                    case BuildType.kFloat64:
                        writer.AddFloat64(field.Value.Float64Value);
                        writer.Slot(slot);
                        break;
                    case BuildType.kString:
                    case BuildType.kBytes:
                    case BuildType.kObject:
                    case BuildType.kArray:
                        if (field.Value.Offset != 0)
                        {
                            writer.AddOffset(field.Value.Offset);
                            writer.Slot(slot);
                        }
                        break;
                    default:
                        throw new RapidbufException(ERapidbufStatus.kTypeMismatch, "字段类型非法");
                }
            }
            return writer.EndObject();
        }

        private int EncodeArrayFrame(ref BuildFrame frame)
        {
            FlatWireWriter writer = m_writer;
            int first = frame.First;
            int count = frame.Count;
            switch (frame.ElementType)
            {
                case BuildType.kBool:
                    writer.StartVector(1, count, 1);
                    for (int i = first + count - 1; i >= first; --i) writer.WriteInt8(m_elements[i].BoolValue);
                    return writer.EndVector(count);
                case BuildType.kInt32:
                    writer.StartVector(4, count, 4);
                    for (int i = first + count - 1; i >= first; --i) writer.WriteInt32(m_elements[i].Int32Value);
                    return writer.EndVector(count);
                case BuildType.kUint32:
                    writer.StartVector(4, count, 4);
                    for (int i = first + count - 1; i >= first; --i) writer.WriteInt32(unchecked((int)m_elements[i].Uint32Value));
                    return writer.EndVector(count);
                case BuildType.kInt64:
                    writer.StartVector(8, count, 8);
                    for (int i = first + count - 1; i >= first; --i) writer.WriteInt64(m_elements[i].Int64Value);
                    return writer.EndVector(count);
                case BuildType.kUint64:
                    writer.StartVector(8, count, 8);
                    for (int i = first + count - 1; i >= first; --i) writer.WriteUint64(m_elements[i].Uint64Value);
                    return writer.EndVector(count);
                case BuildType.kFloat32:
                    writer.StartVector(4, count, 4);
                    for (int i = first + count - 1; i >= first; --i) writer.WriteFloat32(m_elements[i].Float32Value);
                    return writer.EndVector(count);
                case BuildType.kFloat64:
                    writer.StartVector(8, count, 8);
                    for (int i = first + count - 1; i >= first; --i) writer.WriteFloat64(m_elements[i].Float64Value);
                    return writer.EndVector(count);
                case BuildType.kString:
                case BuildType.kBytes:
                case BuildType.kObject:
                case BuildType.kArray:
                    writer.StartVector(4, count, 4);
                    for (int i = first + count - 1; i >= first; --i) writer.AddOffset(m_elements[i].Offset);
                    return writer.EndVector(count);
                case 0:
                    writer.StartVector(1, 0, 1);
                    return writer.EndVector(0);
                default:
                    throw new RapidbufException(ERapidbufStatus.kTypeMismatch, "数组元素类型非法");
            }
        }
    }

    /// <summary>
    /// 只读 Rapidbuf 对象读取器（零 P/Invoke、零 GCHandle 固定开销）。
    /// 默认读取消息根表（不公开 root 句柄）；传入 (obj, fieldId) 读取嵌套对象。
    /// </summary>
    public class RapidbufReader : IDisposable
    {
        private const int MaxRetainedUnmanagedScratch = 4 * 1024 * 1024;
        [ThreadStatic] private static RapidbufReader s_pooled;

        private byte[] m_bytes;
        private int m_baseOffset;
        private int m_length;
        private byte[] m_unmanagedScratch;
        private bool m_disposed;
        protected uint m_root;

        protected RapidbufReader()
        {
            m_bytes = EmptyArray<byte>.Value;
        }

        protected RapidbufReader(byte[] data)
        {
            if (data == null) throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "无效的输入缓冲区");
            InitBuffer(data, 0, data.Length);
        }

        protected RapidbufReader(byte[] data, int offset, int count)
        {
            if (data == null || offset < 0 || count < 0 || offset > data.Length - count)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "无效的输入缓冲区切片");
            }
            InitBuffer(data, offset, count);
        }

        public static RapidbufReader Open(byte[] data)
        {
            if (data == null) throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "无效的输入缓冲区");
            return Open(data, 0, data.Length);
        }

        public static RapidbufReader Open(byte[] data, int offset, int count)
        {
            if (data == null || offset < 0 || count < 0 || offset > data.Length - count)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "无效的输入缓冲区切片");
            }
            RapidbufReader reader = s_pooled;
            if (reader != null)
            {
                s_pooled = null;
                reader.m_disposed = false;
                reader.InitBuffer(data, offset, count);
                return reader;
            }
            return new RapidbufReader(data, offset, count);
        }

        public static RapidbufReader Open(ArraySegment<byte> segment)
        {
            if (segment.Array == null) throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "无效的输入缓冲区");
            return Open(segment.Array, segment.Offset, segment.Count);
        }

        public static RapidbufReader Open(IntPtr data, uint length)
        {
            RapidbufReader reader = s_pooled;
            if (reader != null)
            {
                s_pooled = null;
                reader.m_disposed = false;
                reader.Reset(data, length);
                return reader;
            }
            reader = new RapidbufReader();
            reader.Reset(data, length);
            return reader;
        }

        public RapidbufReader Reset(byte[] data)
        {
            EnsureOpen();
            if (data == null) throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "无效的输入缓冲区");
            InitBuffer(data, 0, data.Length);
            return this;
        }

        public RapidbufReader Reset(byte[] data, int offset, int count)
        {
            EnsureOpen();
            if (data == null || offset < 0 || count < 0 || offset > data.Length - count)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "无效的输入缓冲区切片");
            }
            InitBuffer(data, offset, count);
            return this;
        }

        public RapidbufReader Reset(ArraySegment<byte> segment)
        {
            EnsureOpen();
            if (segment.Array == null) throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "无效的输入缓冲区");
            return Reset(segment.Array, segment.Offset, segment.Count);
        }

        public RapidbufReader Reset(IntPtr data, uint length)
        {
            EnsureOpen();
            if (data == IntPtr.Zero && length != 0u) throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "无效的非托管指针");
            if (length > (uint)RapidbufWire.MaxBufferSize) throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "缓冲区大小超出上限");
            int len = (int)length;
            if (len == 0)
            {
                InitBuffer(EmptyArray<byte>.Value, 0, 0);
                return this;
            }
            byte[] buf = m_unmanagedScratch;
            if (buf == null || buf.Length < len)
            {
                buf = new byte[len];
                if (len <= MaxRetainedUnmanagedScratch) m_unmanagedScratch = buf;
            }
            Marshal.Copy(data, buf, 0, len);
            InitBuffer(buf, 0, len);
            return this;
        }

        /* ---- 字段存在性与嵌套容器 ---- */

        public bool Has(uint fieldId) { return Has(m_root, fieldId); }
        public bool Has(uint obj, uint fieldId)
        {
            EnsureOpen();
            return ResolveFieldPos(ObjectPosition(obj), fieldId, 1) != 0L;
        }

        public uint GetObject(uint fieldId) { return GetObject(m_root, fieldId); }
        public uint GetObject(uint obj, uint fieldId)
        {
            EnsureOpen();
            uint pos = FieldTarget(ObjectPosition(obj), fieldId);
            if (pos == 0u) throw new RapidbufException(ERapidbufStatus.kFieldMissing, "对象字段不存在");
            VerifyTable(pos);
            return pos;
        }

        public uint GetArray(uint fieldId) { return GetArray(m_root, fieldId); }
        public uint GetArray(uint obj, uint fieldId)
        {
            EnsureOpen();
            uint pos = FieldTarget(ObjectPosition(obj), fieldId);
            if (pos == 0u) throw new RapidbufException(ERapidbufStatus.kFieldMissing, "数组字段不存在");
            VectorCount(pos, 1L);
            return pos | RapidbufWire.ArrayHandleFlag;
        }

        /* ---- 标量、字符串与字节字段 ---- */

        public bool GetBool(uint fieldId) { return GetBool(m_root, fieldId); }
        public bool GetBool(uint obj, uint fieldId)
        {
            EnsureOpen();
            int pos = FieldDataPosition(obj, fieldId, 1);
            return pos >= 0 && m_bytes[pos] != 0;
        }

        public int GetInt32(uint fieldId) { return GetInt32(m_root, fieldId); }
        public int GetInt32(uint obj, uint fieldId)
        {
            EnsureOpen();
            int pos = FieldDataPosition(obj, fieldId, 4);
            return pos < 0 ? 0 : ReadI32(pos);
        }

        public uint GetUint32(uint fieldId) { return GetUint32(m_root, fieldId); }
        public uint GetUint32(uint obj, uint fieldId)
        {
            EnsureOpen();
            int pos = FieldDataPosition(obj, fieldId, 4);
            return pos < 0 ? 0u : unchecked((uint)ReadI32(pos));
        }

        public long GetInt64(uint fieldId) { return GetInt64(m_root, fieldId); }
        public long GetInt64(uint obj, uint fieldId)
        {
            EnsureOpen();
            int pos = FieldDataPosition(obj, fieldId, 8);
            return pos < 0 ? 0L : ReadI64(pos);
        }

        public ulong GetUint64(uint fieldId) { return GetUint64(m_root, fieldId); }
        public ulong GetUint64(uint obj, uint fieldId)
        {
            EnsureOpen();
            int pos = FieldDataPosition(obj, fieldId, 8);
            return pos < 0 ? 0ul : unchecked((ulong)ReadI64(pos));
        }

        public float GetFloat32(uint fieldId) { return GetFloat32(m_root, fieldId); }
        public float GetFloat32(uint obj, uint fieldId)
        {
            EnsureOpen();
            int pos = FieldDataPosition(obj, fieldId, 4);
            return pos < 0 ? 0.0f : RapidbufWire.Int32BitsToSingle(ReadI32(pos));
        }

        public double GetFloat64(uint fieldId) { return GetFloat64(m_root, fieldId); }
        public double GetFloat64(uint obj, uint fieldId)
        {
            EnsureOpen();
            int pos = FieldDataPosition(obj, fieldId, 8);
            return pos < 0 ? 0.0 : BitConverter.Int64BitsToDouble(ReadI64(pos));
        }

        public string GetString(uint fieldId) { return GetString(m_root, fieldId); }
        public string GetString(uint obj, uint fieldId)
        {
            EnsureOpen();
            long offsetPos = FieldPointer(ObjectPosition(obj), fieldId);
            if (offsetPos == 0L) throw new RapidbufException(ERapidbufStatus.kFieldMissing, "字符串字段不存在");
            return StringAt(offsetPos);
        }

        public byte[] GetBytes(uint fieldId) { return GetBytes(m_root, fieldId); }
        public byte[] GetBytes(uint obj, uint fieldId)
        {
            ArraySegment<byte> view = GetBytesView(obj, fieldId);
            if (view.Count == 0) return EmptyArray<byte>.Value;
            byte[] result = new byte[view.Count];
            Buffer.BlockCopy(view.Array, view.Offset, result, 0, view.Count);
            return result;
        }

        public ArraySegment<byte> GetBytesView(uint fieldId) { return GetBytesView(m_root, fieldId); }
        public ArraySegment<byte> GetBytesView(uint obj, uint fieldId)
        {
            EnsureOpen();
            long offsetPos = FieldPointer(ObjectPosition(obj), fieldId);
            if (offsetPos == 0L) throw new RapidbufException(ERapidbufStatus.kFieldMissing, "字节字段不存在");
            return BytesViewAt(offsetPos);
        }

#if NETCOREAPP3_0_OR_GREATER || NETSTANDARD2_1
        public ReadOnlySpan<byte> GetBytesSpan(uint fieldId) { return GetBytesSpan(m_root, fieldId); }
        public ReadOnlySpan<byte> GetBytesSpan(uint obj, uint fieldId)
        {
            ArraySegment<byte> view = GetBytesView(obj, fieldId);
            return new ReadOnlySpan<byte>(view.Array, view.Offset, view.Count);
        }

        public ReadOnlySpan<byte> GetBoolView(uint fieldId) { return GetBoolView(m_root, fieldId); }
        public ReadOnlySpan<byte> GetBoolView(uint obj, uint fieldId)
        {
            uint arr = TryGetArrayHandle(obj, fieldId);
            return arr == 0u ? ReadOnlySpan<byte>.Empty : ReadBoolView(arr);
        }

        public ReadOnlySpan<int> GetInt32View(uint fieldId) { return GetInt32View(m_root, fieldId); }
        public ReadOnlySpan<int> GetInt32View(uint obj, uint fieldId)
        {
            uint arr = TryGetArrayHandle(obj, fieldId);
            return arr == 0u ? ReadOnlySpan<int>.Empty : ReadInt32View(arr);
        }

        public ReadOnlySpan<uint> GetUint32View(uint fieldId) { return GetUint32View(m_root, fieldId); }
        public ReadOnlySpan<uint> GetUint32View(uint obj, uint fieldId)
        {
            uint arr = TryGetArrayHandle(obj, fieldId);
            return arr == 0u ? ReadOnlySpan<uint>.Empty : ReadUint32View(arr);
        }

        public ReadOnlySpan<long> GetInt64View(uint fieldId) { return GetInt64View(m_root, fieldId); }
        public ReadOnlySpan<long> GetInt64View(uint obj, uint fieldId)
        {
            uint arr = TryGetArrayHandle(obj, fieldId);
            return arr == 0u ? ReadOnlySpan<long>.Empty : ReadInt64View(arr);
        }

        public ReadOnlySpan<ulong> GetUint64View(uint fieldId) { return GetUint64View(m_root, fieldId); }
        public ReadOnlySpan<ulong> GetUint64View(uint obj, uint fieldId)
        {
            uint arr = TryGetArrayHandle(obj, fieldId);
            return arr == 0u ? ReadOnlySpan<ulong>.Empty : ReadUint64View(arr);
        }

        public ReadOnlySpan<float> GetFloat32View(uint fieldId) { return GetFloat32View(m_root, fieldId); }
        public ReadOnlySpan<float> GetFloat32View(uint obj, uint fieldId)
        {
            uint arr = TryGetArrayHandle(obj, fieldId);
            return arr == 0u ? ReadOnlySpan<float>.Empty : ReadFloat32View(arr);
        }

        public ReadOnlySpan<double> GetFloat64View(uint fieldId) { return GetFloat64View(m_root, fieldId); }
        public ReadOnlySpan<double> GetFloat64View(uint obj, uint fieldId)
        {
            uint arr = TryGetArrayHandle(obj, fieldId);
            return arr == 0u ? ReadOnlySpan<double>.Empty : ReadFloat64View(arr);
        }
#endif

        /* ---- 数组字段读取（缺失统一返回空数组，与 C++ / TS / Python 对齐） ---- */

        public bool[] GetBoolArray(uint fieldId) { return GetBoolArray(m_root, fieldId); }
        public bool[] GetBoolArray(uint obj, uint fieldId)
        {
            uint arr = TryGetArrayHandle(obj, fieldId);
            return arr == 0u ? EmptyArray<bool>.Value : ReadBoolArray(arr);
        }

        public int[] GetInt32Array(uint fieldId) { return GetInt32Array(m_root, fieldId); }
        public int[] GetInt32Array(uint obj, uint fieldId)
        {
            uint arr = TryGetArrayHandle(obj, fieldId);
            return arr == 0u ? EmptyArray<int>.Value : ReadInt32Array(arr);
        }

        public uint[] GetUint32Array(uint fieldId) { return GetUint32Array(m_root, fieldId); }
        public uint[] GetUint32Array(uint obj, uint fieldId)
        {
            uint arr = TryGetArrayHandle(obj, fieldId);
            return arr == 0u ? EmptyArray<uint>.Value : ReadUint32Array(arr);
        }

        public long[] GetInt64Array(uint fieldId) { return GetInt64Array(m_root, fieldId); }
        public long[] GetInt64Array(uint obj, uint fieldId)
        {
            uint arr = TryGetArrayHandle(obj, fieldId);
            return arr == 0u ? EmptyArray<long>.Value : ReadInt64Array(arr);
        }

        public ulong[] GetUint64Array(uint fieldId) { return GetUint64Array(m_root, fieldId); }
        public ulong[] GetUint64Array(uint obj, uint fieldId)
        {
            uint arr = TryGetArrayHandle(obj, fieldId);
            return arr == 0u ? EmptyArray<ulong>.Value : ReadUint64Array(arr);
        }

        public float[] GetFloat32Array(uint fieldId) { return GetFloat32Array(m_root, fieldId); }
        public float[] GetFloat32Array(uint obj, uint fieldId)
        {
            uint arr = TryGetArrayHandle(obj, fieldId);
            return arr == 0u ? EmptyArray<float>.Value : ReadFloat32Array(arr);
        }

        public double[] GetFloat64Array(uint fieldId) { return GetFloat64Array(m_root, fieldId); }
        public double[] GetFloat64Array(uint obj, uint fieldId)
        {
            uint arr = TryGetArrayHandle(obj, fieldId);
            return arr == 0u ? EmptyArray<double>.Value : ReadFloat64Array(arr);
        }

        public string[] GetStringArray(uint fieldId) { return GetStringArray(m_root, fieldId); }
        public string[] GetStringArray(uint obj, uint fieldId)
        {
            uint arr = TryGetArrayHandle(obj, fieldId);
            return arr == 0u ? EmptyArray<string>.Value : ReadStringArray(arr);
        }

        public byte[][] GetBytesArray(uint fieldId) { return GetBytesArray(m_root, fieldId); }
        public byte[][] GetBytesArray(uint obj, uint fieldId)
        {
            uint arr = TryGetArrayHandle(obj, fieldId);
            return arr == 0u ? EmptyArray<byte[]>.Value : ReadBytesArray(arr);
        }

        /* ---- 数组句柄元素与批量读取 ---- */

        public uint ArraySize(uint array)
        {
            EnsureOpen();
            return VectorCount(ArrayPosition(array), 1L);
        }

        public uint GetArraySize(uint array) { return ArraySize(array); }

        public string GetArrayString(uint array, uint index)
        {
            EnsureOpen();
            return StringAt(ArrayElementOffset(array, index));
        }

        public byte[] GetArrayBytes(uint array, uint index)
        {
            ArraySegment<byte> view = GetArrayBytesView(array, index);
            if (view.Count == 0) return EmptyArray<byte>.Value;
            byte[] result = new byte[view.Count];
            Buffer.BlockCopy(view.Array, view.Offset, result, 0, view.Count);
            return result;
        }

        public ArraySegment<byte> GetArrayBytesView(uint array, uint index)
        {
            EnsureOpen();
            return BytesViewAt(ArrayElementOffset(array, index));
        }

        public uint GetArrayObject(uint array, uint index)
        {
            EnsureOpen();
            uint pos = Indirect(ArrayElementOffset(array, index));
            VerifyTable(pos);
            return pos;
        }

        public uint GetArrayArray(uint array, uint index)
        {
            EnsureOpen();
            uint pos = Indirect(ArrayElementOffset(array, index));
            VectorCount(pos, 1L);
            return pos | RapidbufWire.ArrayHandleFlag;
        }

#if NETCOREAPP3_0_OR_GREATER || NETSTANDARD2_1
        public ReadOnlySpan<byte> ReadBoolView(uint array)
        {
            EnsureOpen();
            uint vectorPos = ArrayPosition(array);
            uint count = VectorCount(vectorPos, 1L);
            if (count == 0u) return ReadOnlySpan<byte>.Empty;
            return new ReadOnlySpan<byte>(m_bytes, m_baseOffset + (int)vectorPos + 4, (int)count);
        }

        public ReadOnlySpan<int> ReadInt32View(uint array) { return ReadScalarSpan<int>(array, 4); }
        public ReadOnlySpan<uint> ReadUint32View(uint array) { return ReadScalarSpan<uint>(array, 4); }
        public ReadOnlySpan<long> ReadInt64View(uint array) { return ReadScalarSpan<long>(array, 8); }
        public ReadOnlySpan<ulong> ReadUint64View(uint array) { return ReadScalarSpan<ulong>(array, 8); }
        public ReadOnlySpan<float> ReadFloat32View(uint array) { return ReadScalarSpan<float>(array, 4); }
        public ReadOnlySpan<double> ReadFloat64View(uint array) { return ReadScalarSpan<double>(array, 8); }

        private ReadOnlySpan<T> ReadScalarSpan<T>(uint array, int elemSize) where T : struct
        {
            EnsureOpen();
            uint vectorPos = ArrayPosition(array);
            uint count = VectorCount(vectorPos, elemSize);
            if (count == 0u) return ReadOnlySpan<T>.Empty;
            int dataOffset = m_baseOffset + (int)vectorPos + 4;
            int byteLen = (int)count * elemSize;
            return MemoryMarshal.Cast<byte, T>(new ReadOnlySpan<byte>(m_bytes, dataOffset, byteLen));
        }
#endif

        public bool[] ReadBoolArray(uint array)
        {
            EnsureOpen();
            uint vectorPos = ArrayPosition(array);
            uint count = VectorCount(vectorPos, 1L);
            if (count == 0u) return EmptyArray<bool>.Value;
            int n = (int)count;
            int dataPos = m_baseOffset + (int)vectorPos + 4;
            byte[] b = m_bytes;
            bool[] result = new bool[n];
            for (int i = 0; i < n; ++i) result[i] = b[dataPos + i] != 0;
            return result;
        }

        public int[] ReadInt32Array(uint array)
        {
            EnsureOpen();
            uint vectorPos = ArrayPosition(array);
            uint count = VectorCount(vectorPos, 4L);
            if (count == 0u) return EmptyArray<int>.Value;
            int n = (int)count;
            int dataPos = m_baseOffset + (int)vectorPos + 4;
            int[] result = new int[n];
            Buffer.BlockCopy(m_bytes, dataPos, result, 0, n * 4);
            return result;
        }

        public uint[] ReadUint32Array(uint array)
        {
            EnsureOpen();
            uint vectorPos = ArrayPosition(array);
            uint count = VectorCount(vectorPos, 4L);
            if (count == 0u) return EmptyArray<uint>.Value;
            int n = (int)count;
            int dataPos = m_baseOffset + (int)vectorPos + 4;
            uint[] result = new uint[n];
            Buffer.BlockCopy(m_bytes, dataPos, result, 0, n * 4);
            return result;
        }

        public long[] ReadInt64Array(uint array)
        {
            EnsureOpen();
            uint vectorPos = ArrayPosition(array);
            uint count = VectorCount(vectorPos, 8L);
            if (count == 0u) return EmptyArray<long>.Value;
            int n = (int)count;
            int dataPos = m_baseOffset + (int)vectorPos + 4;
            long[] result = new long[n];
            Buffer.BlockCopy(m_bytes, dataPos, result, 0, n * 8);
            return result;
        }

        public ulong[] ReadUint64Array(uint array)
        {
            EnsureOpen();
            uint vectorPos = ArrayPosition(array);
            uint count = VectorCount(vectorPos, 8L);
            if (count == 0u) return EmptyArray<ulong>.Value;
            int n = (int)count;
            int dataPos = m_baseOffset + (int)vectorPos + 4;
            ulong[] result = new ulong[n];
            Buffer.BlockCopy(m_bytes, dataPos, result, 0, n * 8);
            return result;
        }

        public float[] ReadFloat32Array(uint array)
        {
            EnsureOpen();
            uint vectorPos = ArrayPosition(array);
            uint count = VectorCount(vectorPos, 4L);
            if (count == 0u) return EmptyArray<float>.Value;
            int n = (int)count;
            int dataPos = m_baseOffset + (int)vectorPos + 4;
            float[] result = new float[n];
            Buffer.BlockCopy(m_bytes, dataPos, result, 0, n * 4);
            return result;
        }

        public double[] ReadFloat64Array(uint array)
        {
            EnsureOpen();
            uint vectorPos = ArrayPosition(array);
            uint count = VectorCount(vectorPos, 8L);
            if (count == 0u) return EmptyArray<double>.Value;
            int n = (int)count;
            int dataPos = m_baseOffset + (int)vectorPos + 4;
            double[] result = new double[n];
            Buffer.BlockCopy(m_bytes, dataPos, result, 0, n * 8);
            return result;
        }

        public string[] ReadStringArray(uint array)
        {
            EnsureOpen();
            uint vectorPos = ArrayPosition(array);
            uint count = VectorCount(vectorPos, 4L);
            if (count == 0u) return EmptyArray<string>.Value;
            int n = (int)count;
            long dataPos = (long)vectorPos + 4L;
            string[] result = new string[n];
            for (int i = 0; i < n; ++i)
            {
                result[i] = StringAt(dataPos + ((long)i << 2));
            }
            return result;
        }

        public byte[][] ReadBytesArray(uint array)
        {
            EnsureOpen();
            uint vectorPos = ArrayPosition(array);
            uint count = VectorCount(vectorPos, 4L);
            if (count == 0u) return EmptyArray<byte[]>.Value;
            int n = (int)count;
            long dataPos = (long)vectorPos + 4L;
            byte[][] result = new byte[n][];
            for (int i = 0; i < n; ++i)
            {
                ArraySegment<byte> view = BytesViewAt(dataPos + ((long)i << 2));
                if (view.Count == 0)
                {
                    result[i] = EmptyArray<byte>.Value;
                }
                else
                {
                    byte[] copy = new byte[view.Count];
                    Buffer.BlockCopy(view.Array, view.Offset, copy, 0, view.Count);
                    result[i] = copy;
                }
            }
            return result;
        }

        public void Dispose()
        {
            if (m_disposed) return;
            m_disposed = true;
            m_bytes = EmptyArray<byte>.Value;
            m_baseOffset = 0;
            m_length = 0;
            m_root = 0u;
            if (GetType() == typeof(RapidbufReader) && s_pooled == null)
            {
                s_pooled = this;
            }
        }

        /* ---- 底层二进制解码与 64 位无溢出边界校验 ---- */

        private void EnsureOpen()
        {
            if (m_disposed) throw new ObjectDisposedException("RapidbufReader");
        }

        private void InitBuffer(byte[] data, int offset, int count)
        {
            m_bytes = EmptyArray<byte>.Value;
            m_baseOffset = 0;
            m_length = 0;
            m_root = 0u;
            if (count > RapidbufWire.MaxBufferSize || count < 4)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "无效的缓冲区长度");
            }
            m_bytes = data;
            m_baseOffset = offset;
            m_length = count;
            try
            {
                uint root = ReadU32(m_baseOffset);
                if (root < 4u)
                {
                    throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "根表位置非法");
                }
                VerifyTable(root);
                m_root = root;
            }
            catch
            {
                m_bytes = EmptyArray<byte>.Value;
                m_baseOffset = 0;
                m_length = 0;
                m_root = 0u;
                throw;
            }
        }

        private void Guard(long pos, long size)
        {
            if (pos < 0L || size < 0L || pos > m_length || size > m_length - pos)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "缓冲越界");
            }
        }

        private int ReadU16(int absPos)
        {
            byte[] b = m_bytes;
            return b[absPos] | (b[absPos + 1] << 8);
        }

        private int ReadI32(int absPos)
        {
            byte[] b = m_bytes;
            return b[absPos] | (b[absPos + 1] << 8) | (b[absPos + 2] << 16) | (b[absPos + 3] << 24);
        }

        private uint ReadU32(int absPos)
        {
            return unchecked((uint)ReadI32(absPos));
        }

        private long ReadI64(int absPos)
        {
            uint lo = unchecked((uint)ReadI32(absPos));
            uint hi = unchecked((uint)ReadI32(absPos + 4));
            return unchecked((long)(((ulong)hi << 32) | lo));
        }

        private uint ObjectPosition(uint obj)
        {
            if ((obj & RapidbufWire.ArrayHandleFlag) != 0u || obj < 4u || (long)obj > (long)m_length - 4L)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidHandle, "无效的对象句柄");
            }
            return obj;
        }

        private uint ArrayPosition(uint arr)
        {
            if ((arr & RapidbufWire.ArrayHandleFlag) == 0u)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidHandle, "容器句柄类型错误");
            }
            uint pos = arr ^ RapidbufWire.ArrayHandleFlag;
            if (pos < 4u || (long)pos > (long)m_length - 4L)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidHandle, "无效的数组句柄");
            }
            return pos;
        }

        private void VerifyTable(uint tablePos)
        {
            Guard(tablePos, 4L);
            int vtableRel = ReadI32(m_baseOffset + (int)tablePos);
            long vtablePos = (long)tablePos - (long)vtableRel;
            Guard(vtablePos, 4L);
            int absVtable = m_baseOffset + (int)vtablePos;
            int vtableSize = ReadU16(absVtable);
            int objectSize = ReadU16(absVtable + 2);
            if (vtableSize < 4 || (vtableSize & 1) != 0 || objectSize < 4)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "表头非法");
            }
            Guard(vtablePos, vtableSize);
            Guard(tablePos, objectSize);
        }

        private long ResolveFieldPos(uint tablePos, uint fieldId, int minWidth)
        {
            int slot = RapidbufWire.WireSlot(fieldId);
            if (slot == 0)
            {
                throw new RapidbufException(ERapidbufStatus.kOutOfRange, "fieldId 超出合法范围");
            }
            Guard(tablePos, 4L);
            int vtableRel = ReadI32(m_baseOffset + (int)tablePos);
            long vtablePos = (long)tablePos - (long)vtableRel;
            Guard(vtablePos, 4L);
            int absVtable = m_baseOffset + (int)vtablePos;
            int vtableSize = ReadU16(absVtable);
            int objectSize = ReadU16(absVtable + 2);
            if (vtableSize < 4 || (vtableSize & 1) != 0 || objectSize < 4)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "表头非法");
            }
            if (slot >= vtableSize) return 0L;
            Guard(vtablePos + slot, 2L);
            int offset = ReadU16(absVtable + slot);
            if (offset == 0) return 0L;
            if (offset < 4 || offset + minWidth > objectSize)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "字段偏移超出表内联边界");
            }
            long pos = (long)tablePos + offset;
            Guard(pos, minWidth);
            return pos;
        }

        private int FieldDataPosition(uint obj, uint fieldId, int size)
        {
            long pos = ResolveFieldPos(ObjectPosition(obj), fieldId, size);
            return pos == 0L ? -1 : m_baseOffset + (int)pos;
        }

        private long FieldPointer(uint tablePos, uint fieldId)
        {
            return ResolveFieldPos(tablePos, fieldId, 4);
        }

        private uint FieldTarget(uint tablePos, uint fieldId)
        {
            long offsetPos = FieldPointer(tablePos, fieldId);
            return offsetPos == 0L ? 0u : Indirect(offsetPos);
        }

        private uint TryGetArrayHandle(uint obj, uint fieldId)
        {
            EnsureOpen();
            uint pos = FieldTarget(ObjectPosition(obj), fieldId);
            if (pos == 0u) return 0u;
            VectorCount(pos, 1L);
            return pos | RapidbufWire.ArrayHandleFlag;
        }

        private uint Indirect(long offsetPos)
        {
            Guard(offsetPos, 4L);
            uint rel = ReadU32(m_baseOffset + (int)offsetPos);
            if (rel == 0u)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "空偏移");
            }
            long target = offsetPos + rel;
            Guard(target, 4L);
            return (uint)target;
        }

        private uint VectorCount(uint vectorPos, long elementSize)
        {
            Guard(vectorPos, 4L);
            uint count = ReadU32(m_baseOffset + (int)vectorPos);
            Guard((long)vectorPos + 4L, (long)count * elementSize);
            return count;
        }

        private string StringAt(long offsetPos)
        {
            uint strPos = Indirect(offsetPos);
            uint size = ReadU32(m_baseOffset + (int)strPos);
            long start = (long)strPos + 4L;
            Guard(start, (long)size + 1L);
            int absStart = m_baseOffset + (int)start;
            int len = (int)size;
            byte[] b = m_bytes;
            if (b[absStart + len] != 0)
            {
                throw new RapidbufException(ERapidbufStatus.kInvalidBuffer, "字符串缺少终止符");
            }
            if (len == 0) return string.Empty;
            return Encoding.UTF8.GetString(b, absStart, len);
        }

        private ArraySegment<byte> BytesViewAt(long offsetPos)
        {
            uint vecPos = Indirect(offsetPos);
            uint count = VectorCount(vecPos, 1L);
            if (count == 0u) return new ArraySegment<byte>(EmptyArray<byte>.Value, 0, 0);
            return new ArraySegment<byte>(m_bytes, m_baseOffset + (int)vecPos + 4, (int)count);
        }

        private long ArrayElementOffset(uint arr, uint index)
        {
            uint vectorPos = ArrayPosition(arr);
            uint count = VectorCount(vectorPos, 4L);
            if (index >= count)
            {
                throw new RapidbufException(ERapidbufStatus.kOutOfRange, "数组下标越界");
            }
            return (long)vectorPos + 4L + ((long)index << 2);
        }
    }

    /// <summary>Rapidbuf 静态入口（与 TypeScript Rapidbuf 类对齐，保留旧状态码常量与嵌套类型别名）。</summary>
    public static class Rapidbuf
    {
        public const int AbiVersion = 1;
        public const int ProtoVersion = 1;

        public const int Ok = (int)ERapidbufStatus.kOk;
        public const int InvalidArgument = (int)ERapidbufStatus.kInvalidArgument;
        public const int InvalidBuffer = (int)ERapidbufStatus.kInvalidBuffer;
        public const int FieldMissing = (int)ERapidbufStatus.kFieldMissing;
        public const int TypeMismatch = (int)ERapidbufStatus.kTypeMismatch;
        public const int OutOfRange = (int)ERapidbufStatus.kOutOfRange;
        public const int InvalidHandle = (int)ERapidbufStatus.kInvalidHandle;
        public const int InvalidState = (int)ERapidbufStatus.kInvalidState;
        public const int BufferTooSmall = (int)ERapidbufStatus.kBufferTooSmall;
        public const int OutOfMemory = (int)ERapidbufStatus.kOutOfMemory;
        public const int Incomplete = (int)ERapidbufStatus.kIncomplete;

        public static uint ProtocolAbiVersion { get { return AbiVersion; } }
        public static uint ProtocolVersion { get { return ProtoVersion; } }

        public static RapidbufBuilder CreateBuilder()
        {
            return RapidbufBuilder.Create();
        }

        public static RapidbufReader OpenReader(byte[] data)
        {
            return RapidbufReader.Open(data);
        }

        public static RapidbufReader OpenReader(byte[] data, int offset, int count)
        {
            return RapidbufReader.Open(data, offset, count);
        }

        public static RapidbufReader OpenReader(ArraySegment<byte> segment)
        {
            return RapidbufReader.Open(segment);
        }

        public static RapidbufReader OpenReader(IntPtr data, uint length)
        {
            return RapidbufReader.Open(data, length);
        }
    }
}
