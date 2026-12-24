#include "rapidbuf.h"
#include "detail.h"

namespace rapidbuf_detail
{
    /* -------------------------------------------------------------------------
     * 句柄编码
     *
     * 容器句柄最高位区分数组与对象（缓冲区大小上限 < 2 GiB）：
     * - 对象句柄：table 在缓冲区中的字节偏移（>= 4）
     * - 数组句柄：vector 在缓冲区中的字节偏移 | kArrayHandleFlag
     * ----------------------------------------------------------------------- */

    constexpr rapidbuf_offset_t kArrayHandleFlag = 0x80000000U;

    /* -------------------------------------------------------------------------
     * 边界、句柄与表结构校验
     * ----------------------------------------------------------------------- */

    /** 无溢出区间校验：判断 [offset, offset + length) 完全落在 [0, size) 内。 */
    inline bool check_bounds(uint32_t size, uint64_t offset, uint64_t length)
    {
        return offset <= size && length <= size - offset;
    }

    /** 校验指定偏移处的 table 头部、vtable 偏移及其声明的 vtable/object 范围合法。 */
    inline bool verify_table_at(const uint8_t *data, uint32_t size, uint32_t table_offset)
    {
        if (!check_bounds(size, table_offset, sizeof(flatbuffers::soffset_t)))
        {
            return false;
        }
        const int32_t vtable_rel = flatbuffers::ReadScalar<flatbuffers::soffset_t>(data + table_offset);
        const int64_t vtable_pos = static_cast<int64_t>(table_offset) - static_cast<int64_t>(vtable_rel);
        if (vtable_pos < 0 || !check_bounds(size, static_cast<uint64_t>(vtable_pos), 4U))
        {
            return false;
        }
        const uint16_t vtable_size = flatbuffers::ReadScalar<flatbuffers::voffset_t>(data + vtable_pos);
        const uint16_t object_size = flatbuffers::ReadScalar<flatbuffers::voffset_t>(data + vtable_pos + 2);
        if (vtable_size < 4U || (vtable_size & 1U) != 0U || object_size < 4U)
        {
            return false;
        }
        return check_bounds(size, static_cast<uint64_t>(vtable_pos), vtable_size) &&
               check_bounds(size, table_offset, object_size);
    }

    /** 解析并验证根 table 偏移。 */
    inline bool root_table_offset(const uint8_t *data, uint32_t len, uint32_t *out_offset)
    {
        if (data == NULL || len < sizeof(flatbuffers::uoffset_t) || len > kMaxBufferSize)
        {
            return false;
        }
        const uint32_t root_offset = flatbuffers::ReadScalar<flatbuffers::uoffset_t>(data);
        if (root_offset < sizeof(flatbuffers::uoffset_t) || !verify_table_at(data, len, root_offset))
        {
            return false;
        }
        *out_offset = root_offset;
        return true;
    }

    /** 解码对象句柄并检查基础偏移范围。 */
    inline bool reader_object_offset(const rapidbuf_reader_t &reader, rapidbuf_offset_t handle, uint32_t *out_offset)
    {
        if (reader.data == NULL || reader.size < 8U || reader.size > kMaxBufferSize ||
            (handle & kArrayHandleFlag) != 0U)
        {
            return false;
        }
        if (handle < sizeof(flatbuffers::uoffset_t) || handle > reader.size - sizeof(flatbuffers::uoffset_t))
        {
            return false;
        }
        *out_offset = handle;
        return true;
    }

    /** 解码数组句柄并检查基础偏移范围。 */
    inline bool reader_array_offset(const rapidbuf_reader_t &reader, rapidbuf_offset_t handle, uint32_t *out_offset)
    {
        if (reader.data == NULL || reader.size < 8U || reader.size > kMaxBufferSize ||
            (handle & kArrayHandleFlag) == 0U)
        {
            return false;
        }
        const uint32_t offset = handle ^ kArrayHandleFlag;
        if (offset < sizeof(flatbuffers::uoffset_t) || offset > reader.size - sizeof(flatbuffers::uoffset_t))
        {
            return false;
        }
        *out_offset = offset;
        return true;
    }

    /** 查找对象字段在 table 内的绝对偏移并验证内联边界；未写入或超出 vtable 时返回 out_field_pos = 0。 */
    inline rapidbuf_status_t field_offset(const rapidbuf_reader_t &reader, rapidbuf_offset_t object,
                                          uint32_t field_id, uint32_t min_width,
                                          uint32_t *out_field_pos)
    {
        uint32_t table_offset = 0;
        if (!reader_object_offset(reader, object, &table_offset))
        {
            return RAPIDBUF_INVALID_HANDLE;
        }
        const flatbuffers::voffset_t slot = field_slot(field_id);
        if (slot == 0)
        {
            return RAPIDBUF_OUT_OF_RANGE;
        }
        const int32_t vtable_rel = flatbuffers::ReadScalar<flatbuffers::soffset_t>(reader.data + table_offset);
        const int64_t vtable_pos = static_cast<int64_t>(table_offset) - static_cast<int64_t>(vtable_rel);
        if (vtable_pos < 0 || !check_bounds(reader.size, static_cast<uint64_t>(vtable_pos), 4U))
        {
            return RAPIDBUF_INVALID_BUFFER;
        }
        const uint16_t vtable_size = flatbuffers::ReadScalar<flatbuffers::voffset_t>(reader.data + vtable_pos);
        const uint16_t object_size = flatbuffers::ReadScalar<flatbuffers::voffset_t>(reader.data + vtable_pos + 2);
        if (vtable_size < 4U || (vtable_size & 1U) != 0U || object_size < 4U)
        {
            return RAPIDBUF_INVALID_BUFFER;
        }
        if (slot >= vtable_size)
        {
            *out_field_pos = 0;
            return RAPIDBUF_OK;
        }
        if (!check_bounds(reader.size, static_cast<uint64_t>(vtable_pos) + slot, 2U))
        {
            return RAPIDBUF_INVALID_BUFFER;
        }
        const uint16_t field_rel = flatbuffers::ReadScalar<flatbuffers::voffset_t>(reader.data + vtable_pos + slot);
        if (field_rel == 0U)
        {
            *out_field_pos = 0;
            return RAPIDBUF_OK;
        }
        if (field_rel < sizeof(flatbuffers::soffset_t) ||
            static_cast<uint32_t>(field_rel) + min_width > object_size)
        {
            return RAPIDBUF_INVALID_BUFFER;
        }
        const uint64_t pos = static_cast<uint64_t>(table_offset) + field_rel;
        if (!check_bounds(reader.size, pos, min_width))
        {
            return RAPIDBUF_INVALID_BUFFER;
        }
        *out_field_pos = static_cast<uint32_t>(pos);
        return RAPIDBUF_OK;
    }

    /** 解析 offset_pos 处的 FlatBuffers uoffset_t 相对偏移，并验证目标至少有 min_target_bytes 可读。 */
    inline rapidbuf_status_t resolve_indirect(const rapidbuf_reader_t &reader, uint64_t offset_pos,
                                              uint32_t min_target_bytes, uint32_t *out_target)
    {
        if (!check_bounds(reader.size, offset_pos, sizeof(flatbuffers::uoffset_t)))
        {
            return RAPIDBUF_INVALID_BUFFER;
        }
        const uint32_t rel = flatbuffers::ReadScalar<flatbuffers::uoffset_t>(reader.data + offset_pos);
        if (rel == 0)
        {
            return RAPIDBUF_INVALID_BUFFER;
        }
        const uint64_t target = offset_pos + rel;
        if (!check_bounds(reader.size, target, min_target_bytes))
        {
            return RAPIDBUF_INVALID_BUFFER;
        }
        *out_target = static_cast<uint32_t>(target);
        return RAPIDBUF_OK;
    }

    /**
     * 解析位于 offset_pos 的嵌套对象或数组句柄：
     * - 对象：校验目标 table 结构，返回字节偏移。
     * - 数组：句柄不携带元素类型，此处先按最小元素宽度（1 字节）校验长度下界，
     *   具体类型宽度校验在读取视图或索引元素时执行。
     */
    inline rapidbuf_status_t resolve_container_at(const rapidbuf_reader_t &reader, uint64_t offset_pos,
                                                  bool is_array, rapidbuf_offset_t *out)
    {
        uint32_t target = 0;
        const rapidbuf_status_t ind_status =
            resolve_indirect(reader, offset_pos, sizeof(flatbuffers::uoffset_t), &target);
        if (ind_status != RAPIDBUF_OK)
        {
            return ind_status;
        }
        if (!is_array)
        {
            if (!verify_table_at(reader.data, reader.size, target))
            {
                return RAPIDBUF_INVALID_BUFFER;
            }
            *out = target;
            return RAPIDBUF_OK;
        }
        const uint32_t count = flatbuffers::ReadScalar<flatbuffers::uoffset_t>(reader.data + target);
        if (!check_bounds(reader.size, static_cast<uint64_t>(target) + sizeof(flatbuffers::uoffset_t), count))
        {
            return RAPIDBUF_INVALID_BUFFER;
        }
        *out = target | kArrayHandleFlag;
        return RAPIDBUF_OK;
    }

    /* -------------------------------------------------------------------------
     * 字段与数组读取辅助
     * ----------------------------------------------------------------------- */

    template <typename T>
    inline rapidbuf_status_t object_get_scalar(const rapidbuf_reader_t &reader, rapidbuf_offset_t object,
                                               uint32_t field_id, T *out)
    {
        if (out == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        *out = T{};
        uint32_t pos = 0;
        const rapidbuf_status_t status =
            field_offset(reader, object, field_id, static_cast<uint32_t>(sizeof(T)), &pos);
        if (status != RAPIDBUF_OK || pos == 0U)
        {
            return status;
        }
        *out = flatbuffers::ReadScalar<T>(reader.data + pos);
        return RAPIDBUF_OK;
    }

    inline rapidbuf_status_t read_string_at(const rapidbuf_reader_t &reader, uint64_t offset_pos,
                                            rapidbuf_str_view_t *out)
    {
        uint32_t str_pos = 0;
        const rapidbuf_status_t status = resolve_indirect(reader, offset_pos, sizeof(flatbuffers::uoffset_t), &str_pos);
        if (status != RAPIDBUF_OK)
        {
            return status;
        }
        const uint32_t len = flatbuffers::ReadScalar<flatbuffers::uoffset_t>(reader.data + str_pos);
        const uint64_t data_pos = static_cast<uint64_t>(str_pos) + sizeof(flatbuffers::uoffset_t);
        /* FlatBuffers 字符串以 NUL 结尾，校验 len + 1 字节及终止符。 */
        if (!check_bounds(reader.size, data_pos, static_cast<uint64_t>(len) + 1U) ||
            reader.data[data_pos + len] != 0U)
        {
            return RAPIDBUF_INVALID_BUFFER;
        }
        out->data = reinterpret_cast<const char *>(reader.data + data_pos);
        out->size = len;
        return RAPIDBUF_OK;
    }

    inline rapidbuf_status_t read_bytes_at(const rapidbuf_reader_t &reader, uint64_t offset_pos,
                                           rapidbuf_bytes_view_t *out)
    {
        uint32_t vec_pos = 0;
        const rapidbuf_status_t status = resolve_indirect(reader, offset_pos, sizeof(flatbuffers::uoffset_t), &vec_pos);
        if (status != RAPIDBUF_OK)
        {
            return status;
        }
        const uint32_t len = flatbuffers::ReadScalar<flatbuffers::uoffset_t>(reader.data + vec_pos);
        const uint64_t data_pos = static_cast<uint64_t>(vec_pos) + sizeof(flatbuffers::uoffset_t);
        if (!check_bounds(reader.size, data_pos, len))
        {
            return RAPIDBUF_INVALID_BUFFER;
        }
        out->data = len == 0U ? NULL : (reader.data + data_pos);
        out->size = len;
        return RAPIDBUF_OK;
    }

    /** 定位偏移数组（string/bytes/object/array）中第 index 个元素偏移槽的位置。 */
    inline rapidbuf_status_t array_element_offset_pos(const rapidbuf_reader_t &reader, rapidbuf_offset_t handle,
                                                      uint32_t index, uint64_t *out_offset_pos)
    {
        uint32_t array_pos = 0;
        if (!reader_array_offset(reader, handle, &array_pos))
        {
            return RAPIDBUF_INVALID_HANDLE;
        }
        const uint32_t count = flatbuffers::ReadScalar<flatbuffers::uoffset_t>(reader.data + array_pos);
        const uint64_t data_pos = static_cast<uint64_t>(array_pos) + sizeof(flatbuffers::uoffset_t);
        if (!check_bounds(reader.size, data_pos, static_cast<uint64_t>(count) * sizeof(flatbuffers::uoffset_t)))
        {
            return RAPIDBUF_INVALID_BUFFER;
        }
        if (index >= count)
        {
            return RAPIDBUF_OUT_OF_RANGE;
        }
        *out_offset_pos = data_pos + static_cast<uint64_t>(index) * sizeof(flatbuffers::uoffset_t);
        return RAPIDBUF_OK;
    }

    /** 读取对象中的字符串或字节视图字段。 */
    template <typename View, rapidbuf_status_t (*ReadAt)(const rapidbuf_reader_t &, uint64_t, View *)>
    inline rapidbuf_status_t object_get_view_field(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj,
                                                   uint32_t fid, View *out)
    {
        if (reader == NULL || out == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        out->data = NULL;
        out->size = 0;
        uint32_t offset_pos = 0;
        const rapidbuf_status_t status =
            field_offset(*reader, obj, fid, static_cast<uint32_t>(sizeof(flatbuffers::uoffset_t)), &offset_pos);
        if (status != RAPIDBUF_OK)
        {
            return status;
        }
        if (offset_pos == 0U)
        {
            return RAPIDBUF_FIELD_MISSING;
        }
        return ReadAt(*reader, offset_pos, out);
    }

    /** 读取数组中的字符串或字节视图元素。 */
    template <typename View, rapidbuf_status_t (*ReadAt)(const rapidbuf_reader_t &, uint64_t, View *)>
    inline rapidbuf_status_t array_get_view_elem(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr,
                                                 uint32_t index, View *out)
    {
        if (reader == NULL || out == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        out->data = NULL;
        out->size = 0;
        uint64_t offset_pos = 0;
        const rapidbuf_status_t status = array_element_offset_pos(*reader, arr, index, &offset_pos);
        if (status != RAPIDBUF_OK)
        {
            return status;
        }
        return ReadAt(*reader, offset_pos, out);
    }

    inline rapidbuf_status_t object_get_container(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj,
                                                  uint32_t fid, bool is_array, rapidbuf_offset_t *out)
    {
        if (reader == NULL || out == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        *out = 0;
        uint32_t offset_pos = 0;
        const rapidbuf_status_t status =
            field_offset(*reader, obj, fid, static_cast<uint32_t>(sizeof(flatbuffers::uoffset_t)), &offset_pos);
        if (status != RAPIDBUF_OK)
        {
            return status;
        }
        if (offset_pos == 0U)
        {
            return RAPIDBUF_FIELD_MISSING;
        }
        return resolve_container_at(*reader, offset_pos, is_array, out);
    }

    inline rapidbuf_status_t array_get_container(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr,
                                                 uint32_t index, bool is_array, rapidbuf_offset_t *out)
    {
        if (reader == NULL || out == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        *out = 0;
        uint64_t offset_pos = 0;
        const rapidbuf_status_t status = array_element_offset_pos(*reader, arr, index, &offset_pos);
        if (status != RAPIDBUF_OK)
        {
            return status;
        }
        return resolve_container_at(*reader, offset_pos, is_array, out);
    }

    /** 返回标量数组的零拷贝视图指针与元素个数。 */
    template <typename T>
    inline rapidbuf_status_t reader_get_view(const rapidbuf_reader_t *reader, rapidbuf_offset_t handle,
                                             const T **data, uint32_t *count)
    {
        if (data == NULL || count == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        *data = NULL;
        *count = 0;
        if (reader == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        uint32_t array_pos = 0;
        if (!reader_array_offset(*reader, handle, &array_pos))
        {
            return RAPIDBUF_INVALID_HANDLE;
        }
        const uint32_t elem_count = flatbuffers::ReadScalar<flatbuffers::uoffset_t>(reader->data + array_pos);
        const uint64_t data_pos = static_cast<uint64_t>(array_pos) + sizeof(flatbuffers::uoffset_t);
        if (!check_bounds(reader->size, data_pos, static_cast<uint64_t>(elem_count) * sizeof(T)))
        {
            return RAPIDBUF_INVALID_BUFFER;
        }
        *count = elem_count;
        *data = elem_count == 0U ? NULL : reinterpret_cast<const T *>(reader->data + data_pos);
        return RAPIDBUF_OK;
    }
} // namespace rapidbuf_detail

/* -----------------------------------------------------------------------------
 * 公开 C ABI 导出
 * --------------------------------------------------------------------------- */

extern "C"
{
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_reader_open(
        const uint8_t *data, uint32_t len, rapidbuf_reader_t *reader, rapidbuf_offset_t *root)
    {
        if (reader == NULL || root == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        reader->data = NULL;
        reader->size = 0;
        *root = 0;
        if (data == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        uint32_t root_offset = 0;
        if (!rapidbuf_detail::root_table_offset(data, len, &root_offset))
        {
            return RAPIDBUF_INVALID_BUFFER;
        }
        reader->data = data;
        reader->size = len;
        *root = root_offset;
        return RAPIDBUF_OK;
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_has(
        const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid,
        rapidbuf_bool_t *present)
    {
        if (reader == NULL || present == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        *present = RAPIDBUF_FALSE;
        uint32_t field_pos = 0;
        const rapidbuf_status_t status =
            rapidbuf_detail::field_offset(*reader, obj, fid, 1U, &field_pos);
        if (status == RAPIDBUF_OK && field_pos != 0U)
        {
            *present = RAPIDBUF_TRUE;
        }
        return status;
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_get_bool(
        const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid,
        rapidbuf_bool_t *out)
    {
        if (reader == NULL || out == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        uint8_t raw = 0;
        const rapidbuf_status_t status = rapidbuf_detail::object_get_scalar(*reader, obj, fid, &raw);
        *out = (status == RAPIDBUF_OK && raw != 0U) ? RAPIDBUF_TRUE : RAPIDBUF_FALSE;
        return status;
    }

#define RAPIDBUF_DEF_OBJ_GET(NAME, C_TYPE)                                       \
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL NAME(                        \
        const rapidbuf_reader_t *reader, rapidbuf_offset_t obj,                  \
        uint32_t fid, C_TYPE *out)                                               \
    {                                                                            \
        return reader == NULL                                                    \
                   ? RAPIDBUF_INVALID_ARGUMENT                                   \
                   : rapidbuf_detail::object_get_scalar(*reader, obj, fid, out); \
    }
    RAPIDBUF_DEF_OBJ_GET(rapidbuf_obj_get_i32, int32_t)
    RAPIDBUF_DEF_OBJ_GET(rapidbuf_obj_get_u32, uint32_t)
    RAPIDBUF_DEF_OBJ_GET(rapidbuf_obj_get_i64, int64_t)
    RAPIDBUF_DEF_OBJ_GET(rapidbuf_obj_get_u64, uint64_t)
    RAPIDBUF_DEF_OBJ_GET(rapidbuf_obj_get_f32, float)
    RAPIDBUF_DEF_OBJ_GET(rapidbuf_obj_get_f64, double)
#undef RAPIDBUF_DEF_OBJ_GET

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_get_string(
        const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid,
        rapidbuf_str_view_t *out)
    {
        return rapidbuf_detail::object_get_view_field<rapidbuf_str_view_t, rapidbuf_detail::read_string_at>(
            reader, obj, fid, out);
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_get_bytes(
        const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid,
        rapidbuf_bytes_view_t *out)
    {
        return rapidbuf_detail::object_get_view_field<rapidbuf_bytes_view_t, rapidbuf_detail::read_bytes_at>(
            reader, obj, fid, out);
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_get_object(
        const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid,
        rapidbuf_offset_t *out)
    {
        return rapidbuf_detail::object_get_container(reader, obj, fid, false, out);
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_get_array(
        const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid,
        rapidbuf_offset_t *out)
    {
        return rapidbuf_detail::object_get_container(reader, obj, fid, true, out);
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_size(
        const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t *size)
    {
        if (reader == NULL || size == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        *size = 0;
        uint32_t array_pos = 0;
        if (!rapidbuf_detail::reader_array_offset(*reader, arr, &array_pos))
        {
            return RAPIDBUF_INVALID_HANDLE;
        }
        const uint32_t count = flatbuffers::ReadScalar<flatbuffers::uoffset_t>(reader->data + array_pos);
        if (!rapidbuf_detail::check_bounds(reader->size,
                                           static_cast<uint64_t>(array_pos) + sizeof(flatbuffers::uoffset_t),
                                           count))
        {
            return RAPIDBUF_INVALID_BUFFER;
        }
        *size = count;
        return RAPIDBUF_OK;
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_string(
        const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t index,
        rapidbuf_str_view_t *out)
    {
        return rapidbuf_detail::array_get_view_elem<rapidbuf_str_view_t, rapidbuf_detail::read_string_at>(
            reader, arr, index, out);
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_bytes(
        const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t index,
        rapidbuf_bytes_view_t *out)
    {
        return rapidbuf_detail::array_get_view_elem<rapidbuf_bytes_view_t, rapidbuf_detail::read_bytes_at>(
            reader, arr, index, out);
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_object(
        const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t index,
        rapidbuf_offset_t *out)
    {
        return rapidbuf_detail::array_get_container(reader, arr, index, false, out);
    }

    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_array(
        const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t index,
        rapidbuf_offset_t *out)
    {
        return rapidbuf_detail::array_get_container(reader, arr, index, true, out);
    }

#define RAPIDBUF_DEF_VIEW(NAME, VIEW_TYPE)                                             \
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL NAME(                              \
        const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, VIEW_TYPE *out)        \
    {                                                                                  \
        if (out == NULL)                                                               \
        {                                                                              \
            return RAPIDBUF_INVALID_ARGUMENT;                                          \
        }                                                                              \
        return rapidbuf_detail::reader_get_view(reader, arr, &out->data, &out->count); \
    }
    RAPIDBUF_DEF_VIEW(rapidbuf_get_arr_bool_view, rapidbuf_bool_view_t)
    RAPIDBUF_DEF_VIEW(rapidbuf_get_arr_i32_view, rapidbuf_i32_view_t)
    RAPIDBUF_DEF_VIEW(rapidbuf_get_arr_u32_view, rapidbuf_u32_view_t)
    RAPIDBUF_DEF_VIEW(rapidbuf_get_arr_i64_view, rapidbuf_i64_view_t)
    RAPIDBUF_DEF_VIEW(rapidbuf_get_arr_u64_view, rapidbuf_u64_view_t)
    RAPIDBUF_DEF_VIEW(rapidbuf_get_arr_f32_view, rapidbuf_f32_view_t)
    RAPIDBUF_DEF_VIEW(rapidbuf_get_arr_f64_view, rapidbuf_f64_view_t)
#undef RAPIDBUF_DEF_VIEW
}
