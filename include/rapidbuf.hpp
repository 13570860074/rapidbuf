/**
 * Rapidbuf C++03 面向对象封装（静态链接与动态加载双模式通用）：
 * - 静态/原生模式：先包含 "rapidbuf.h" 再包含本文件（或直接包含本文件）；
 * - 动态加载模式（VS2010 / VS2012 等）：先包含 "rapidbuf-cpp.h" 再包含本文件。
 *
 * 与 TypeScript / Python / C# 保持统一的长类型名与栈式构建器规范
 * （Bool / Int32 / Uint32 / Int64 / Uint64 / Float32 / Float64 / String / Bytes），
 * 采用零虚函数、无异常、栈上值语义设计，底层状态为 protected 便于业务继承扩展。
 */
#ifndef RAPIDBUF_HPP
#define RAPIDBUF_HPP

#if !defined(RAPIDBUF_H) && !defined(RAPIDBUF_CPP_H)
#include "rapidbuf.h"
#endif

#include <cstddef>
#include <cstring>
#include <string>
#include <vector>

namespace rapidbuf
{
    /** 只读 Rapidbuf 对象读取器（非拥有，输入缓冲区在读取期间必须保持有效）。 */
    class Reader
    {
    public:
        Reader() : m_root(0U), m_valid(false) { std::memset(&this->m_reader, 0, sizeof(this->m_reader)); }
        Reader(const uint8_t *data, uint32_t len) : m_root(0U), m_valid(false) { this->open(data, len); }

        bool open(const uint8_t *data, uint32_t len)
        {
            std::memset(&this->m_reader, 0, sizeof(this->m_reader));
            this->m_root = 0U;
            this->m_valid = data != NULL && len > 0U &&
                            rapidbuf_reader_open(data, len, &this->m_reader, &this->m_root) == RAPIDBUF_OK;
            return this->m_valid;
        }

        bool valid() const { return this->m_valid; }
        const rapidbuf_reader_t *raw() const { return &this->m_reader; }

        /* ---- 对象字段判断与嵌套容器（默认读根对象，显式传 obj 读嵌套对象） ---- */

        bool has(uint32_t fieldId) const { return this->has(this->m_root, fieldId); }
        bool has(rapidbuf_offset_t obj, uint32_t fieldId) const
        {
            rapidbuf_bool_t present = RAPIDBUF_FALSE;
            return this->m_valid &&
                   rapidbuf_obj_has(&this->m_reader, obj, fieldId, &present) == RAPIDBUF_OK &&
                   present != RAPIDBUF_FALSE;
        }

        bool getObject(uint32_t fieldId, rapidbuf_offset_t &out) const { return this->getObject(this->m_root, fieldId, out); }
        bool getObject(rapidbuf_offset_t obj, uint32_t fieldId, rapidbuf_offset_t &out) const
        {
            return this->m_valid && rapidbuf_obj_get_object(&this->m_reader, obj, fieldId, &out) == RAPIDBUF_OK;
        }

        bool getArray(uint32_t fieldId, rapidbuf_offset_t &out) const { return this->getArray(this->m_root, fieldId, out); }
        bool getArray(rapidbuf_offset_t obj, uint32_t fieldId, rapidbuf_offset_t &out) const
        {
            return this->m_valid && rapidbuf_obj_get_array(&this->m_reader, obj, fieldId, &out) == RAPIDBUF_OK;
        }

        /* ---- 标量、字符串与字节字段（2 参读根对象，3 参读指定 obj；字段缺失或失败时返回 false 且保留 value 原值） ---- */

        bool getBool(uint32_t fieldId, bool &value) const { return this->getBool(this->m_root, fieldId, value); }
        bool getBool(rapidbuf_offset_t obj, uint32_t fieldId, bool &value) const
        {
            rapidbuf_bool_t parsed = RAPIDBUF_FALSE;
            if (!this->readScalar(obj, fieldId, parsed, rapidbuf_obj_get_bool))
                return false;
            value = parsed != RAPIDBUF_FALSE;
            return true;
        }

        bool getInt32(uint32_t fieldId, int32_t &value) const { return this->getInt32(this->m_root, fieldId, value); }
        bool getInt32(rapidbuf_offset_t obj, uint32_t fieldId, int32_t &value) const
        {
            return this->readScalar(obj, fieldId, value, rapidbuf_obj_get_i32);
        }

        bool getUint32(uint32_t fieldId, uint32_t &value) const { return this->getUint32(this->m_root, fieldId, value); }
        bool getUint32(rapidbuf_offset_t obj, uint32_t fieldId, uint32_t &value) const
        {
            return this->readScalar(obj, fieldId, value, rapidbuf_obj_get_u32);
        }

        bool getInt64(uint32_t fieldId, int64_t &value) const { return this->getInt64(this->m_root, fieldId, value); }
        bool getInt64(rapidbuf_offset_t obj, uint32_t fieldId, int64_t &value) const
        {
            return this->readScalar(obj, fieldId, value, rapidbuf_obj_get_i64);
        }

        bool getUint64(uint32_t fieldId, uint64_t &value) const { return this->getUint64(this->m_root, fieldId, value); }
        bool getUint64(rapidbuf_offset_t obj, uint32_t fieldId, uint64_t &value) const
        {
            return this->readScalar(obj, fieldId, value, rapidbuf_obj_get_u64);
        }

        bool getFloat32(uint32_t fieldId, float &value) const { return this->getFloat32(this->m_root, fieldId, value); }
        bool getFloat32(rapidbuf_offset_t obj, uint32_t fieldId, float &value) const
        {
            return this->readScalar(obj, fieldId, value, rapidbuf_obj_get_f32);
        }

        bool getFloat64(uint32_t fieldId, double &value) const { return this->getFloat64(this->m_root, fieldId, value); }
        bool getFloat64(rapidbuf_offset_t obj, uint32_t fieldId, double &value) const
        {
            return this->readScalar(obj, fieldId, value, rapidbuf_obj_get_f64);
        }

        bool getString(uint32_t fieldId, std::string &value) const { return this->getString(this->m_root, fieldId, value); }
        bool getString(rapidbuf_offset_t obj, uint32_t fieldId, std::string &value) const
        {
            rapidbuf_str_view_t view = {NULL, 0U};
            if (!this->m_valid || rapidbuf_obj_get_string(&this->m_reader, obj, fieldId, &view) != RAPIDBUF_OK)
                return false;
            value.assign(view.data == NULL ? "" : view.data, view.size);
            return true;
        }

        bool getBytes(uint32_t fieldId, std::vector<uint8_t> &value) const { return this->getBytes(this->m_root, fieldId, value); }
        bool getBytes(rapidbuf_offset_t obj, uint32_t fieldId, std::vector<uint8_t> &value) const
        {
            rapidbuf_bytes_view_t view = {NULL, 0U};
            if (!this->m_valid || rapidbuf_obj_get_bytes(&this->m_reader, obj, fieldId, &view) != RAPIDBUF_OK)
                return false;
            if (view.size > 0U && view.data != NULL)
                value.assign(view.data, view.data + view.size);
            else
                value.clear();
            return true;
        }

        /* ---- 字符串与字节零拷贝视图（借用输入缓冲，不拷贝） ---- */

        bool getStringView(uint32_t fieldId, rapidbuf_str_view_t &view) const { return this->getStringView(this->m_root, fieldId, view); }
        bool getStringView(rapidbuf_offset_t obj, uint32_t fieldId, rapidbuf_str_view_t &view) const
        {
            view.data = NULL;
            view.size = 0U;
            return this->m_valid && rapidbuf_obj_get_string(&this->m_reader, obj, fieldId, &view) == RAPIDBUF_OK;
        }

        bool getBytesView(uint32_t fieldId, rapidbuf_bytes_view_t &view) const { return this->getBytesView(this->m_root, fieldId, view); }
        bool getBytesView(rapidbuf_offset_t obj, uint32_t fieldId, rapidbuf_bytes_view_t &view) const
        {
            view.data = NULL;
            view.size = 0U;
            return this->m_valid && rapidbuf_obj_get_bytes(&this->m_reader, obj, fieldId, &view) == RAPIDBUF_OK;
        }

        /* ---- 数组字段读取到 std::vector（入口统一 clear，缺失返回空容器与 true，与 TS/C#/Python 对齐） ---- */

        bool getBoolArray(uint32_t fieldId, std::vector<uint8_t> &values) const { return this->getBoolArray(this->m_root, fieldId, values); }
        bool getBoolArray(rapidbuf_offset_t obj, uint32_t fieldId, std::vector<uint8_t> &values) const
        {
            return this->readTypedArray<rapidbuf_bool_view_t>(obj, fieldId, values, rapidbuf_get_arr_bool_view);
        }

        bool getInt32Array(uint32_t fieldId, std::vector<int32_t> &values) const { return this->getInt32Array(this->m_root, fieldId, values); }
        bool getInt32Array(rapidbuf_offset_t obj, uint32_t fieldId, std::vector<int32_t> &values) const
        {
            return this->readTypedArray<rapidbuf_i32_view_t>(obj, fieldId, values, rapidbuf_get_arr_i32_view);
        }

        bool getUint32Array(uint32_t fieldId, std::vector<uint32_t> &values) const { return this->getUint32Array(this->m_root, fieldId, values); }
        bool getUint32Array(rapidbuf_offset_t obj, uint32_t fieldId, std::vector<uint32_t> &values) const
        {
            return this->readTypedArray<rapidbuf_u32_view_t>(obj, fieldId, values, rapidbuf_get_arr_u32_view);
        }

        bool getInt64Array(uint32_t fieldId, std::vector<int64_t> &values) const { return this->getInt64Array(this->m_root, fieldId, values); }
        bool getInt64Array(rapidbuf_offset_t obj, uint32_t fieldId, std::vector<int64_t> &values) const
        {
            return this->readTypedArray<rapidbuf_i64_view_t>(obj, fieldId, values, rapidbuf_get_arr_i64_view);
        }

        bool getUint64Array(uint32_t fieldId, std::vector<uint64_t> &values) const { return this->getUint64Array(this->m_root, fieldId, values); }
        bool getUint64Array(rapidbuf_offset_t obj, uint32_t fieldId, std::vector<uint64_t> &values) const
        {
            return this->readTypedArray<rapidbuf_u64_view_t>(obj, fieldId, values, rapidbuf_get_arr_u64_view);
        }

        bool getFloat32Array(uint32_t fieldId, std::vector<float> &values) const { return this->getFloat32Array(this->m_root, fieldId, values); }
        bool getFloat32Array(rapidbuf_offset_t obj, uint32_t fieldId, std::vector<float> &values) const
        {
            return this->readTypedArray<rapidbuf_f32_view_t>(obj, fieldId, values, rapidbuf_get_arr_f32_view);
        }

        bool getFloat64Array(uint32_t fieldId, std::vector<double> &values) const { return this->getFloat64Array(this->m_root, fieldId, values); }
        bool getFloat64Array(rapidbuf_offset_t obj, uint32_t fieldId, std::vector<double> &values) const
        {
            return this->readTypedArray<rapidbuf_f64_view_t>(obj, fieldId, values, rapidbuf_get_arr_f64_view);
        }

        bool getStringArray(uint32_t fieldId, std::vector<std::string> &values) const { return this->getStringArray(this->m_root, fieldId, values); }
        bool getStringArray(rapidbuf_offset_t obj, uint32_t fieldId, std::vector<std::string> &values) const
        {
            values.clear();
            if (!this->m_valid)
                return false;
            rapidbuf_offset_t arr = 0U;
            const rapidbuf_status_t status = rapidbuf_obj_get_array(&this->m_reader, obj, fieldId, &arr);
            if (status == RAPIDBUF_FIELD_MISSING)
                return true;
            if (status != RAPIDBUF_OK)
                return false;
            uint32_t count = 0U;
            if (!this->arraySize(arr, count))
                return false;
            values.resize(count);
            for (uint32_t i = 0; i < count; ++i)
            {
                if (!this->getArrayString(arr, i, values[i]))
                {
                    values.clear();
                    return false;
                }
            }
            return true;
        }

        bool getBytesArray(uint32_t fieldId, std::vector<std::vector<uint8_t> > &values) const { return this->getBytesArray(this->m_root, fieldId, values); }
        bool getBytesArray(rapidbuf_offset_t obj, uint32_t fieldId, std::vector<std::vector<uint8_t> > &values) const
        {
            values.clear();
            if (!this->m_valid)
                return false;
            rapidbuf_offset_t arr = 0U;
            const rapidbuf_status_t status = rapidbuf_obj_get_array(&this->m_reader, obj, fieldId, &arr);
            if (status == RAPIDBUF_FIELD_MISSING)
                return true;
            if (status != RAPIDBUF_OK)
                return false;
            uint32_t count = 0U;
            if (!this->arraySize(arr, count))
                return false;
            values.resize(count);
            for (uint32_t i = 0; i < count; ++i)
            {
                if (!this->getArrayBytes(arr, i, values[i]))
                {
                    values.clear();
                    return false;
                }
            }
            return true;
        }

        /* ---- 数组字段零拷贝视图（缺失返回空视图与 true，与 TS/C#/Python 对齐） ---- */

        bool getBoolView(uint32_t fieldId, rapidbuf_bool_view_t &view) const { return this->getBoolView(this->m_root, fieldId, view); }
        bool getBoolView(rapidbuf_offset_t obj, uint32_t fieldId, rapidbuf_bool_view_t &view) const
        {
            return this->readTypedView<rapidbuf_bool_view_t>(obj, fieldId, view, rapidbuf_get_arr_bool_view);
        }

        bool getInt32View(uint32_t fieldId, rapidbuf_i32_view_t &view) const { return this->getInt32View(this->m_root, fieldId, view); }
        bool getInt32View(rapidbuf_offset_t obj, uint32_t fieldId, rapidbuf_i32_view_t &view) const
        {
            return this->readTypedView<rapidbuf_i32_view_t>(obj, fieldId, view, rapidbuf_get_arr_i32_view);
        }

        bool getUint32View(uint32_t fieldId, rapidbuf_u32_view_t &view) const { return this->getUint32View(this->m_root, fieldId, view); }
        bool getUint32View(rapidbuf_offset_t obj, uint32_t fieldId, rapidbuf_u32_view_t &view) const
        {
            return this->readTypedView<rapidbuf_u32_view_t>(obj, fieldId, view, rapidbuf_get_arr_u32_view);
        }

        bool getInt64View(uint32_t fieldId, rapidbuf_i64_view_t &view) const { return this->getInt64View(this->m_root, fieldId, view); }
        bool getInt64View(rapidbuf_offset_t obj, uint32_t fieldId, rapidbuf_i64_view_t &view) const
        {
            return this->readTypedView<rapidbuf_i64_view_t>(obj, fieldId, view, rapidbuf_get_arr_i64_view);
        }

        bool getUint64View(uint32_t fieldId, rapidbuf_u64_view_t &view) const { return this->getUint64View(this->m_root, fieldId, view); }
        bool getUint64View(rapidbuf_offset_t obj, uint32_t fieldId, rapidbuf_u64_view_t &view) const
        {
            return this->readTypedView<rapidbuf_u64_view_t>(obj, fieldId, view, rapidbuf_get_arr_u64_view);
        }

        bool getFloat32View(uint32_t fieldId, rapidbuf_f32_view_t &view) const { return this->getFloat32View(this->m_root, fieldId, view); }
        bool getFloat32View(rapidbuf_offset_t obj, uint32_t fieldId, rapidbuf_f32_view_t &view) const
        {
            return this->readTypedView<rapidbuf_f32_view_t>(obj, fieldId, view, rapidbuf_get_arr_f32_view);
        }

        bool getFloat64View(uint32_t fieldId, rapidbuf_f64_view_t &view) const { return this->getFloat64View(this->m_root, fieldId, view); }
        bool getFloat64View(rapidbuf_offset_t obj, uint32_t fieldId, rapidbuf_f64_view_t &view) const
        {
            return this->readTypedView<rapidbuf_f64_view_t>(obj, fieldId, view, rapidbuf_get_arr_f64_view);
        }

        /* ---- 数组句柄元素与零拷贝视图访问 ---- */

        bool arraySize(rapidbuf_offset_t arr, uint32_t &count) const
        {
            return this->m_valid && rapidbuf_get_arr_size(&this->m_reader, arr, &count) == RAPIDBUF_OK;
        }

        bool getArrayObject(rapidbuf_offset_t arr, uint32_t index, rapidbuf_offset_t &out) const
        {
            return this->m_valid && rapidbuf_get_arr_object(&this->m_reader, arr, index, &out) == RAPIDBUF_OK;
        }

        bool getArrayArray(rapidbuf_offset_t arr, uint32_t index, rapidbuf_offset_t &out) const
        {
            return this->m_valid && rapidbuf_get_arr_array(&this->m_reader, arr, index, &out) == RAPIDBUF_OK;
        }

        bool getArrayString(rapidbuf_offset_t arr, uint32_t index, std::string &value) const
        {
            rapidbuf_str_view_t view = {NULL, 0U};
            if (!this->m_valid || rapidbuf_get_arr_string(&this->m_reader, arr, index, &view) != RAPIDBUF_OK)
                return false;
            value.assign(view.data == NULL ? "" : view.data, view.size);
            return true;
        }

        bool getArrayBytes(rapidbuf_offset_t arr, uint32_t index, std::vector<uint8_t> &value) const
        {
            rapidbuf_bytes_view_t view = {NULL, 0U};
            if (!this->m_valid || rapidbuf_get_arr_bytes(&this->m_reader, arr, index, &view) != RAPIDBUF_OK)
                return false;
            if (view.size > 0U && view.data != NULL)
                value.assign(view.data, view.data + view.size);
            else
                value.clear();
            return true;
        }

        bool getArrayStringView(rapidbuf_offset_t arr, uint32_t index, rapidbuf_str_view_t &view) const
        {
            view.data = NULL;
            view.size = 0U;
            return this->m_valid && rapidbuf_get_arr_string(&this->m_reader, arr, index, &view) == RAPIDBUF_OK;
        }

        bool getArrayBytesView(rapidbuf_offset_t arr, uint32_t index, rapidbuf_bytes_view_t &view) const
        {
            view.data = NULL;
            view.size = 0U;
            return this->m_valid && rapidbuf_get_arr_bytes(&this->m_reader, arr, index, &view) == RAPIDBUF_OK;
        }

        bool readBoolView(rapidbuf_offset_t arr, rapidbuf_bool_view_t &view) const
        {
            return this->m_valid && rapidbuf_get_arr_bool_view(&this->m_reader, arr, &view) == RAPIDBUF_OK;
        }

        bool readInt32View(rapidbuf_offset_t arr, rapidbuf_i32_view_t &view) const
        {
            return this->m_valid && rapidbuf_get_arr_i32_view(&this->m_reader, arr, &view) == RAPIDBUF_OK;
        }

        bool readUint32View(rapidbuf_offset_t arr, rapidbuf_u32_view_t &view) const
        {
            return this->m_valid && rapidbuf_get_arr_u32_view(&this->m_reader, arr, &view) == RAPIDBUF_OK;
        }

        bool readInt64View(rapidbuf_offset_t arr, rapidbuf_i64_view_t &view) const
        {
            return this->m_valid && rapidbuf_get_arr_i64_view(&this->m_reader, arr, &view) == RAPIDBUF_OK;
        }

        bool readUint64View(rapidbuf_offset_t arr, rapidbuf_u64_view_t &view) const
        {
            return this->m_valid && rapidbuf_get_arr_u64_view(&this->m_reader, arr, &view) == RAPIDBUF_OK;
        }

        bool readFloat32View(rapidbuf_offset_t arr, rapidbuf_f32_view_t &view) const
        {
            return this->m_valid && rapidbuf_get_arr_f32_view(&this->m_reader, arr, &view) == RAPIDBUF_OK;
        }

        bool readFloat64View(rapidbuf_offset_t arr, rapidbuf_f64_view_t &view) const
        {
            return this->m_valid && rapidbuf_get_arr_f64_view(&this->m_reader, arr, &view) == RAPIDBUF_OK;
        }

    protected:
        template <typename T, typename TFn>
        bool readScalar(rapidbuf_offset_t obj, uint32_t fieldId, T &value, TFn fn) const
        {
            if (!this->m_valid)
                return false;
            rapidbuf_bool_t present = RAPIDBUF_FALSE;
            if (rapidbuf_obj_has(&this->m_reader, obj, fieldId, &present) != RAPIDBUF_OK ||
                present == RAPIDBUF_FALSE)
                return false;
            T parsed = T();
            if (fn(&this->m_reader, obj, fieldId, &parsed) != RAPIDBUF_OK)
                return false;
            value = parsed;
            return true;
        }

        template <typename TView, typename TFn>
        bool readTypedView(rapidbuf_offset_t obj, uint32_t fieldId, TView &view, TFn fn) const
        {
            view.data = NULL;
            view.count = 0U;
            if (!this->m_valid)
                return false;
            rapidbuf_offset_t arr = 0U;
            const rapidbuf_status_t status = rapidbuf_obj_get_array(&this->m_reader, obj, fieldId, &arr);
            if (status == RAPIDBUF_FIELD_MISSING)
                return true;
            if (status != RAPIDBUF_OK)
                return false;
            return fn(&this->m_reader, arr, &view) == RAPIDBUF_OK;
        }

        template <typename TView, typename T, typename TFn>
        bool readTypedArray(rapidbuf_offset_t obj, uint32_t fieldId, std::vector<T> &values, TFn fn) const
        {
            values.clear();
            TView view = {NULL, 0U};
            if (!this->readTypedView<TView>(obj, fieldId, view, fn))
                return false;
            if (view.count > 0U && view.data != NULL)
            {
                values.resize(view.count);
                std::memcpy(&values[0], static_cast<const void *>(view.data),
                            static_cast<std::size_t>(view.count) * sizeof(T));
            }
            return true;
        }

        rapidbuf_reader_t m_reader;
        rapidbuf_offset_t m_root;
        bool m_valid;
    };

    /**
     * RAII 栈式 Rapidbuf 构建器（不可拷贝，析构自动销毁未分离的 builder）。
     * 采用粘滞状态：任意写入失败后 valid() 变为 false，后续写入自动短路。
     */
    class Builder
    {
    public:
        Builder() : m_builder(NULL), m_ok(false)
        {
            this->m_ok = rapidbuf_builder_create(&this->m_builder) == RAPIDBUF_OK && this->m_builder != NULL;
        }

        ~Builder() { this->destroy(); }

        bool valid() const { return this->m_builder != NULL && this->m_ok; }
        rapidbuf_builder_t *raw() const { return this->m_builder; }

        /** 重置构建器以便复用（通过 TLS 复用槽零分配回收重建）。 */
        bool reset()
        {
            this->destroy();
            this->m_ok = rapidbuf_builder_create(&this->m_builder) == RAPIDBUF_OK && this->m_builder != NULL;
            return this->valid();
        }

        /* ---- 嵌套容器（对象内传 fieldId，数组内调用无参重载） ---- */

        /** 在当前对象内打开子对象字段 */
        bool beginObject(uint32_t fieldId)
        {
            if (!this->valid())
                return false;
            if (fieldId == RAPIDBUF_NO_FIELD)
                return this->check(RAPIDBUF_INVALID_ARGUMENT);
            return this->check(rapidbuf_object_begin(this->m_builder, fieldId));
        }

        /** 在当前数组内追加子对象元素 */
        bool beginObject()
        {
            return this->valid() && this->check(rapidbuf_object_begin(this->m_builder, RAPIDBUF_NO_FIELD));
        }

        bool endObject()
        {
            return this->valid() && this->check(rapidbuf_object_end(this->m_builder));
        }

        /** 在当前对象内打开子数组字段 */
        bool beginArray(uint32_t fieldId)
        {
            if (!this->valid())
                return false;
            if (fieldId == RAPIDBUF_NO_FIELD)
                return this->check(RAPIDBUF_INVALID_ARGUMENT);
            return this->check(rapidbuf_array_begin(this->m_builder, fieldId));
        }

        /** 在当前数组内追加子数组元素 */
        bool beginArray()
        {
            return this->valid() && this->check(rapidbuf_array_begin(this->m_builder, RAPIDBUF_NO_FIELD));
        }

        bool endArray()
        {
            return this->valid() && this->check(rapidbuf_array_end(this->m_builder));
        }

        /* ---- 对象标量、字符串与字节字段 ---- */

        bool setBool(uint32_t fieldId, bool value)
        {
            return this->valid() && this->check(rapidbuf_set_obj_bool(this->m_builder, fieldId, value ? RAPIDBUF_TRUE : RAPIDBUF_FALSE));
        }

        bool setInt32(uint32_t fieldId, int32_t value)
        {
            return this->valid() && this->check(rapidbuf_set_obj_i32(this->m_builder, fieldId, value));
        }

        bool setUint32(uint32_t fieldId, uint32_t value)
        {
            return this->valid() && this->check(rapidbuf_set_obj_u32(this->m_builder, fieldId, value));
        }

        bool setInt64(uint32_t fieldId, int64_t value)
        {
            return this->valid() && this->check(rapidbuf_set_obj_i64(this->m_builder, fieldId, value));
        }

        bool setUint64(uint32_t fieldId, uint64_t value)
        {
            return this->valid() && this->check(rapidbuf_set_obj_u64(this->m_builder, fieldId, value));
        }

        bool setFloat32(uint32_t fieldId, float value)
        {
            return this->valid() && this->check(rapidbuf_set_obj_f32(this->m_builder, fieldId, value));
        }

        bool setFloat64(uint32_t fieldId, double value)
        {
            return this->valid() && this->check(rapidbuf_set_obj_f64(this->m_builder, fieldId, value));
        }

        bool setString(uint32_t fieldId, const char *data, uint32_t size)
        {
            return this->valid() && this->check(rapidbuf_set_obj_string(this->m_builder, fieldId, data, size));
        }

        bool setString(uint32_t fieldId, const char *value)
        {
            const char *safe = value == NULL ? "" : value;
            uint32_t len = 0U;
            return this->fitU32(std::strlen(safe), len) && this->setString(fieldId, safe, len);
        }

        bool setString(uint32_t fieldId, const std::string &value)
        {
            uint32_t len = 0U;
            return this->fitU32(value.size(), len) && this->setString(fieldId, value.c_str(), len);
        }

        bool setBytes(uint32_t fieldId, const uint8_t *data, uint32_t size)
        {
            return this->valid() && this->check(rapidbuf_set_obj_bytes(this->m_builder, fieldId, data, size));
        }

        bool setBytes(uint32_t fieldId, const std::vector<uint8_t> &values)
        {
            uint32_t len = 0U;
            return this->fitU32(values.size(), len) &&
                   this->setBytes(fieldId, values.empty() ? NULL : &values[0], len);
        }

        /* ---- 对象数组字段（指针+长度与 std::vector 重载） ---- */

        bool setBoolArray(uint32_t fieldId, const rapidbuf_bool_t *data, uint32_t count)
        {
            return this->valid() && this->check(rapidbuf_set_bool_array(this->m_builder, fieldId, data, count));
        }
        bool setBoolArray(uint32_t fieldId, const std::vector<uint8_t> &values)
        {
            uint32_t count = 0U;
            return this->fitU32(values.size(), count) &&
                   this->setBoolArray(fieldId, values.empty() ? NULL : &values[0], count);
        }

        bool setInt32Array(uint32_t fieldId, const int32_t *data, uint32_t count)
        {
            return this->valid() && this->check(rapidbuf_set_i32_array(this->m_builder, fieldId, data, count));
        }
        bool setInt32Array(uint32_t fieldId, const std::vector<int32_t> &values)
        {
            uint32_t count = 0U;
            return this->fitU32(values.size(), count) &&
                   this->setInt32Array(fieldId, values.empty() ? NULL : &values[0], count);
        }

        bool setUint32Array(uint32_t fieldId, const uint32_t *data, uint32_t count)
        {
            return this->valid() && this->check(rapidbuf_set_u32_array(this->m_builder, fieldId, data, count));
        }
        bool setUint32Array(uint32_t fieldId, const std::vector<uint32_t> &values)
        {
            uint32_t count = 0U;
            return this->fitU32(values.size(), count) &&
                   this->setUint32Array(fieldId, values.empty() ? NULL : &values[0], count);
        }

        bool setInt64Array(uint32_t fieldId, const int64_t *data, uint32_t count)
        {
            return this->valid() && this->check(rapidbuf_set_i64_array(this->m_builder, fieldId, data, count));
        }
        bool setInt64Array(uint32_t fieldId, const std::vector<int64_t> &values)
        {
            uint32_t count = 0U;
            return this->fitU32(values.size(), count) &&
                   this->setInt64Array(fieldId, values.empty() ? NULL : &values[0], count);
        }

        bool setUint64Array(uint32_t fieldId, const uint64_t *data, uint32_t count)
        {
            return this->valid() && this->check(rapidbuf_set_u64_array(this->m_builder, fieldId, data, count));
        }
        bool setUint64Array(uint32_t fieldId, const std::vector<uint64_t> &values)
        {
            uint32_t count = 0U;
            return this->fitU32(values.size(), count) &&
                   this->setUint64Array(fieldId, values.empty() ? NULL : &values[0], count);
        }

        bool setFloat32Array(uint32_t fieldId, const float *data, uint32_t count)
        {
            return this->valid() && this->check(rapidbuf_set_f32_array(this->m_builder, fieldId, data, count));
        }
        bool setFloat32Array(uint32_t fieldId, const std::vector<float> &values)
        {
            uint32_t count = 0U;
            return this->fitU32(values.size(), count) &&
                   this->setFloat32Array(fieldId, values.empty() ? NULL : &values[0], count);
        }

        bool setFloat64Array(uint32_t fieldId, const double *data, uint32_t count)
        {
            return this->valid() && this->check(rapidbuf_set_f64_array(this->m_builder, fieldId, data, count));
        }
        bool setFloat64Array(uint32_t fieldId, const std::vector<double> &values)
        {
            uint32_t count = 0U;
            return this->fitU32(values.size(), count) &&
                   this->setFloat64Array(fieldId, values.empty() ? NULL : &values[0], count);
        }

        bool setStringArray(uint32_t fieldId, const std::vector<std::string> &values)
        {
            uint32_t count = 0U;
            if (!this->fitU32(values.size(), count) || !this->beginArray(fieldId))
                return false;
            for (std::size_t i = 0; i < values.size(); ++i)
            {
                if (!this->addString(values[i]))
                    return false;
            }
            return this->endArray();
        }

        bool setBytesArray(uint32_t fieldId, const std::vector<std::vector<uint8_t> > &values)
        {
            uint32_t count = 0U;
            if (!this->fitU32(values.size(), count) || !this->beginArray(fieldId))
                return false;
            for (std::size_t i = 0; i < values.size(); ++i)
            {
                uint32_t elemLen = 0U;
                const uint8_t *ptr = values[i].empty() ? NULL : &values[i][0];
                if (!this->fitU32(values[i].size(), elemLen) || !this->addBytes(ptr, elemLen))
                    return false;
            }
            return this->endArray();
        }

        /* ---- 数组元素追加 ---- */

        bool addBool(bool value)
        {
            return this->valid() && this->check(rapidbuf_add_arr_bool(this->m_builder, value ? RAPIDBUF_TRUE : RAPIDBUF_FALSE));
        }

        bool addInt32(int32_t value)
        {
            return this->valid() && this->check(rapidbuf_add_arr_i32(this->m_builder, value));
        }

        bool addUint32(uint32_t value)
        {
            return this->valid() && this->check(rapidbuf_add_arr_u32(this->m_builder, value));
        }

        bool addInt64(int64_t value)
        {
            return this->valid() && this->check(rapidbuf_add_arr_i64(this->m_builder, value));
        }

        bool addUint64(uint64_t value)
        {
            return this->valid() && this->check(rapidbuf_add_arr_u64(this->m_builder, value));
        }

        bool addFloat32(float value)
        {
            return this->valid() && this->check(rapidbuf_add_arr_f32(this->m_builder, value));
        }

        bool addFloat64(double value)
        {
            return this->valid() && this->check(rapidbuf_add_arr_f64(this->m_builder, value));
        }

        bool addString(const char *data, uint32_t size)
        {
            return this->valid() && this->check(rapidbuf_add_arr_string(this->m_builder, data, size));
        }

        bool addString(const char *value)
        {
            const char *safe = value == NULL ? "" : value;
            uint32_t len = 0U;
            return this->fitU32(std::strlen(safe), len) && this->addString(safe, len);
        }

        bool addString(const std::string &value)
        {
            uint32_t len = 0U;
            return this->fitU32(value.size(), len) && this->addString(value.c_str(), len);
        }

        bool addBytes(const uint8_t *data, uint32_t size)
        {
            return this->valid() && this->check(rapidbuf_add_arr_bytes(this->m_builder, data, size));
        }

        bool addBytes(const std::vector<uint8_t> &values)
        {
            uint32_t len = 0U;
            return this->fitU32(values.size(), len) &&
                   this->addBytes(values.empty() ? NULL : &values[0], len);
        }

        /* ---- 完成序列化与所有权管理 ---- */

        /** 完成构建并产出独立拥有的缓冲（需由 freeBuffer / rapidbuf_buf_free 释放），同时销毁 builder */
        bool finish(rapidbuf_buf_t &out)
        {
            out.data = NULL;
            out.size = 0U;
            if (!this->valid())
            {
                this->destroy();
                return false;
            }
            const bool done = rapidbuf_builder_finish(this->m_builder, &out) == RAPIDBUF_OK &&
                              out.data != NULL && out.size > 0U;
            this->destroy();
            if (!done)
            {
                rapidbuf_buf_free(&out);
                return false;
            }
            return true;
        }

        bool finish(uint8_t *&data, uint32_t &size)
        {
            data = NULL;
            size = 0U;
            rapidbuf_buf_t out = {NULL, 0U};
            if (!this->finish(out))
                return false;
            data = out.data;
            size = out.size;
            return true;
        }

        /** 零拷贝完成构建，返回借用当前 builder 内部缓冲的只读视图（在 builder 销毁前有效） */
        bool finishView(rapidbuf_bytes_view_t &out)
        {
            out.data = NULL;
            out.size = 0U;
            if (!this->valid())
                return false;
            if (rapidbuf_builder_finish_view(this->m_builder, &out) != RAPIDBUF_OK ||
                out.data == NULL || out.size == 0U)
            {
                this->m_ok = false;
                out.data = NULL;
                out.size = 0U;
                return false;
            }
            return true;
        }

        /** 移交底层 builder 所有权（常配合 finishView 将生命周期托管给外部零拷贝视图对象） */
        rapidbuf_builder_t *detachBuilder()
        {
            rapidbuf_builder_t *owned = this->m_builder;
            this->m_builder = NULL;
            this->m_ok = false;
            return owned;
        }

        static void freeBuffer(uint8_t *data)
        {
            if (data == NULL)
                return;
            rapidbuf_buf_t buf = {data, 0U};
            rapidbuf_buf_free(&buf);
        }

        static void destroyBuilder(rapidbuf_builder_t *builder)
        {
            if (builder != NULL)
                rapidbuf_builder_destroy(builder);
        }

    protected:
        bool fitU32(std::size_t n, uint32_t &out)
        {
            if (n > static_cast<std::size_t>(0xffffffffU))
            {
                this->m_ok = false;
                return false;
            }
            out = static_cast<uint32_t>(n);
            return true;
        }

        bool check(rapidbuf_status_t status)
        {
            if (status != RAPIDBUF_OK)
            {
                this->m_ok = false;
                return false;
            }
            return true;
        }

        void destroy()
        {
            if (this->m_builder != NULL)
            {
                rapidbuf_builder_destroy(this->m_builder);
                this->m_builder = NULL;
            }
            this->m_ok = false;
        }

        rapidbuf_builder_t *m_builder;
        bool m_ok;

    private:
        Builder(const Builder &);
        Builder &operator=(const Builder &);
    };
}

#endif // RAPIDBUF_HPP
