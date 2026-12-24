#include "../loader/cpp/rapidbuf-cpp.h"
#include "../include/rapidbuf.hpp"

uint32_t rapidbuf_test_abi_version_other_tu(void);
rapidbuf_status_t rapidbuf_test_write_other_tu(rapidbuf_builder_t *builder, const double *values, uint32_t count);

static uint32_t RAPIDBUF_CALL custom_get_abi_version(void)
{
    return 10086;
}

int main(int argc, char **argv)
{
    rapidbuf_library_t library = {0};
    rapidbuf_buf_t output = {0, 0};
    rapidbuf_builder_t *builder = 0;
    rapidbuf_reader_t reader = {0, 0};
    rapidbuf_offset_t root = 0;
    const double values[2] = {1.5, 2.5};

    if (rapidbuf_get_abi_version() != RAPIDBUF_NOT_LOADING)
    {
        return 1;
    }
    if (rapidbuf_builder_create(&builder) != RAPIDBUF_NOT_LOADING)
    {
        return 2;
    }
    if (argc != 2 || rapidbuf_loader::open(&library, argv[1]) != RAPIDBUF_OK)
    {
        return 3;
    }
    if (!rapidbuf_loader::is_loaded(&library) || library.api.rapidbuf_get_abi_version() != 1)
    {
        return 4;
    }
    if (rapidbuf_get_abi_version() != 1 ||
        rapidbuf_get_proto_version() != library.api.rapidbuf_get_proto_version())
    {
        return 5;
    }

    rapidbuf_api_t custom_api = library.api;
    custom_api.rapidbuf_get_abi_version = custom_get_abi_version;
    rapidbuf_set_api_ptr(&custom_api);
    if (rapidbuf_get_abi_version() != 10086 || rapidbuf_test_abi_version_other_tu() != 10086)
    {
        return 6;
    }
    rapidbuf_set_api_ptr(&library.api);
    if (rapidbuf_get_abi_version() != 1 || rapidbuf_loader::open(&library, argv[1]) != RAPIDBUF_INVALID_STATE)
    {
        return 7;
    }

    if (rapidbuf_builder_create(&builder) != RAPIDBUF_OK)
    {
        return 8;
    }
    if (rapidbuf_test_write_other_tu(builder, values, 2) != RAPIDBUF_OK)
    {
        return 9;
    }
    if (rapidbuf_builder_finish(builder, &output) != RAPIDBUF_OK)
    {
        return 10;
    }
    if (rapidbuf_reader_open(output.data, output.size, &reader, &root) != RAPIDBUF_OK)
    {
        return 11;
    }

    rapidbuf_offset_t array = 0;
    rapidbuf_f64_view_t read_values = {0, 0};
    if (rapidbuf_obj_get_array(&reader, root, 7, &array) != RAPIDBUF_OK)
    {
        return 12;
    }
    if (rapidbuf_get_arr_f64_view(&reader, array, &read_values) != RAPIDBUF_OK)
    {
        return 13;
    }
    if (read_values.count != 2 || read_values.data[0] != 1.5 || read_values.data[1] != 2.5)
    {
        return 14;
    }

    rapidbuf_buf_free(&output);
    rapidbuf_builder_destroy(builder);

    {
        rapidbuf::Builder oopBuilder;
        std::vector<uint32_t> ids;
        ids.push_back(3U);
        ids.push_back(8U);
        if (!oopBuilder.valid() || !oopBuilder.setInt32(1, 99) || !oopBuilder.setString(2, "cpp03") ||
            !oopBuilder.setUint32Array(3, ids))
        {
            return 16;
        }
        rapidbuf_bytes_view_t view = {0, 0};
        if (!oopBuilder.finishView(view))
        {
            return 17;
        }
        rapidbuf::Reader oopReader(view.data, view.size);
        int32_t outI32 = 0;
        std::string outStr;
        std::vector<uint32_t> outIds;
        if (!oopReader.valid() || !oopReader.getInt32(1, outI32) || outI32 != 99 ||
            !oopReader.getString(2, outStr) || outStr != "cpp03" ||
            !oopReader.getUint32Array(3, outIds) || outIds.size() != 2U || outIds[0] != 3U || outIds[1] != 8U)
        {
            return 18;
        }
        std::vector<uint32_t> missingIds;
        if (!oopReader.getUint32Array(999, missingIds) || !missingIds.empty())
        {
            return 19;
        }
        if (!oopBuilder.reset() || !oopBuilder.setBool(1, false) ||
            !oopBuilder.beginArray(2) ||
            !oopBuilder.beginArray() || !oopBuilder.addUint32(3U) || !oopBuilder.addUint32(8U) || !oopBuilder.endArray() ||
            !oopBuilder.endArray() ||
            !oopBuilder.finishView(view))
        {
            return 20;
        }
        rapidbuf::Reader oopReader2(view.data, view.size);
        rapidbuf_offset_t outer = 0U, inner = 0U;
        rapidbuf_u32_view_t innerView = {0, 0};
        bool keepTrue = true;
        int32_t keepDefault = 77;
        bool explicitFalse = true;
        if (!oopReader2.valid() || !oopReader2.has(1) ||
            !oopReader2.getBool(1, explicitFalse) || explicitFalse ||
            oopReader2.getBool(99, keepTrue) || !keepTrue ||
            oopReader2.getInt32(99, keepDefault) || keepDefault != 77 ||
            !oopReader2.getArray(2, outer) ||
            !oopReader2.getArrayArray(outer, 0, inner) || !oopReader2.readUint32View(inner, innerView) ||
            innerView.count != 2U || innerView.data[0] != 3U || innerView.data[1] != 8U)
        {
            return 21;
        }
    }

    rapidbuf_loader::close(&library);
    if (rapidbuf_loader::is_loaded(&library) || rapidbuf_get_abi_version() != RAPIDBUF_NOT_LOADING)
    {
        return 15;
    }
    return 0;
}
