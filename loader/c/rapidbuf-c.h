#ifndef RAPIDBUF_C_H
#define RAPIDBUF_C_H

#if defined(__has_include)
#if __has_include("rapidbuf.h")
#include "rapidbuf.h"
#else
#include "../../include/rapidbuf.h"
#endif
#else
#include "../../include/rapidbuf.h"
#endif

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#ifdef __cplusplus
extern "C"
{
#endif

    /*
     * 动态加载器持有的函数表，不属于 DLL 的导出 ABI。
     * 纯 C 通过成员调用，C++ 适配层复用同一张函数表。
     * 新增导出时，需要同步添加 API 成员、C++ 包装和绑定表项。
     */
    typedef struct rapidbuf_api
    {
        uint32_t(RAPIDBUF_CALL *rapidbuf_get_abi_version)(void);
        uint32_t(RAPIDBUF_CALL *rapidbuf_get_proto_version)(void);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_builder_create)(rapidbuf_builder_t **builder);
        void(RAPIDBUF_CALL *rapidbuf_builder_destroy)(rapidbuf_builder_t *builder);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_builder_finish)(rapidbuf_builder_t *builder, rapidbuf_buf_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_builder_finish_view)(rapidbuf_builder_t *builder, rapidbuf_bytes_view_t *out);
        void(RAPIDBUF_CALL *rapidbuf_buf_free)(rapidbuf_buf_t *buffer);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_object_begin)(rapidbuf_builder_t *builder, uint32_t fid);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_object_end)(rapidbuf_builder_t *builder);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_array_begin)(rapidbuf_builder_t *builder, uint32_t fid);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_array_end)(rapidbuf_builder_t *builder);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_set_obj_bool)(rapidbuf_builder_t *builder, uint32_t fid, rapidbuf_bool_t value);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_add_arr_bool)(rapidbuf_builder_t *builder, rapidbuf_bool_t value);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_set_bool_array)(rapidbuf_builder_t *builder, uint32_t fid, const rapidbuf_bool_t *data, uint32_t count);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_set_obj_i32)(rapidbuf_builder_t *builder, uint32_t fid, int32_t value);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_add_arr_i32)(rapidbuf_builder_t *builder, int32_t value);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_set_i32_array)(rapidbuf_builder_t *builder, uint32_t fid, const int32_t *data, uint32_t count);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_set_obj_u32)(rapidbuf_builder_t *builder, uint32_t fid, uint32_t value);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_add_arr_u32)(rapidbuf_builder_t *builder, uint32_t value);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_set_u32_array)(rapidbuf_builder_t *builder, uint32_t fid, const uint32_t *data, uint32_t count);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_set_obj_i64)(rapidbuf_builder_t *builder, uint32_t fid, int64_t value);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_add_arr_i64)(rapidbuf_builder_t *builder, int64_t value);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_set_i64_array)(rapidbuf_builder_t *builder, uint32_t fid, const int64_t *data, uint32_t count);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_set_obj_u64)(rapidbuf_builder_t *builder, uint32_t fid, uint64_t value);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_add_arr_u64)(rapidbuf_builder_t *builder, uint64_t value);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_set_u64_array)(rapidbuf_builder_t *builder, uint32_t fid, const uint64_t *data, uint32_t count);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_set_obj_f32)(rapidbuf_builder_t *builder, uint32_t fid, float value);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_add_arr_f32)(rapidbuf_builder_t *builder, float value);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_set_f32_array)(rapidbuf_builder_t *builder, uint32_t fid, const float *data, uint32_t count);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_set_obj_f64)(rapidbuf_builder_t *builder, uint32_t fid, double value);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_add_arr_f64)(rapidbuf_builder_t *builder, double value);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_set_f64_array)(rapidbuf_builder_t *builder, uint32_t fid, const double *data, uint32_t count);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_set_obj_string)(rapidbuf_builder_t *builder, uint32_t fid, const char *data, uint32_t size);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_set_obj_bytes)(rapidbuf_builder_t *builder, uint32_t fid, const uint8_t *data, uint32_t size);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_add_arr_string)(rapidbuf_builder_t *builder, const char *data, uint32_t size);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_add_arr_bytes)(rapidbuf_builder_t *builder, const uint8_t *data, uint32_t size);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_reader_open)(const uint8_t *data, uint32_t len, rapidbuf_reader_t *reader, rapidbuf_offset_t *root);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_obj_has)(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_bool_t *present);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_obj_get_bool)(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_bool_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_get_arr_bool_view)(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_bool_view_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_obj_get_i32)(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, int32_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_get_arr_i32_view)(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_i32_view_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_obj_get_u32)(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, uint32_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_get_arr_u32_view)(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_u32_view_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_obj_get_i64)(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, int64_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_get_arr_i64_view)(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_i64_view_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_obj_get_u64)(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, uint64_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_get_arr_u64_view)(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_u64_view_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_obj_get_f32)(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, float *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_get_arr_f32_view)(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_f32_view_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_obj_get_f64)(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, double *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_get_arr_f64_view)(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, rapidbuf_f64_view_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_obj_get_string)(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_str_view_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_obj_get_bytes)(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_bytes_view_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_obj_get_object)(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_offset_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_obj_get_array)(const rapidbuf_reader_t *reader, rapidbuf_offset_t obj, uint32_t fid, rapidbuf_offset_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_get_arr_size)(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t *size);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_get_arr_string)(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t index, rapidbuf_str_view_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_get_arr_bytes)(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t index, rapidbuf_bytes_view_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_get_arr_object)(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t index, rapidbuf_offset_t *out);
        rapidbuf_status_t(RAPIDBUF_CALL *rapidbuf_get_arr_array)(const rapidbuf_reader_t *reader, rapidbuf_offset_t arr, uint32_t index, rapidbuf_offset_t *out);
    } rapidbuf_api_t;

    /** 加载器状态必须零初始化，打开后不能移动或复制。 */
    typedef struct rapidbuf_library
    {
        void *module;
        rapidbuf_api_t api;
    } rapidbuf_library_t;

    /** 卸载 DLL。 */
    static void rapidbuf_close(rapidbuf_library_t *library)
    {
        if (library == NULL)
        {
            return;
        }
        if (library->module != NULL)
        {
#if defined(_WIN32)
            FreeLibrary((HMODULE)library->module);
#else
        dlclose(library->module);
#endif
        }
        memset(library, 0, sizeof(*library));
    }

    /** 判定库是否加载 */
    static rapidbuf_bool_t rapidbuf_is_loaded(const rapidbuf_library_t *library)
    {
        return library != NULL && library->module != NULL ? RAPIDBUF_TRUE : RAPIDBUF_FALSE;
    }

    /** path 必须是动态库绝对路径，任何导出缺失或 ABI 不匹配都会失败。 */
    static rapidbuf_status_t rapidbuf_open(rapidbuf_library_t *library, const char *path)
    {
        struct rapidbuf_binding
        {
            const char *name;
            size_t offset;
            size_t size;
        };
        static const struct rapidbuf_binding bindings[] = {
            {"rapidbuf_get_abi_version", offsetof(rapidbuf_api_t, rapidbuf_get_abi_version), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_get_abi_version)},
            {"rapidbuf_get_proto_version", offsetof(rapidbuf_api_t, rapidbuf_get_proto_version), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_get_proto_version)},
            {"rapidbuf_builder_create", offsetof(rapidbuf_api_t, rapidbuf_builder_create), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_builder_create)},
            {"rapidbuf_builder_destroy", offsetof(rapidbuf_api_t, rapidbuf_builder_destroy), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_builder_destroy)},
            {"rapidbuf_builder_finish", offsetof(rapidbuf_api_t, rapidbuf_builder_finish), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_builder_finish)},
            {"rapidbuf_builder_finish_view", offsetof(rapidbuf_api_t, rapidbuf_builder_finish_view), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_builder_finish_view)},
            {"rapidbuf_buf_free", offsetof(rapidbuf_api_t, rapidbuf_buf_free), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_buf_free)},
            {"rapidbuf_object_begin", offsetof(rapidbuf_api_t, rapidbuf_object_begin), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_object_begin)},
            {"rapidbuf_object_end", offsetof(rapidbuf_api_t, rapidbuf_object_end), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_object_end)},
            {"rapidbuf_array_begin", offsetof(rapidbuf_api_t, rapidbuf_array_begin), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_array_begin)},
            {"rapidbuf_array_end", offsetof(rapidbuf_api_t, rapidbuf_array_end), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_array_end)},
            {"rapidbuf_set_obj_bool", offsetof(rapidbuf_api_t, rapidbuf_set_obj_bool), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_set_obj_bool)},
            {"rapidbuf_set_obj_i32", offsetof(rapidbuf_api_t, rapidbuf_set_obj_i32), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_set_obj_i32)},
            {"rapidbuf_set_obj_u32", offsetof(rapidbuf_api_t, rapidbuf_set_obj_u32), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_set_obj_u32)},
            {"rapidbuf_set_obj_i64", offsetof(rapidbuf_api_t, rapidbuf_set_obj_i64), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_set_obj_i64)},
            {"rapidbuf_set_obj_u64", offsetof(rapidbuf_api_t, rapidbuf_set_obj_u64), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_set_obj_u64)},
            {"rapidbuf_set_obj_f32", offsetof(rapidbuf_api_t, rapidbuf_set_obj_f32), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_set_obj_f32)},
            {"rapidbuf_set_obj_f64", offsetof(rapidbuf_api_t, rapidbuf_set_obj_f64), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_set_obj_f64)},
            {"rapidbuf_set_obj_string", offsetof(rapidbuf_api_t, rapidbuf_set_obj_string), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_set_obj_string)},
            {"rapidbuf_set_obj_bytes", offsetof(rapidbuf_api_t, rapidbuf_set_obj_bytes), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_set_obj_bytes)},
            {"rapidbuf_add_arr_bool", offsetof(rapidbuf_api_t, rapidbuf_add_arr_bool), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_add_arr_bool)},
            {"rapidbuf_add_arr_i32", offsetof(rapidbuf_api_t, rapidbuf_add_arr_i32), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_add_arr_i32)},
            {"rapidbuf_add_arr_u32", offsetof(rapidbuf_api_t, rapidbuf_add_arr_u32), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_add_arr_u32)},
            {"rapidbuf_add_arr_i64", offsetof(rapidbuf_api_t, rapidbuf_add_arr_i64), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_add_arr_i64)},
            {"rapidbuf_add_arr_u64", offsetof(rapidbuf_api_t, rapidbuf_add_arr_u64), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_add_arr_u64)},
            {"rapidbuf_add_arr_f32", offsetof(rapidbuf_api_t, rapidbuf_add_arr_f32), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_add_arr_f32)},
            {"rapidbuf_add_arr_f64", offsetof(rapidbuf_api_t, rapidbuf_add_arr_f64), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_add_arr_f64)},
            {"rapidbuf_add_arr_string", offsetof(rapidbuf_api_t, rapidbuf_add_arr_string), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_add_arr_string)},
            {"rapidbuf_add_arr_bytes", offsetof(rapidbuf_api_t, rapidbuf_add_arr_bytes), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_add_arr_bytes)},
            {"rapidbuf_set_bool_array", offsetof(rapidbuf_api_t, rapidbuf_set_bool_array), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_set_bool_array)},
            {"rapidbuf_set_i32_array", offsetof(rapidbuf_api_t, rapidbuf_set_i32_array), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_set_i32_array)},
            {"rapidbuf_set_u32_array", offsetof(rapidbuf_api_t, rapidbuf_set_u32_array), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_set_u32_array)},
            {"rapidbuf_set_i64_array", offsetof(rapidbuf_api_t, rapidbuf_set_i64_array), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_set_i64_array)},
            {"rapidbuf_set_u64_array", offsetof(rapidbuf_api_t, rapidbuf_set_u64_array), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_set_u64_array)},
            {"rapidbuf_set_f32_array", offsetof(rapidbuf_api_t, rapidbuf_set_f32_array), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_set_f32_array)},
            {"rapidbuf_set_f64_array", offsetof(rapidbuf_api_t, rapidbuf_set_f64_array), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_set_f64_array)},
            {"rapidbuf_reader_open", offsetof(rapidbuf_api_t, rapidbuf_reader_open), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_reader_open)},
            {"rapidbuf_obj_has", offsetof(rapidbuf_api_t, rapidbuf_obj_has), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_obj_has)},
            {"rapidbuf_obj_get_bool", offsetof(rapidbuf_api_t, rapidbuf_obj_get_bool), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_obj_get_bool)},
            {"rapidbuf_obj_get_i32", offsetof(rapidbuf_api_t, rapidbuf_obj_get_i32), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_obj_get_i32)},
            {"rapidbuf_obj_get_u32", offsetof(rapidbuf_api_t, rapidbuf_obj_get_u32), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_obj_get_u32)},
            {"rapidbuf_obj_get_i64", offsetof(rapidbuf_api_t, rapidbuf_obj_get_i64), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_obj_get_i64)},
            {"rapidbuf_obj_get_u64", offsetof(rapidbuf_api_t, rapidbuf_obj_get_u64), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_obj_get_u64)},
            {"rapidbuf_obj_get_f32", offsetof(rapidbuf_api_t, rapidbuf_obj_get_f32), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_obj_get_f32)},
            {"rapidbuf_obj_get_f64", offsetof(rapidbuf_api_t, rapidbuf_obj_get_f64), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_obj_get_f64)},
            {"rapidbuf_obj_get_string", offsetof(rapidbuf_api_t, rapidbuf_obj_get_string), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_obj_get_string)},
            {"rapidbuf_obj_get_bytes", offsetof(rapidbuf_api_t, rapidbuf_obj_get_bytes), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_obj_get_bytes)},
            {"rapidbuf_obj_get_object", offsetof(rapidbuf_api_t, rapidbuf_obj_get_object), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_obj_get_object)},
            {"rapidbuf_obj_get_array", offsetof(rapidbuf_api_t, rapidbuf_obj_get_array), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_obj_get_array)},
            {"rapidbuf_get_arr_size", offsetof(rapidbuf_api_t, rapidbuf_get_arr_size), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_get_arr_size)},
            {"rapidbuf_get_arr_string", offsetof(rapidbuf_api_t, rapidbuf_get_arr_string), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_get_arr_string)},
            {"rapidbuf_get_arr_bytes", offsetof(rapidbuf_api_t, rapidbuf_get_arr_bytes), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_get_arr_bytes)},
            {"rapidbuf_get_arr_object", offsetof(rapidbuf_api_t, rapidbuf_get_arr_object), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_get_arr_object)},
            {"rapidbuf_get_arr_array", offsetof(rapidbuf_api_t, rapidbuf_get_arr_array), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_get_arr_array)},
            {"rapidbuf_get_arr_bool_view", offsetof(rapidbuf_api_t, rapidbuf_get_arr_bool_view), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_get_arr_bool_view)},
            {"rapidbuf_get_arr_i32_view", offsetof(rapidbuf_api_t, rapidbuf_get_arr_i32_view), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_get_arr_i32_view)},
            {"rapidbuf_get_arr_u32_view", offsetof(rapidbuf_api_t, rapidbuf_get_arr_u32_view), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_get_arr_u32_view)},
            {"rapidbuf_get_arr_i64_view", offsetof(rapidbuf_api_t, rapidbuf_get_arr_i64_view), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_get_arr_i64_view)},
            {"rapidbuf_get_arr_u64_view", offsetof(rapidbuf_api_t, rapidbuf_get_arr_u64_view), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_get_arr_u64_view)},
            {"rapidbuf_get_arr_f32_view", offsetof(rapidbuf_api_t, rapidbuf_get_arr_f32_view), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_get_arr_f32_view)},
            {"rapidbuf_get_arr_f64_view", offsetof(rapidbuf_api_t, rapidbuf_get_arr_f64_view), sizeof(((rapidbuf_api_t *)NULL)->rapidbuf_get_arr_f64_view)},
        };
        size_t i;

        if (library == NULL || path == NULL)
        {
            return RAPIDBUF_INVALID_ARGUMENT;
        }
        if (rapidbuf_is_loaded(library))
        {
            return RAPIDBUF_INVALID_STATE;
        }
        memset(library, 0, sizeof(*library));
        void *module = NULL;
#if defined(_WIN32)
        /* LoadLibraryW 需要 UTF-16 路径，先把 UTF-8 路径转换一次。 */
        int required = MultiByteToWideChar(CP_UTF8, 0, path, -1, 0, 0);
        if (required <= 0)
        {
            return RAPIDBUF_INVALID_STATE;
        }
        wchar_t *wide = (wchar_t *)malloc((size_t)required * sizeof(wchar_t));
        if (wide == NULL)
        {
            return RAPIDBUF_INVALID_STATE;
        }
        if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, required) <= 0)
        {
            free(wide);
            return RAPIDBUF_INVALID_STATE;
        }
        module = (void *)LoadLibraryW(wide);
        free(wide);
#else
    module = dlopen(path, RTLD_NOW | RTLD_LOCAL);
#endif
        if (module == NULL)
        {
            return RAPIDBUF_INVALID_STATE;
        }
        for (i = 0; i < sizeof(bindings) / sizeof(bindings[0]); ++i)
        {
            void *symbol = NULL;
#if defined(_WIN32)
            symbol = (void *)GetProcAddress((HMODULE)module, bindings[i].name);
#else
        symbol = dlsym(module, bindings[i].name);
#endif
            if (symbol == NULL || bindings[i].size != sizeof(symbol))
            {
                break;
            }

            /* 按成员实际大小复制，避免不同函数指针类型之间的强制转换。 */
            memcpy((unsigned char *)&library->api + bindings[i].offset, &symbol, sizeof(symbol));
        }

        if (i != sizeof(bindings) / sizeof(bindings[0]))
        {
#if defined(_WIN32)
            FreeLibrary((HMODULE)module);
#else
        dlclose(module);
#endif
            memset(library, 0, sizeof(*library));
            return RAPIDBUF_INVALID_STATE;
        }
        if (library->api.rapidbuf_get_abi_version() != 1U)
        {
#if defined(_WIN32)
            FreeLibrary((HMODULE)module);
#else
        dlclose(module);
#endif
            memset(library, 0, sizeof(*library));
            return RAPIDBUF_ABI_MISMATCH;
        }
        library->module = module;
        return RAPIDBUF_OK;
    }

#ifdef __cplusplus
}
#endif

#endif
