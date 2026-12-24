#ifndef RAPIDBUF_CPP_H
#define RAPIDBUF_CPP_H

#include "../c/rapidbuf-c.h"

#if !defined(RAPIDBUF_BUILD)

/*
 * 动态 C++ 调用与原生链接使用同名接口，但只有这里经过函数表分发。
 * 函数表由 rapidbuf_loader::open 注入，同一调用模块的多个翻译单元共享此状态。
 */
namespace rapidbuf_detail
{
    inline const rapidbuf_api_t *&current_api()
    {
        static const rapidbuf_api_t *instance = NULL;
        return instance;
    }
}

/** 注入函数表；设置和清空应在工作线程启动前或退出后执行。 */
inline void rapidbuf_set_api_ptr(const rapidbuf_api_t *api)
{
    rapidbuf_detail::current_api() = api;
}

/** 清空函数表后，状态接口返回 RAPIDBUF_NOT_LOADING，void 接口不执行操作。 */
inline void rapidbuf_clear_api()
{
    rapidbuf_detail::current_api() = NULL;
}

/** 返回 C ABI 版本，尚未加载或缺少对应函数时返回 RAPIDBUF_NOT_LOADING。 */
inline uint32_t rapidbuf_get_abi_version(void)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_get_abi_version != NULL ? api->rapidbuf_get_abi_version() : RAPIDBUF_NOT_LOADING;
}

/** 返回协议版本，业务消息版本也可由外层协议独立管理。 */
inline uint32_t rapidbuf_get_proto_version(void)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_get_proto_version != NULL ? api->rapidbuf_get_proto_version() : RAPIDBUF_NOT_LOADING;
}

/** 创建 Builder 并自动打开根对象。 */
inline rapidbuf_status_t rapidbuf_builder_create(rapidbuf_builder_t **builder)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_builder_create != NULL ? api->rapidbuf_builder_create(builder) : RAPIDBUF_NOT_LOADING;
}

inline void rapidbuf_builder_destroy(rapidbuf_builder_t *builder)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    if (api != NULL && api->rapidbuf_builder_destroy != NULL)
    {
        api->rapidbuf_builder_destroy(builder);
    }
}

/** 自动关闭根对象并完成序列化，嵌套容器必须已分别调用 end。 */
inline rapidbuf_status_t rapidbuf_builder_finish(rapidbuf_builder_t *builder, rapidbuf_buf_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_builder_finish != NULL ? api->rapidbuf_builder_finish(builder, out) : RAPIDBUF_NOT_LOADING;
}

/** 自动关闭根对象并返回借用构建器内部缓冲区的只读视图（在 rapidbuf_builder_destroy 之前有效）。 */
inline rapidbuf_status_t rapidbuf_builder_finish_view(rapidbuf_builder_t *builder, rapidbuf_bytes_view_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_builder_finish_view != NULL ? api->rapidbuf_builder_finish_view(builder, out) : RAPIDBUF_NOT_LOADING;
}

inline void rapidbuf_buf_free(rapidbuf_buf_t *data)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    if (api != NULL && api->rapidbuf_buf_free != NULL)
    {
        api->rapidbuf_buf_free(data);
    }
}

/* 对象字段传真实 field_id，数组元素传 RAPIDBUF_NO_FIELD。 */
inline rapidbuf_status_t rapidbuf_object_begin(rapidbuf_builder_t *builder, uint32_t fid)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_object_begin != NULL ? api->rapidbuf_object_begin(builder, fid) : RAPIDBUF_NOT_LOADING;
}

/* 写入当前对象的标量字段，同一对象内 field_id 不可重复。 */
inline rapidbuf_status_t rapidbuf_set_obj_bool(rapidbuf_builder_t *builder, uint32_t fid, rapidbuf_bool_t v)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_set_obj_bool != NULL ? api->rapidbuf_set_obj_bool(builder, fid, v) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_set_obj_i32(rapidbuf_builder_t *builder, uint32_t fid, int32_t v)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_set_obj_i32 != NULL ? api->rapidbuf_set_obj_i32(builder, fid, v) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_set_obj_u32(rapidbuf_builder_t *builder, uint32_t fid, uint32_t v)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_set_obj_u32 != NULL ? api->rapidbuf_set_obj_u32(builder, fid, v) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_set_obj_i64(rapidbuf_builder_t *builder, uint32_t fid, int64_t v)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_set_obj_i64 != NULL ? api->rapidbuf_set_obj_i64(builder, fid, v) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_set_obj_u64(rapidbuf_builder_t *builder, uint32_t fid, uint64_t v)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_set_obj_u64 != NULL ? api->rapidbuf_set_obj_u64(builder, fid, v) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_set_obj_f32(rapidbuf_builder_t *builder, uint32_t fid, float v)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_set_obj_f32 != NULL ? api->rapidbuf_set_obj_f32(builder, fid, v) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_set_obj_f64(rapidbuf_builder_t *builder, uint32_t fid, double v)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_set_obj_f64 != NULL ? api->rapidbuf_set_obj_f64(builder, fid, v) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_set_obj_string(rapidbuf_builder_t *builder, uint32_t fid, const char *data, uint32_t size)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_set_obj_string != NULL ? api->rapidbuf_set_obj_string(builder, fid, data, size) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_set_obj_bytes(rapidbuf_builder_t *builder, uint32_t fid, const uint8_t *data, uint32_t size)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_set_obj_bytes != NULL ? api->rapidbuf_set_obj_bytes(builder, fid, data, size) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_object_end(rapidbuf_builder_t *builder)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_object_end != NULL ? api->rapidbuf_object_end(builder) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_array_begin(rapidbuf_builder_t *builder, uint32_t fid)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_array_begin != NULL ? api->rapidbuf_array_begin(builder, fid) : RAPIDBUF_NOT_LOADING;
}

/* 向当前数组追加元素，首个元素确定类型，后续元素必须一致。 */
inline rapidbuf_status_t rapidbuf_add_arr_bool(rapidbuf_builder_t *builder, rapidbuf_bool_t v)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_add_arr_bool != NULL ? api->rapidbuf_add_arr_bool(builder, v) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_add_arr_i32(rapidbuf_builder_t *builder, int32_t v)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_add_arr_i32 != NULL ? api->rapidbuf_add_arr_i32(builder, v) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_add_arr_u32(rapidbuf_builder_t *builder, uint32_t v)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_add_arr_u32 != NULL ? api->rapidbuf_add_arr_u32(builder, v) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_add_arr_i64(rapidbuf_builder_t *builder, int64_t v)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_add_arr_i64 != NULL ? api->rapidbuf_add_arr_i64(builder, v) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_add_arr_u64(rapidbuf_builder_t *builder, uint64_t v)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_add_arr_u64 != NULL ? api->rapidbuf_add_arr_u64(builder, v) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_add_arr_f32(rapidbuf_builder_t *builder, float v)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_add_arr_f32 != NULL ? api->rapidbuf_add_arr_f32(builder, v) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_add_arr_f64(rapidbuf_builder_t *builder, double v)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_add_arr_f64 != NULL ? api->rapidbuf_add_arr_f64(builder, v) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_add_arr_string(rapidbuf_builder_t *builder, const char *data, uint32_t size)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_add_arr_string != NULL ? api->rapidbuf_add_arr_string(builder, data, size) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_add_arr_bytes(rapidbuf_builder_t *builder, const uint8_t *data, uint32_t size)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_add_arr_bytes != NULL ? api->rapidbuf_add_arr_bytes(builder, data, size) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_array_end(rapidbuf_builder_t *builder)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_array_end != NULL ? api->rapidbuf_array_end(builder) : RAPIDBUF_NOT_LOADING;
}

/* 一次创建标量数组字段，输入指针只需在本次调用期间有效。 */
inline rapidbuf_status_t rapidbuf_set_bool_array(rapidbuf_builder_t *builder, uint32_t fid, const rapidbuf_bool_t *data, uint32_t count)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_set_bool_array != NULL ? api->rapidbuf_set_bool_array(builder, fid, data, count) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_set_i32_array(rapidbuf_builder_t *builder, uint32_t fid, const int32_t *data, uint32_t count)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_set_i32_array != NULL ? api->rapidbuf_set_i32_array(builder, fid, data, count) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_set_u32_array(rapidbuf_builder_t *builder, uint32_t fid, const uint32_t *data, uint32_t count)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_set_u32_array != NULL ? api->rapidbuf_set_u32_array(builder, fid, data, count) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_set_i64_array(rapidbuf_builder_t *builder, uint32_t fid, const int64_t *data, uint32_t count)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_set_i64_array != NULL ? api->rapidbuf_set_i64_array(builder, fid, data, count) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_set_u64_array(rapidbuf_builder_t *builder, uint32_t fid, const uint64_t *data, uint32_t count)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_set_u64_array != NULL ? api->rapidbuf_set_u64_array(builder, fid, data, count) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_set_f32_array(rapidbuf_builder_t *builder, uint32_t fid, const float *data, uint32_t count)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_set_f32_array != NULL ? api->rapidbuf_set_f32_array(builder, fid, data, count) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_set_f64_array(rapidbuf_builder_t *builder, uint32_t fid, const double *data, uint32_t count)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_set_f64_array != NULL ? api->rapidbuf_set_f64_array(builder, fid, data, count) : RAPIDBUF_NOT_LOADING;
}

/* Reader 借用输入缓冲区，输入必须在所有句柄和视图使用期间保持有效。 */
inline rapidbuf_status_t rapidbuf_reader_open(const uint8_t *data, uint32_t len, rapidbuf_reader_t *reader, rapidbuf_offset_t *root)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_reader_open != NULL ? api->rapidbuf_reader_open(data, len, reader, root) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_obj_has(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_bool_t *present)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_obj_has != NULL ? api->rapidbuf_obj_has(reader, obj, fid, present) : RAPIDBUF_NOT_LOADING;
}

/* 标量字段缺失时与原生 FlatBuffers 一样读取为默认值 0。 */
inline rapidbuf_status_t rapidbuf_obj_get_bool(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_bool_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_obj_get_bool != NULL ? api->rapidbuf_obj_get_bool(reader, obj, fid, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_obj_get_i32(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, int32_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_obj_get_i32 != NULL ? api->rapidbuf_obj_get_i32(reader, obj, fid, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_obj_get_u32(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, uint32_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_obj_get_u32 != NULL ? api->rapidbuf_obj_get_u32(reader, obj, fid, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_obj_get_i64(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, int64_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_obj_get_i64 != NULL ? api->rapidbuf_obj_get_i64(reader, obj, fid, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_obj_get_u64(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, uint64_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_obj_get_u64 != NULL ? api->rapidbuf_obj_get_u64(reader, obj, fid, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_obj_get_f32(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, float *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_obj_get_f32 != NULL ? api->rapidbuf_obj_get_f32(reader, obj, fid, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_obj_get_f64(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, double *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_obj_get_f64 != NULL ? api->rapidbuf_obj_get_f64(reader, obj, fid, out) : RAPIDBUF_NOT_LOADING;
}

/* 字符串、字节及数组视图均为零拷贝，调用方无需也不能单独释放。 */
inline rapidbuf_status_t rapidbuf_obj_get_string(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_str_view_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_obj_get_string != NULL ? api->rapidbuf_obj_get_string(reader, obj, fid, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_obj_get_bytes(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_bytes_view_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_obj_get_bytes != NULL ? api->rapidbuf_obj_get_bytes(reader, obj, fid, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_obj_get_object(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_offset_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_obj_get_object != NULL ? api->rapidbuf_obj_get_object(reader, obj, fid, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_obj_get_array(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_offset_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_obj_get_array != NULL ? api->rapidbuf_obj_get_array(reader, obj, fid, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_get_arr_size(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t *size)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_get_arr_size != NULL ? api->rapidbuf_get_arr_size(reader, arr, size) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_get_arr_string(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t index, rapidbuf_str_view_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_get_arr_string != NULL ? api->rapidbuf_get_arr_string(reader, arr, index, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_get_arr_bytes(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t index, rapidbuf_bytes_view_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_get_arr_bytes != NULL ? api->rapidbuf_get_arr_bytes(reader, arr, index, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_get_arr_object(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t index, rapidbuf_offset_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_get_arr_object != NULL ? api->rapidbuf_get_arr_object(reader, arr, index, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_get_arr_array(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t index, rapidbuf_offset_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_get_arr_array != NULL ? api->rapidbuf_get_arr_array(reader, arr, index, out) : RAPIDBUF_NOT_LOADING;
}

/* 标量数组类型由读写双方协议约定，Reader 不提供运行时类型查询。 */
inline rapidbuf_status_t rapidbuf_get_arr_bool_view(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_bool_view_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_get_arr_bool_view != NULL ? api->rapidbuf_get_arr_bool_view(reader, arr, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_get_arr_i32_view(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_i32_view_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_get_arr_i32_view != NULL ? api->rapidbuf_get_arr_i32_view(reader, arr, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_get_arr_u32_view(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_u32_view_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_get_arr_u32_view != NULL ? api->rapidbuf_get_arr_u32_view(reader, arr, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_get_arr_i64_view(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_i64_view_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_get_arr_i64_view != NULL ? api->rapidbuf_get_arr_i64_view(reader, arr, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_get_arr_u64_view(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_u64_view_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_get_arr_u64_view != NULL ? api->rapidbuf_get_arr_u64_view(reader, arr, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_get_arr_f32_view(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_f32_view_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_get_arr_f32_view != NULL ? api->rapidbuf_get_arr_f32_view(reader, arr, out) : RAPIDBUF_NOT_LOADING;
}

inline rapidbuf_status_t rapidbuf_get_arr_f64_view(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_f64_view_t *out)
{
    const rapidbuf_api_t *api = rapidbuf_detail::current_api();
    return api != NULL && api->rapidbuf_get_arr_f64_view != NULL ? api->rapidbuf_get_arr_f64_view(reader, arr, out) : RAPIDBUF_NOT_LOADING;
}

/** C++ 动态加载生命周期；打开成功后设置同名 inline 包装使用的函数表。 */
namespace rapidbuf_loader
{
    inline rapidbuf_status_t open(rapidbuf_library_t *library, const char *path)
    {
        const rapidbuf_status_t status = rapidbuf_open(library, path);
        if (status == RAPIDBUF_OK && rapidbuf_detail::current_api() == NULL)
        {
            rapidbuf_set_api_ptr(&library->api);
        }
        return status;
    }

    inline void close(rapidbuf_library_t *library)
    {
        if (library != NULL && rapidbuf_detail::current_api() == &library->api)
        {
            rapidbuf_clear_api();
        }
        rapidbuf_close(library);
    }

    inline rapidbuf_bool_t is_loaded(const rapidbuf_library_t *library)
    {
        return rapidbuf_is_loaded(library);
    }
}
#endif

#endif
