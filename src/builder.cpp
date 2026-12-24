#include "rapidbuf.h"
#include "detail.h"

#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

#include <flatbuffers/flatbuffer_builder.h>

namespace rapidbuf_detail
{
    /* -------------------------------------------------------------------------
     * 内部类型与布局常量
     * ----------------------------------------------------------------------- */

    /** 仅用于构建期暂存和数组元素类型一致性检查，不进入公开 ABI 或序列化数据。 */
    enum ValueType : int32_t
    {
        RAPIDBUF_UNKNOWN = -1,
        RAPIDBUF_BOOL = 1,
        RAPIDBUF_I32 = 2,
        RAPIDBUF_U32 = 3,
        RAPIDBUF_I64 = 4,
        RAPIDBUF_U64 = 5,
        RAPIDBUF_F32 = 6,
        RAPIDBUF_F64 = 7,
        RAPIDBUF_STRING = 8,
        RAPIDBUF_BYTES = 9,
        RAPIDBUF_OBJECT = 10,
        RAPIDBUF_ARRAY = 11
    };

    enum FrameKind : uint8_t
    {
        kObjectFrame = 0,
        kArrayFrame = 1
    };

    using Offset = flatbuffers::Offset<void>;

    /** 最大容器嵌套深度。 */
    constexpr uint32_t kMaxDepth = 64;

    /** 线程本地复用池保留单个 Builder 的缓冲区上限，避免大消息长期占内存。 */
    constexpr size_t kMaxPooledBuilderCapacity = 4U * 1024U * 1024U;

    /** 暂存的标量值或已写入 FlatBuffers 的子项 offset。 */
    union PendingValue
    {
        rapidbuf_bool_t bool_value;
        int32_t i32_value;
        uint32_t u32_value;
        int64_t i64_value;
        uint64_t u64_value;
        float float_value;
        double double_value;
        uint32_t offset;
        PendingValue() : u64_value(0) {}
    };

    /** 当前对象作用域内待落盘的单个字段。 */
    struct PendingField
    {
        uint32_t field_id;
        ValueType type;
        PendingValue value;
    };

    /**
     * 流式构建帧：每个未关闭的对象/数组在帧栈中占一项。
     * 字段与数组元素分别追加到 Builder 的扁平数组 fields/elements 中，
     * 帧内仅记录起始下标 [first, first + count)，关闭时直接 resize 回退。
     */
    struct WriterFrame
    {
        FrameKind kind;
        uint32_t parent_field;
        size_t first;
        size_t count;
        ValueType element_type;
        uint64_t low_fields_mask[4]; /* field_id < 256 的 O(1) 判重位图 */

        WriterFrame(FrameKind frame_kind, uint32_t field_id, size_t first_value)
            : kind(frame_kind), parent_field(field_id), first(first_value), count(0),
              element_type(RAPIDBUF_UNKNOWN), low_fields_mask{0, 0, 0, 0}
        {
        }
    };

    /** 异常边界保护：任何 C++ 异常都不能越过 C ABI，分配失败单独映射为 OUT_OF_MEMORY。 */
    template <typename Function>
    inline rapidbuf_status_t protect(Function function)
    {
        try
        {
            return function();
        }
        catch (const std::bad_alloc &)
        {
            return RAPIDBUF_OUT_OF_MEMORY;
        }
        catch (...)
        {
            return RAPIDBUF_INVALID_STATE;
        }
    }
} // namespace rapidbuf_detail

struct rapidbuf_builder
{
    flatbuffers::FlatBufferBuilder fbb;
    std::vector<rapidbuf_detail::WriterFrame> frames;
    std::vector<rapidbuf_detail::PendingField> fields;
    std::vector<rapidbuf_detail::PendingValue> elements;
    rapidbuf_detail::Offset root;
    bool finished;

    rapidbuf_builder()
        : fbb(1024), frames(), fields(), elements(), root(), finished(false)
    {
        /* 预留常见中小消息容量；根对象不占字段，创建时即压入帧栈底部。 */
        fbb.ForceDefaults(true);
        frames.reserve(16);
        fields.reserve(64);
        elements.reserve(64);
        frames.push_back(rapidbuf_detail::WriterFrame(rapidbuf_detail::kObjectFrame, RAPIDBUF_NO_FIELD, 0));
    }

    void reset()
    {
        fbb.Clear();
        fbb.ForceDefaults(true);
        frames.clear();
        fields.clear();
        elements.clear();
        root = rapidbuf_detail::Offset();
        finished = false;
        frames.push_back(rapidbuf_detail::WriterFrame(rapidbuf_detail::kObjectFrame, RAPIDBUF_NO_FIELD, 0));
    }
};

namespace rapidbuf_detail
{
    /* -------------------------------------------------------------------------
     * 线程本地 Builder 复用槽（每个线程缓存至多 1 个中小容量 Builder）
     * ----------------------------------------------------------------------- */

    struct BuilderRecycleSlot
    {
        rapidbuf_builder_t *cached = NULL;

        ~BuilderRecycleSlot()
        {
            delete cached;
            cached = NULL;
        }
    };

    inline BuilderRecycleSlot &thread_builder_slot()
    {
        thread_local BuilderRecycleSlot slot;
        return slot;
    }

    /* -------------------------------------------------------------------------
     * 标量打包重载（7 种公开标量类型均为互异 C++ 类型）
     * ----------------------------------------------------------------------- */

    inline PendingValue make_scalar(rapidbuf_bool_t v)
    {
        PendingValue p;
        p.bool_value = v != 0 ? RAPIDBUF_TRUE : RAPIDBUF_FALSE;
        return p;
    }
    inline PendingValue make_scalar(int32_t v)  { PendingValue p; p.i32_value = v; return p; }
    inline PendingValue make_scalar(uint32_t v) { PendingValue p; p.u32_value = v; return p; }
    inline PendingValue make_scalar(int64_t v)  { PendingValue p; p.i64_value = v; return p; }
    inline PendingValue make_scalar(uint64_t v) { PendingValue p; p.u64_value = v; return p; }
    inline PendingValue make_scalar(float v)    { PendingValue p; p.float_value = v; return p; }
    inline PendingValue make_scalar(double v)   { PendingValue p; p.double_value = v; return p; }

    /* -------------------------------------------------------------------------
     * 帧栈状态检查与暂存写入
     * ----------------------------------------------------------------------- */

    /** 校验当前处于对象帧、field_id 有效且在本对象内未重复写入。 */
    inline rapidbuf_status_t check_field(rapidbuf_builder_t *builder, uint32_t field_id)
    {
        if (builder == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        if (builder->finished || builder->frames.empty())
        {
            return RAPIDBUF_INVALID_STATE;
        }
        const WriterFrame &frame = builder->frames.back();
        if (frame.kind != kObjectFrame)
        {
            return RAPIDBUF_INVALID_STATE;
        }
        if (field_slot(field_id) == 0)
        {
            return RAPIDBUF_OUT_OF_RANGE;
        }
        if (field_id < 256U)
        {
            const uint64_t bit = uint64_t(1) << (field_id & 63U);
            return (frame.low_fields_mask[field_id >> 6] & bit) != 0U ? RAPIDBUF_INVALID_ARGUMENT : RAPIDBUF_OK;
        }
        for (size_t i = frame.first; i < frame.first + frame.count; ++i)
        {
            if (builder->fields[i].field_id == field_id)
            {
                return RAPIDBUF_INVALID_ARGUMENT;
            }
        }
        return RAPIDBUF_OK;
    }

    inline rapidbuf_status_t append_field(rapidbuf_builder_t &builder, uint32_t field_id,
                                          ValueType type, const PendingValue &value)
    {
        PendingField field;
        field.field_id = field_id;
        field.type = type;
        field.value = value;
        builder.fields.push_back(field);
        WriterFrame &frame = builder.frames.back();
        if (field_id < 256U)
        {
            frame.low_fields_mask[field_id >> 6] |= (uint64_t(1) << (field_id & 63U));
        }
        ++frame.count;
        return RAPIDBUF_OK;
    }

    /** 校验当前处于数组帧，并在首个元素到来时锁定数组元素类型。 */
    rapidbuf_status_t set_array_type(rapidbuf_builder_t &builder, ValueType type)
    {
        if (builder.finished || builder.frames.empty())
        {
            return RAPIDBUF_INVALID_STATE;
        }
        WriterFrame &frame = builder.frames.back();
        if (frame.kind != kArrayFrame)
        {
            return RAPIDBUF_INVALID_STATE;
        }
        if (frame.element_type != RAPIDBUF_UNKNOWN)
        {
            return frame.element_type == type ? RAPIDBUF_OK : RAPIDBUF_TYPE_MISMATCH;
        }
        frame.element_type = type;
        return RAPIDBUF_OK;
    }

    inline void append_element(rapidbuf_builder_t &builder, const PendingValue &value)
    {
        builder.elements.push_back(value);
        ++builder.frames.back().count;
    }

    /** 校验打开嵌套容器的前置条件：深度限制、父容器字段规则或数组元素类型一致性。 */
    rapidbuf_status_t prepare_container(rapidbuf_builder_t *builder, uint32_t field_id, ValueType container_type)
    {
        if (builder == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        if (builder->finished || builder->frames.empty())
        {
            return RAPIDBUF_INVALID_STATE;
        }
        if (builder->frames.size() >= kMaxDepth)
        {
            return RAPIDBUF_OUT_OF_RANGE;
        }
        if (builder->frames.back().kind == kObjectFrame)
        {
            return check_field(builder, field_id);
        }
        if (field_id != RAPIDBUF_NO_FIELD)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        return set_array_type(*builder, container_type);
    }

    rapidbuf_status_t begin_container(rapidbuf_builder_t *builder, FrameKind kind, uint32_t field_id)
    {
        return protect([&]() -> rapidbuf_status_t
        {
            const ValueType type = kind == kObjectFrame ? RAPIDBUF_OBJECT : RAPIDBUF_ARRAY;
            const rapidbuf_status_t status = prepare_container(builder, field_id, type);
            if (status != RAPIDBUF_OK)
            {
                return status;
            }
            const size_t first = kind == kObjectFrame ? builder->fields.size() : builder->elements.size();
            builder->frames.push_back(WriterFrame(kind, field_id, first));
            return RAPIDBUF_OK;
        });
    }

    /** 将已关闭的子对象/子数组 offset 挂回父容器；栈空时写入根对象。 */
    rapidbuf_status_t append_completed(rapidbuf_builder_t &builder, uint32_t field_id, ValueType type, Offset value)
    {
        if (builder.frames.empty())
        {
            if (type != RAPIDBUF_OBJECT || field_id != RAPIDBUF_NO_FIELD)
            {
                return RAPIDBUF_INVALID_STATE;
            }
            builder.root = value;
            return RAPIDBUF_OK;
        }
        PendingValue pending;
        pending.offset = value.o;
        if (builder.frames.back().kind == kObjectFrame)
        {
            return append_field(builder, field_id, type, pending);
        }
        const rapidbuf_status_t status = set_array_type(builder, type);
        if (status != RAPIDBUF_OK)
        {
            return status;
        }
        append_element(builder, pending);
        return RAPIDBUF_OK;
    }

    /* -------------------------------------------------------------------------
     * FlatBuffers 向量与表落盘
     * ----------------------------------------------------------------------- */

    /** 一次性申请 vector 空间并顺序写入标量，避免逐元素 PushElement 的重复边界检查。 */
    template <typename T>
    Offset create_stream_scalar_vector(flatbuffers::FlatBufferBuilder &fbb,
                                       const std::vector<PendingValue> &elements,
                                       size_t first, size_t count, T PendingValue::*member)
    {
        T *dst = NULL;
        const flatbuffers::Offset<flatbuffers::Vector<T>> vec = fbb.CreateUninitializedVector<T>(count, &dst);
        for (size_t i = 0; i < count; ++i)
        {
            flatbuffers::WriteScalar(dst + i, elements[first + i].*member);
        }
        return Offset(vec.o);
    }

    Offset create_stream_vector(rapidbuf_builder_t &builder, const WriterFrame &frame)
    {
        const size_t count = frame.count;
        const size_t first = frame.first;
        switch (frame.element_type)
        {
        case RAPIDBUF_BOOL:
            return create_stream_scalar_vector(builder.fbb, builder.elements, first, count, &PendingValue::bool_value);
        case RAPIDBUF_I32:
            return create_stream_scalar_vector(builder.fbb, builder.elements, first, count, &PendingValue::i32_value);
        case RAPIDBUF_U32:
            return create_stream_scalar_vector(builder.fbb, builder.elements, first, count, &PendingValue::u32_value);
        case RAPIDBUF_I64:
            return create_stream_scalar_vector(builder.fbb, builder.elements, first, count, &PendingValue::i64_value);
        case RAPIDBUF_U64:
            return create_stream_scalar_vector(builder.fbb, builder.elements, first, count, &PendingValue::u64_value);
        case RAPIDBUF_F32:
            return create_stream_scalar_vector(builder.fbb, builder.elements, first, count, &PendingValue::float_value);
        case RAPIDBUF_F64:
            return create_stream_scalar_vector(builder.fbb, builder.elements, first, count, &PendingValue::double_value);
        case RAPIDBUF_STRING:
        case RAPIDBUF_BYTES:
        case RAPIDBUF_OBJECT:
        case RAPIDBUF_ARRAY:
            /* Offset 元素需相对自身位置重定位，必须通过 FlatBufferBuilder 逆序 PushElement。 */
            builder.fbb.StartVector<Offset>(count);
            for (size_t i = first + count; i > first;)
            {
                builder.fbb.PushElement(Offset(builder.elements[--i].offset));
            }
            return Offset(builder.fbb.EndVector(count));
        case RAPIDBUF_UNKNOWN:
            /* 空 vector 不含元素，字节布局可被调用方按任意约定类型读取。 */
            builder.fbb.StartVector<uint8_t>(0);
            return Offset(builder.fbb.EndVector(0));
        default:
            return Offset();
        }
    }

    rapidbuf_status_t end_array(rapidbuf_builder_t *builder)
    {
        if (builder == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        return protect([&]() -> rapidbuf_status_t
        {
            if (builder->finished || builder->frames.empty())
            {
                return RAPIDBUF_INVALID_STATE;
            }
            const WriterFrame frame = builder->frames.back();
            if (frame.kind != kArrayFrame)
            {
                return RAPIDBUF_INVALID_STATE;
            }
            const Offset result = create_stream_vector(*builder, frame);
            builder->elements.resize(frame.first);
            builder->frames.pop_back();
            return append_completed(*builder, frame.parent_field, RAPIDBUF_ARRAY, result);
        });
    }

    /**
     * 预估当前对象帧的内联字节大小（仅在字段数 >= 4096 时执行，常见小对象零开销），
     * 避免触发 FlatBufferBuilder::EndTable 内部 assert 或 Release 下 uint16_t 静默截断。
     */
    bool table_inline_fits_u16(const rapidbuf_builder_t &builder, const WriterFrame &frame)
    {
        if (frame.count < 4096U)
        {
            return true;
        }
        const size_t start = builder.fbb.GetSize();
        size_t cur = start;
        for (size_t i = frame.first; i < frame.first + frame.count; ++i)
        {
            const PendingField &field = builder.fields[i];
            const PendingValue &value = field.value;
            size_t width = 0U;
            switch (field.type)
            {
            case RAPIDBUF_BOOL:
                width = 1U;
                break;
            case RAPIDBUF_I32:
            case RAPIDBUF_U32:
            case RAPIDBUF_F32:
                width = 4U;
                break;
            case RAPIDBUF_I64:
            case RAPIDBUF_U64:
            case RAPIDBUF_F64:
                width = 8U;
                break;
            case RAPIDBUF_STRING:
            case RAPIDBUF_BYTES:
            case RAPIDBUF_OBJECT:
            case RAPIDBUF_ARRAY:
                if (value.offset != 0U)
                    width = 4U;
                break;
            default:
                return false;
            }
            if (width != 0U)
            {
                cur += flatbuffers::PaddingBytes(cur, width) + width;
            }
        }
        cur += flatbuffers::PaddingBytes(cur, sizeof(flatbuffers::soffset_t)) + sizeof(flatbuffers::soffset_t);
        return (cur - start) < 0x10000U;
    }

    rapidbuf_status_t end_object(rapidbuf_builder_t *builder, bool allow_root)
    {
        if (builder == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        return protect([&]() -> rapidbuf_status_t
        {
            if (builder->finished || builder->frames.empty())
            {
                return RAPIDBUF_INVALID_STATE;
            }
            if (!allow_root && builder->frames.size() == 1)
            {
                return RAPIDBUF_INVALID_STATE;
            }
            const WriterFrame frame = builder->frames.back();
            if (frame.kind != kObjectFrame)
            {
                return RAPIDBUF_INVALID_STATE;
            }
            if (!table_inline_fits_u16(*builder, frame))
            {
                return RAPIDBUF_OUT_OF_RANGE;
            }

            builder->fbb.ForceDefaults(true);
            const flatbuffers::uoffset_t start = builder->fbb.StartTable();
            for (size_t i = frame.first; i < frame.first + frame.count; ++i)
            {
                const PendingField &field = builder->fields[i];
                const flatbuffers::voffset_t slot = field_slot(field.field_id);
                const PendingValue &value = field.value;
                switch (field.type)
                {
                case RAPIDBUF_BOOL:
                    builder->fbb.AddElement<uint8_t>(slot, value.bool_value ? 1U : 0U, 0U);
                    break;
                case RAPIDBUF_I32:
                    builder->fbb.AddElement<int32_t>(slot, value.i32_value, 0);
                    break;
                case RAPIDBUF_U32:
                    builder->fbb.AddElement<uint32_t>(slot, value.u32_value, 0U);
                    break;
                case RAPIDBUF_I64:
                    builder->fbb.AddElement<int64_t>(slot, value.i64_value, 0);
                    break;
                case RAPIDBUF_U64:
                    builder->fbb.AddElement<uint64_t>(slot, value.u64_value, 0U);
                    break;
                case RAPIDBUF_F32:
                    builder->fbb.AddElement<float>(slot, value.float_value, 0.0f);
                    break;
                case RAPIDBUF_F64:
                    builder->fbb.AddElement<double>(slot, value.double_value, 0.0);
                    break;
                case RAPIDBUF_STRING:
                case RAPIDBUF_BYTES:
                case RAPIDBUF_OBJECT:
                case RAPIDBUF_ARRAY:
                    builder->fbb.AddOffset(slot, Offset(value.offset));
                    break;
                default:
                    return RAPIDBUF_INVALID_STATE;
                }
            }
            const Offset result = Offset(builder->fbb.EndTable(start));
            builder->fields.resize(frame.first);
            builder->frames.pop_back();
            return append_completed(*builder, frame.parent_field, RAPIDBUF_OBJECT, result);
        });
    }

    /* -------------------------------------------------------------------------
     * 字段与数组元素写入辅助
     * ----------------------------------------------------------------------- */

    template <ValueType type, typename T>
    rapidbuf_status_t set_scalar(rapidbuf_builder_t *builder, uint32_t field_id, T value)
    {
        return protect([&]() -> rapidbuf_status_t
        {
            const rapidbuf_status_t status = check_field(builder, field_id);
            if (status != RAPIDBUF_OK)
            {
                return status;
            }
            return append_field(*builder, field_id, type, make_scalar(value));
        });
    }

    Offset create_range(rapidbuf_builder_t &builder, ValueType type, const void *data, uint32_t size)
    {
        static const char empty = 0;
        const char *bytes = data != NULL ? static_cast<const char *>(data) : &empty;
        return type == RAPIDBUF_STRING
                   ? Offset(builder.fbb.CreateString(bytes, size).o)
                   : Offset(builder.fbb.CreateVector(reinterpret_cast<const uint8_t *>(bytes), size).o);
    }

    rapidbuf_status_t set_range(rapidbuf_builder_t *builder, uint32_t field_id, ValueType type,
                                const void *data, uint32_t size)
    {
        return protect([&]() -> rapidbuf_status_t
        {
            if (data == NULL && size != 0)
            {
                return RAPIDBUF_INVALID_ARGUMENT;
            }
            const rapidbuf_status_t status = check_field(builder, field_id);
            if (status != RAPIDBUF_OK)
            {
                return status;
            }
            PendingValue pending;
            pending.offset = create_range(*builder, type, data, size).o;
            return append_field(*builder, field_id, type, pending);
        });
    }

    template <ValueType type, typename T>
    rapidbuf_status_t add_scalar(rapidbuf_builder_t *builder, T value)
    {
        return protect([&]() -> rapidbuf_status_t
        {
            if (builder == NULL)
            {
                return RAPIDBUF_INVALID_ARGUMENT;
            }
            const rapidbuf_status_t status = set_array_type(*builder, type);
            if (status != RAPIDBUF_OK)
            {
                return status;
            }
            append_element(*builder, make_scalar(value));
            return RAPIDBUF_OK;
        });
    }

    rapidbuf_status_t add_range(rapidbuf_builder_t *builder, ValueType type, const void *data, uint32_t size)
    {
        return protect([&]() -> rapidbuf_status_t
        {
            if (builder == NULL || (data == NULL && size != 0))
            {
                return RAPIDBUF_INVALID_ARGUMENT;
            }
            const rapidbuf_status_t status = set_array_type(*builder, type);
            if (status != RAPIDBUF_OK)
            {
                return status;
            }
            PendingValue pending;
            pending.offset = create_range(*builder, type, data, size).o;
            append_element(*builder, pending);
            return RAPIDBUF_OK;
        });
    }

    template <typename T>
    Offset create_array_vector(flatbuffers::FlatBufferBuilder &fbb, const T *data, uint32_t count)
    {
        return Offset(fbb.CreateVector(data, count).o);
    }

    /** bool 数组需将非零值归一化为 RAPIDBUF_TRUE，使用一次性未初始化分配避免逐元素扩容检查。 */
    Offset create_array_vector(flatbuffers::FlatBufferBuilder &fbb, const rapidbuf_bool_t *data, uint32_t count)
    {
        rapidbuf_bool_t *dst = NULL;
        const flatbuffers::Offset<flatbuffers::Vector<rapidbuf_bool_t>> vec =
            fbb.CreateUninitializedVector<rapidbuf_bool_t>(count, &dst);
        for (uint32_t i = 0; i < count; ++i)
        {
            dst[i] = data[i] != 0 ? RAPIDBUF_TRUE : RAPIDBUF_FALSE;
        }
        return Offset(vec.o);
    }

    template <typename T>
    rapidbuf_status_t set_array_values(rapidbuf_builder_t *builder, uint32_t field_id,
                                       const T *data, uint32_t count)
    {
        return protect([&]() -> rapidbuf_status_t
        {
            if (data == NULL && count != 0)
            {
                return RAPIDBUF_INVALID_ARGUMENT;
            }
            const rapidbuf_status_t status = check_field(builder, field_id);
            if (status != RAPIDBUF_OK)
            {
                return status;
            }
            PendingValue pending;
            pending.offset = create_array_vector(builder->fbb, data, count).o;
            return append_field(*builder, field_id, RAPIDBUF_ARRAY, pending);
        });
    }
} // namespace rapidbuf_detail

/* -----------------------------------------------------------------------------
 * 公开 C ABI 导出
 * --------------------------------------------------------------------------- */

extern "C"
{
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_builder_create(rapidbuf_builder_t **builder)
    {
        return rapidbuf_detail::protect([&]() -> rapidbuf_status_t
        {
            if (builder == NULL)
            {
                return RAPIDBUF_INVALID_ARGUMENT;
            }
            *builder = NULL;
            rapidbuf_detail::BuilderRecycleSlot &slot = rapidbuf_detail::thread_builder_slot();
            if (slot.cached != NULL)
            {
                rapidbuf_builder_t *reused = slot.cached;
                slot.cached = NULL;
                reused->reset();
                *builder = reused;
                return RAPIDBUF_OK;
            }
            *builder = new rapidbuf_builder_t();
            return RAPIDBUF_OK;
        });
    }

    RAPIDBUF_EXPORT void RAPIDBUF_CALL rapidbuf_builder_destroy(rapidbuf_builder_t *builder)
    {
        if (builder == NULL)
        {
            return;
        }
        rapidbuf_detail::BuilderRecycleSlot &slot = rapidbuf_detail::thread_builder_slot();
        if (slot.cached == NULL &&
            builder->fbb.GetSize() <= rapidbuf_detail::kMaxPooledBuilderCapacity &&
            builder->fields.capacity() <= 8192U &&
            builder->elements.capacity() <= 65536U)
        {
            slot.cached = builder;
            return;
        }
        delete builder;
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_object_begin(rapidbuf_builder_t *builder, uint32_t field_id)
    {
        return rapidbuf_detail::begin_container(builder, rapidbuf_detail::kObjectFrame, field_id);
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_object_end(rapidbuf_builder_t *builder)
    {
        return rapidbuf_detail::end_object(builder, false);
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_array_begin(rapidbuf_builder_t *builder, uint32_t field_id)
    {
        return rapidbuf_detail::begin_container(builder, rapidbuf_detail::kArrayFrame, field_id);
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_array_end(rapidbuf_builder_t *builder)
    {
        return rapidbuf_detail::end_array(builder);
    }

#define RAPIDBUF_DEF_SET_SCALAR(NAME, TYPE_ENUM, C_TYPE)                                          \
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL NAME(                                         \
        rapidbuf_builder_t *builder, uint32_t field_id, C_TYPE value)                             \
    {                                                                                             \
        return rapidbuf_detail::set_scalar<rapidbuf_detail::TYPE_ENUM>(builder, field_id, value); \
    }
    RAPIDBUF_DEF_SET_SCALAR(rapidbuf_set_obj_bool, RAPIDBUF_BOOL, rapidbuf_bool_t)
    RAPIDBUF_DEF_SET_SCALAR(rapidbuf_set_obj_i32, RAPIDBUF_I32, int32_t)
    RAPIDBUF_DEF_SET_SCALAR(rapidbuf_set_obj_u32, RAPIDBUF_U32, uint32_t)
    RAPIDBUF_DEF_SET_SCALAR(rapidbuf_set_obj_i64, RAPIDBUF_I64, int64_t)
    RAPIDBUF_DEF_SET_SCALAR(rapidbuf_set_obj_u64, RAPIDBUF_U64, uint64_t)
    RAPIDBUF_DEF_SET_SCALAR(rapidbuf_set_obj_f32, RAPIDBUF_F32, float)
    RAPIDBUF_DEF_SET_SCALAR(rapidbuf_set_obj_f64, RAPIDBUF_F64, double)
#undef RAPIDBUF_DEF_SET_SCALAR

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_obj_string(
        rapidbuf_builder_t *builder, uint32_t field_id, const char *data, uint32_t size)
    {
        return rapidbuf_detail::set_range(builder, field_id, rapidbuf_detail::RAPIDBUF_STRING, data, size);
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_obj_bytes(
        rapidbuf_builder_t *builder, uint32_t field_id, const uint8_t *data, uint32_t size)
    {
        return rapidbuf_detail::set_range(builder, field_id, rapidbuf_detail::RAPIDBUF_BYTES, data, size);
    }

#define RAPIDBUF_DEF_ADD_SCALAR(NAME, TYPE_ENUM, C_TYPE)                                \
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL NAME(                               \
        rapidbuf_builder_t *builder, C_TYPE value)                                      \
    {                                                                                   \
        return rapidbuf_detail::add_scalar<rapidbuf_detail::TYPE_ENUM>(builder, value); \
    }
    RAPIDBUF_DEF_ADD_SCALAR(rapidbuf_add_arr_bool, RAPIDBUF_BOOL, rapidbuf_bool_t)
    RAPIDBUF_DEF_ADD_SCALAR(rapidbuf_add_arr_i32, RAPIDBUF_I32, int32_t)
    RAPIDBUF_DEF_ADD_SCALAR(rapidbuf_add_arr_u32, RAPIDBUF_U32, uint32_t)
    RAPIDBUF_DEF_ADD_SCALAR(rapidbuf_add_arr_i64, RAPIDBUF_I64, int64_t)
    RAPIDBUF_DEF_ADD_SCALAR(rapidbuf_add_arr_u64, RAPIDBUF_U64, uint64_t)
    RAPIDBUF_DEF_ADD_SCALAR(rapidbuf_add_arr_f32, RAPIDBUF_F32, float)
    RAPIDBUF_DEF_ADD_SCALAR(rapidbuf_add_arr_f64, RAPIDBUF_F64, double)
#undef RAPIDBUF_DEF_ADD_SCALAR

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_add_arr_string(
        rapidbuf_builder_t *builder, const char *data, uint32_t size)
    {
        return rapidbuf_detail::add_range(builder, rapidbuf_detail::RAPIDBUF_STRING, data, size);
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_add_arr_bytes(
        rapidbuf_builder_t *builder, const uint8_t *data, uint32_t size)
    {
        return rapidbuf_detail::add_range(builder, rapidbuf_detail::RAPIDBUF_BYTES, data, size);
    }

#define RAPIDBUF_DEF_SET_ARRAY(NAME, C_TYPE)                                      \
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL NAME(                         \
        rapidbuf_builder_t *builder, uint32_t field_id, const C_TYPE *data,       \
        uint32_t count)                                                           \
    {                                                                             \
        return rapidbuf_detail::set_array_values(builder, field_id, data, count); \
    }
    RAPIDBUF_DEF_SET_ARRAY(rapidbuf_set_bool_array, rapidbuf_bool_t)
    RAPIDBUF_DEF_SET_ARRAY(rapidbuf_set_i32_array, int32_t)
    RAPIDBUF_DEF_SET_ARRAY(rapidbuf_set_u32_array, uint32_t)
    RAPIDBUF_DEF_SET_ARRAY(rapidbuf_set_i64_array, int64_t)
    RAPIDBUF_DEF_SET_ARRAY(rapidbuf_set_u64_array, uint64_t)
    RAPIDBUF_DEF_SET_ARRAY(rapidbuf_set_f32_array, float)
    RAPIDBUF_DEF_SET_ARRAY(rapidbuf_set_f64_array, double)
#undef RAPIDBUF_DEF_SET_ARRAY

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_builder_finish_view(
        rapidbuf_builder_t *builder, rapidbuf_bytes_view_t *out)
    {
        if (builder == NULL || out == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        out->data = NULL;
        out->size = 0U;
        if (builder->finished || builder->frames.size() != 1U)
        {
            return RAPIDBUF_INVALID_STATE;
        }
        const rapidbuf_status_t status = rapidbuf_detail::end_object(builder, true);
        if (status != RAPIDBUF_OK)
        {
            return status;
        }
        return rapidbuf_detail::protect([&]() -> rapidbuf_status_t
        {
            builder->fbb.Finish(builder->root);
            builder->finished = true;
            const size_t size = builder->fbb.GetSize();
            if (size > rapidbuf_detail::kMaxBufferSize)
            {
                return RAPIDBUF_OUT_OF_RANGE;
            }
            out->data = builder->fbb.GetBufferPointer();
            out->size = static_cast<uint32_t>(size);
            return RAPIDBUF_OK;
        });
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_builder_finish(
        rapidbuf_builder_t *builder, rapidbuf_buf_t *out)
    {
        if (builder == NULL || out == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        out->data = NULL;
        out->size = 0U;
        rapidbuf_bytes_view_t view = {NULL, 0U};
        const rapidbuf_status_t status = rapidbuf_builder_finish_view(builder, &view);
        if (status != RAPIDBUF_OK)
        {
            return status;
        }

        /* FlatBufferBuilder 的内存会随 Builder 复用，返回值必须是独立副本。 */
        uint8_t *copy = static_cast<uint8_t *>(std::malloc(view.size));
        if (copy == NULL)
        {
            return RAPIDBUF_OUT_OF_MEMORY;
        }
        std::memcpy(copy, view.data, view.size);
        out->data = copy;
        out->size = view.size;
        return RAPIDBUF_OK;
    }

    RAPIDBUF_EXPORT void RAPIDBUF_CALL rapidbuf_buf_free(rapidbuf_buf_t *buffer)
    {
        if (buffer == NULL)
        {
            return;
        }
        std::free(buffer->data);
        buffer->data = NULL;
        buffer->size = 0;
    }
}
