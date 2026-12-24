#ifndef RAPIDBUF_H
#define RAPIDBUF_H

#include <stdint.h>

/* 公开 ABI 只使用 C 类型，调用方无需链接 C++ 运行时或包含 FlatBuffers 头文件。 */

#ifdef __cplusplus
extern "C"
{
#endif

/* 动态加载不声明 dllimport，同名 inline 包装由 rapidbuf-cpp.h 提供。 */
#if defined(RAPIDBUF_STATIC) || !defined(RAPIDBUF_BUILD)
#define RAPIDBUF_EXPORT
#elif defined(_WIN32) && defined(RAPIDBUF_IMPLEMENTATION)
#define RAPIDBUF_EXPORT __declspec(dllexport)
#elif defined(_WIN32)
#define RAPIDBUF_EXPORT __declspec(dllimport)
#elif defined(__GNUC__)
#define RAPIDBUF_EXPORT __attribute__((visibility("default")))
#else
#define RAPIDBUF_EXPORT
#endif

#if defined(_WIN32)
#define RAPIDBUF_CALL __cdecl
#else
#define RAPIDBUF_CALL
#endif

    /** 固定为 1 字节，非零输入在写入时归一化为 RAPIDBUF_TRUE。 */
    typedef uint8_t rapidbuf_bool_t;
    enum
    {
        RAPIDBUF_FALSE = 0,
        RAPIDBUF_TRUE = 1
    };

    /** 对象或数组句柄，0 表示无效；句柄只能在创建它的 Reader 上使用。 */
    typedef uint32_t rapidbuf_offset_t;

    /** 嵌套容器作为数组元素时使用；对象字段必须使用真实 field_id。 */
#define RAPIDBUF_NO_FIELD ((uint32_t)0xffffffffU)

    /** 跨语言错误统一使用固定宽度状态码，不抛出异常。 */
    typedef int32_t rapidbuf_status_t;
    enum
    {
        RAPIDBUF_OK = 0,
        RAPIDBUF_INVALID_ARGUMENT = 1,
        RAPIDBUF_INVALID_BUFFER = 2,
        RAPIDBUF_FIELD_MISSING = 3,
        RAPIDBUF_TYPE_MISMATCH = 4,
        RAPIDBUF_OUT_OF_RANGE = 5,
        RAPIDBUF_INVALID_HANDLE = 6,
        RAPIDBUF_INVALID_STATE = 7,
        RAPIDBUF_BUFFER_TOO_SMALL = 8,
        RAPIDBUF_OUT_OF_MEMORY = 9,
        RAPIDBUF_INCOMPLETE = 10,
        RAPIDBUF_NOT_LOADING = 11,
        RAPIDBUF_ABI_MISMATCH = 12
    };

    /** UTF-8 字符串视图，data 按 size 解释，不保证以 NUL 结尾。 */
    typedef struct rapidbuf_str_view
    {
        const char *data;
        uint32_t size;
    } rapidbuf_str_view_t;

    /** 字节视图，data 借用 Reader 的输入缓冲区，有效长度为 size。 */
    typedef struct rapidbuf_bytes_view
    {
        const uint8_t *data;
        uint32_t size;
    } rapidbuf_bytes_view_t;

    /* 标量数组视图均借用 Reader 的输入缓冲区，调用方无需释放。 */
    typedef struct rapidbuf_bool_view
    {
        const rapidbuf_bool_t *data;
        uint32_t count;
    } rapidbuf_bool_view_t;
    typedef struct rapidbuf_i32_view
    {
        const int32_t *data;
        uint32_t count;
    } rapidbuf_i32_view_t;
    typedef struct rapidbuf_u32_view
    {
        const uint32_t *data;
        uint32_t count;
    } rapidbuf_u32_view_t;
    typedef struct rapidbuf_i64_view
    {
        const int64_t *data;
        uint32_t count;
    } rapidbuf_i64_view_t;
    typedef struct rapidbuf_u64_view
    {
        const uint64_t *data;
        uint32_t count;
    } rapidbuf_u64_view_t;
    typedef struct rapidbuf_f32_view
    {
        const float *data;
        uint32_t count;
    } rapidbuf_f32_view_t;
    typedef struct rapidbuf_f64_view
    {
        const double *data;
        uint32_t count;
    } rapidbuf_f64_view_t;

    /** 独立拥有的序列化结果，必须使用 rapidbuf_buf_free 释放。 */
    typedef struct rapidbuf_buf
    {
        uint8_t *data;
        uint32_t size;
    } rapidbuf_buf_t;

    /** 不透明构建器；创建后自动打开根对象。 */
    typedef struct rapidbuf_builder rapidbuf_builder_t;

    /*
     * Reader 不拥有输入；输入缓冲区在 Reader 及其派生句柄、视图使用期间
     * 必须保持有效且内容不变。
     */
    typedef struct rapidbuf_reader
    {
        const uint8_t *data;
        uint32_t size;
    } rapidbuf_reader_t;

    /** 公开 C ABI 版本。 */
    RAPIDBUF_EXPORT uint32_t RAPIDBUF_CALL rapidbuf_get_abi_version(void);

    /** 协议版本。 */
    RAPIDBUF_EXPORT uint32_t RAPIDBUF_CALL rapidbuf_get_proto_version(void);

    /** 创建构建器并自动打开根对象；用完后调用 rapidbuf_builder_destroy。 */
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_builder_create(rapidbuf_builder_t **builder);

    /** 销毁构建器；不会释放此前 rapidbuf_builder_finish 返回的结果。 */
    RAPIDBUF_EXPORT void RAPIDBUF_CALL rapidbuf_builder_destroy(rapidbuf_builder_t *builder);

    /** 自动关闭根对象并完成序列化；嵌套对象和数组必须已分别调用 end。 */
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_builder_finish(rapidbuf_builder_t *builder, rapidbuf_buf_t *out);

    /** 自动关闭根对象并完成序列化，返回借用构建器内部缓冲区的只读视图（无需 rapidbuf_buf_free，在 rapidbuf_builder_destroy 之前有效）。 */
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_builder_finish_view(rapidbuf_builder_t *builder, rapidbuf_bytes_view_t *out);

    /** 释放构建结果并将 data/size 清零。 */
    RAPIDBUF_EXPORT void RAPIDBUF_CALL rapidbuf_buf_free(rapidbuf_buf_t *data);

    /** 打开嵌套对象；作为对象字段时传 field_id，作为数组元素时传 RAPIDBUF_NO_FIELD。 */
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_object_begin(rapidbuf_builder_t *builder, uint32_t fid);

    /* 写入当前对象。有效 field_id 为 0-32764，同一对象内不可重复。 */
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_obj_bool(rapidbuf_builder_t *builder, uint32_t fid, rapidbuf_bool_t v);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_obj_i32(rapidbuf_builder_t *builder, uint32_t fid, int32_t v);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_obj_u32(rapidbuf_builder_t *builder, uint32_t fid, uint32_t v);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_obj_i64(rapidbuf_builder_t *builder, uint32_t fid, int64_t v);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_obj_u64(rapidbuf_builder_t *builder, uint32_t fid, uint64_t v);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_obj_f32(rapidbuf_builder_t *builder, uint32_t fid, float v);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_obj_f64(rapidbuf_builder_t *builder, uint32_t fid, double v);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_obj_string(rapidbuf_builder_t *builder, uint32_t fid, const char *data, uint32_t size);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_obj_bytes(rapidbuf_builder_t *builder, uint32_t fid, const uint8_t *data, uint32_t size);

    /** 关闭当前嵌套对象；根对象由 rapidbuf_builder_finish 自动关闭。 */
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_object_end(rapidbuf_builder_t *builder);

    /** 打开嵌套数组；字段规则与 rapidbuf_object_begin 相同。 */
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_array_begin(rapidbuf_builder_t *builder, uint32_t fid);

    /* 追加当前数组的元素；首个元素确定类型，后续元素必须一致。 */
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_add_arr_bool(rapidbuf_builder_t *builder, rapidbuf_bool_t v);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_add_arr_i32(rapidbuf_builder_t *builder, int32_t v);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_add_arr_u32(rapidbuf_builder_t *builder, uint32_t v);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_add_arr_i64(rapidbuf_builder_t *builder, int64_t v);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_add_arr_u64(rapidbuf_builder_t *builder, uint64_t v);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_add_arr_f32(rapidbuf_builder_t *builder, float v);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_add_arr_f64(rapidbuf_builder_t *builder, double v);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_add_arr_string(rapidbuf_builder_t *builder, const char *data, uint32_t size);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_add_arr_bytes(rapidbuf_builder_t *builder, const uint8_t *data, uint32_t size);

    /** 关闭当前数组并挂回父容器。 */
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_array_end(rapidbuf_builder_t *builder);

    /** 一次创建并填充当前对象的标量数组字段，减少跨语言调用。 */
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_bool_array(rapidbuf_builder_t *builder, uint32_t fid, const rapidbuf_bool_t *data, uint32_t count);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_i32_array(rapidbuf_builder_t *builder, uint32_t fid, const int32_t *data, uint32_t count);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_u32_array(rapidbuf_builder_t *builder, uint32_t fid, const uint32_t *data, uint32_t count);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_i64_array(rapidbuf_builder_t *builder, uint32_t fid, const int64_t *data, uint32_t count);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_u64_array(rapidbuf_builder_t *builder, uint32_t fid, const uint64_t *data, uint32_t count);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_f32_array(rapidbuf_builder_t *builder, uint32_t fid, const float *data, uint32_t count);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_set_f64_array(rapidbuf_builder_t *builder, uint32_t fid, const double *data, uint32_t count);

    /* ---------------------------------------------------------------------------
     * 读取 API
     * 对象/数组句柄为 Reader 内部偏移，视图借用输入数据，调用方无需释放。
     * ------------------------------------------------------------------------- */

    /** 打开只读 Reader，验证根 table 结构并返回根对象；建议输入缓冲区按 8 字节对齐以便零拷贝数值数组视图安全访问。 */
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_reader_open(const uint8_t *data, uint32_t len, rapidbuf_reader_t *reader, rapidbuf_offset_t *root);

    /** 查询字段是否实际写入；显式写入的标量（含 0 / false）均返回 RAPIDBUF_TRUE，仅未写入字段返回 RAPIDBUF_FALSE。 */
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_has(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_bool_t *present);

    /* 按约定类型直接读取；标量缺失时与原生 FlatBuffers 一样返回默认值 0。 */
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_get_bool(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_bool_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_get_i32(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, int32_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_get_u32(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, uint32_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_get_i64(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, int64_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_get_u64(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, uint64_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_get_f32(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, float *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_get_f64(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, double *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_get_string(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_str_view_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_get_bytes(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_bytes_view_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_get_object(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_offset_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_obj_get_array(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_offset_t *out);

    /** 查询原生 vector 长度；元素类型由调用方约定。 */
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_size(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t *size);

    /** 变长元素和嵌套容器逐项读取，返回的视图/句柄借用输入缓冲区。 */
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_string(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t index, rapidbuf_str_view_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_bytes(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t index, rapidbuf_bytes_view_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_object(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t index, rapidbuf_offset_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_array(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t index, rapidbuf_offset_t *out);

    /** 返回标量数组的零拷贝视图。 */
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_bool_view(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_bool_view_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_i32_view(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_i32_view_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_u32_view(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_u32_view_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_i64_view(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_i64_view_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_u64_view(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_u64_view_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_f32_view(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_f32_view_t *out);
    RAPIDBUF_EXPORT rapidbuf_status_t RAPIDBUF_CALL rapidbuf_get_arr_f64_view(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_f64_view_t *out);

#ifdef __cplusplus
}
#endif

#endif
