#include "rapidbuf.h"
#include "rapidbuf.hpp"

#include <flatbuffers/flatbuffer_builder.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

int failures = 0;

#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #expr); \
    ++failures; } } while (0)

rapidbuf_buf_t make_buffer() {
    rapidbuf_buf_t output = {NULL, 0};
    rapidbuf_builder_t *builder = NULL;
    CHECK(rapidbuf_builder_create(&builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_u32(builder, 0, 17) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_bool(builder, 90, 7) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_i32(builder, 2, -1234567) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_u32(builder, 1, 42) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_i64(builder, 3, INT64_C(-8000000000)) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_u64(builder, 4, UINT64_C(15000000000)) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_f32(builder, 5, 1.25f) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_f64(builder, 6, -123.5) == RAPIDBUF_OK);
    const char text[] = {'a', '\0', 'b'};
    CHECK(rapidbuf_set_obj_string(builder, 7, text, 3) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_string(builder, 8, NULL, 0) == RAPIDBUF_OK);
    const uint8_t bytes[] = {0, 1, 2, 255};
    CHECK(rapidbuf_set_obj_bytes(builder, 9, bytes, 4) == RAPIDBUF_OK);
    const double doubles[] = {1.5, -2.25, 1000.0};
    CHECK(rapidbuf_set_f64_array(builder, 10, doubles, 3) == RAPIDBUF_OK);
    const int32_t ints[] = {-1, 0, 1};
    CHECK(rapidbuf_set_i32_array(builder, 11, ints, 3) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_begin(builder, 12) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_end(builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_f64_array(builder, 13, NULL, 0) == RAPIDBUF_OK);
    CHECK(rapidbuf_object_begin(builder, 20) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_string(builder, 100, "nested", 6) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_begin(builder, 101) == RAPIDBUF_OK);
    CHECK(rapidbuf_object_begin(builder, RAPIDBUF_NO_FIELD) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_i32(builder, 1, 777) == RAPIDBUF_OK);
    CHECK(rapidbuf_object_end(builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_end(builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_object_end(builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_begin(builder, 30) == RAPIDBUF_OK);
    CHECK(rapidbuf_add_arr_string(builder, "first", 5) == RAPIDBUF_OK);
    CHECK(rapidbuf_add_arr_string(builder, "", 0) == RAPIDBUF_OK);
    CHECK(rapidbuf_add_arr_string(builder, text, 3) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_end(builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_begin(builder, 31) == RAPIDBUF_OK);
    CHECK(rapidbuf_add_arr_bytes(builder, bytes, 4) == RAPIDBUF_OK);
    CHECK(rapidbuf_add_arr_bytes(builder, NULL, 0) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_end(builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_builder_finish(builder, &output) == RAPIDBUF_OK);
    CHECK(output.data != NULL && output.size >= 4);
    rapidbuf_buf_t second = {NULL, 0};
    CHECK(rapidbuf_builder_finish(builder, &second) == RAPIDBUF_INVALID_STATE);
    CHECK(second.data == NULL && second.size == 0);
    rapidbuf_builder_destroy(builder);
    return output;
}

void test_round_trip() {
    rapidbuf_buf_t output = make_buffer();
    rapidbuf_reader_t reader = {NULL, 0};
    rapidbuf_offset_t root = 0;
    CHECK(rapidbuf_reader_open(output.data, output.size, &reader, &root) == RAPIDBUF_OK);
    CHECK(reader.data == output.data && reader.size == output.size);

    rapidbuf_bool_t boolean = 0;
    int32_t i32 = 0;
    uint32_t u32 = 0;
    int64_t i64 = 0;
    uint64_t u64 = 0;
    float f32 = 0;
    double f64 = 0;
    CHECK(rapidbuf_obj_get_u32(&reader, root, 0, &u32) == RAPIDBUF_OK && u32 == 17);
    CHECK(rapidbuf_obj_get_bool(&reader, root, 90, &boolean) == RAPIDBUF_OK && boolean == 1);
    CHECK(rapidbuf_obj_get_i32(&reader, root, 2, &i32) == RAPIDBUF_OK && i32 == -1234567);
    CHECK(rapidbuf_obj_get_u32(&reader, root, 1, &u32) == RAPIDBUF_OK && u32 == 42);
    CHECK(rapidbuf_obj_get_i64(&reader, root, 3, &i64) == RAPIDBUF_OK && i64 == INT64_C(-8000000000));
    CHECK(rapidbuf_obj_get_u64(&reader, root, 4, &u64) == RAPIDBUF_OK && u64 == UINT64_C(15000000000));
    CHECK(rapidbuf_obj_get_f32(&reader, root, 5, &f32) == RAPIDBUF_OK && f32 == 1.25f);
    CHECK(rapidbuf_obj_get_f64(&reader, root, 6, &f64) == RAPIDBUF_OK && f64 == -123.5);
    CHECK(rapidbuf_obj_get_u32(&reader, root, 999, &u32) == RAPIDBUF_OK && u32 == 0);
    CHECK(rapidbuf_obj_get_u32(&reader, 999, 1, &u32) == RAPIDBUF_INVALID_HANDLE);

    rapidbuf_bool_t present = 1;
    CHECK(rapidbuf_obj_has(&reader, root, 999, &present) == RAPIDBUF_OK && present == 0);
    CHECK(rapidbuf_obj_has(&reader, root, 1, &present) == RAPIDBUF_OK && present == 1);

    rapidbuf_str_view_t string = {NULL, 0};
    CHECK(rapidbuf_obj_get_string(&reader, root, 7, &string) == RAPIDBUF_OK);
    CHECK(string.size == 3 && std::memcmp(string.data, "a\0b", 3) == 0);
    CHECK(rapidbuf_obj_get_string(&reader, root, 8, &string) == RAPIDBUF_OK && string.size == 0);
    rapidbuf_bytes_view_t bytes = {NULL, 0};
    CHECK(rapidbuf_obj_get_bytes(&reader, root, 9, &bytes) == RAPIDBUF_OK);
    CHECK(bytes.size == 4 && bytes.data[3] == 255);

    rapidbuf_offset_t array = 0;
    CHECK(rapidbuf_obj_get_array(&reader, root, 10, &array) == RAPIDBUF_OK && array != 0);
    uint32_t size = 0;
    CHECK(rapidbuf_get_arr_size(&reader, array, &size) == RAPIDBUF_OK && size == 3);
    rapidbuf_f64_view_t doubles = {NULL, 0};
    CHECK(rapidbuf_get_arr_f64_view(&reader, array, &doubles) == RAPIDBUF_OK);
    CHECK(doubles.count == 3 && doubles.data[0] == 1.5 && doubles.data[2] == 1000.0);

    CHECK(rapidbuf_obj_get_array(&reader, root, 12, &array) == RAPIDBUF_OK);
    CHECK(rapidbuf_get_arr_size(&reader, array, &size) == RAPIDBUF_OK && size == 0);
    CHECK(rapidbuf_get_arr_f64_view(&reader, array, &doubles) == RAPIDBUF_OK && doubles.count == 0);
    CHECK(rapidbuf_obj_get_array(&reader, root, 13, &array) == RAPIDBUF_OK);
    CHECK(rapidbuf_get_arr_f64_view(&reader, array, &doubles) == RAPIDBUF_OK);
    CHECK(doubles.count == 0 && doubles.data == NULL);

    rapidbuf_offset_t child = 0;
    CHECK(rapidbuf_obj_get_object(&reader, root, 20, &child) == RAPIDBUF_OK);
    CHECK(rapidbuf_obj_get_string(&reader, child, 100, &string) == RAPIDBUF_OK);
    CHECK(string.size == 6 && std::memcmp(string.data, "nested", 6) == 0);
    rapidbuf_offset_t objects = 0;
    CHECK(rapidbuf_obj_get_array(&reader, child, 101, &objects) == RAPIDBUF_OK);
    rapidbuf_offset_t item = 0;
    CHECK(rapidbuf_get_arr_object(&reader, objects, 0, &item) == RAPIDBUF_OK);
    CHECK(rapidbuf_obj_get_i32(&reader, item, 1, &i32) == RAPIDBUF_OK && i32 == 777);
    CHECK(rapidbuf_get_arr_object(&reader, objects, 1, &item) == RAPIDBUF_OUT_OF_RANGE && item == 0);

    CHECK(rapidbuf_obj_get_array(&reader, root, 30, &array) == RAPIDBUF_OK);
    CHECK(rapidbuf_get_arr_string(&reader, array, 0, &string) == RAPIDBUF_OK && string.size == 5);
    CHECK(rapidbuf_get_arr_string(&reader, array, 1, &string) == RAPIDBUF_OK && string.size == 0);
    CHECK(rapidbuf_get_arr_string(&reader, array, 2, &string) == RAPIDBUF_OK);
    CHECK(string.size == 3 && std::memcmp(string.data, "a\0b", 3) == 0);
    CHECK(rapidbuf_get_arr_string(&reader, array, 3, &string) == RAPIDBUF_OUT_OF_RANGE && string.size == 0);

    CHECK(rapidbuf_obj_get_array(&reader, root, 31, &array) == RAPIDBUF_OK);
    CHECK(rapidbuf_get_arr_bytes(&reader, array, 0, &bytes) == RAPIDBUF_OK && bytes.size == 4);
    CHECK(rapidbuf_get_arr_bytes(&reader, array, 1, &bytes) == RAPIDBUF_OK && bytes.size == 0);
    CHECK(rapidbuf_get_arr_size(&reader, root, &size) == RAPIDBUF_INVALID_HANDLE);
    CHECK(rapidbuf_obj_get_u32(&reader, array, 1, &u32) == RAPIDBUF_INVALID_HANDLE);
    rapidbuf_buf_free(&output);
    CHECK(output.data == NULL && output.size == 0);
}

void test_all_numeric_arrays() {
    rapidbuf_builder_t *builder = NULL;
    rapidbuf_offset_t root = 0;
    CHECK(rapidbuf_builder_create(&builder) == RAPIDBUF_OK);
    const rapidbuf_bool_t bools[] = {0, 2, 1};
    const uint32_t u32[] = {0, 4000000000U};
    const int64_t i64[] = {INT64_MIN, INT64_MAX};
    const uint64_t u64[] = {0, UINT64_MAX};
    const float f32[] = {-0.0f, 3.5f};
    const double f64[] = {0.0, -8.25};
    CHECK(rapidbuf_set_bool_array(builder, 1, bools, 3) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_u32_array(builder, 2, u32, 2) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_i64_array(builder, 3, i64, 2) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_u64_array(builder, 4, u64, 2) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_f32_array(builder, 5, f32, 2) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_f64_array(builder, 6, f64, 2) == RAPIDBUF_OK);
    rapidbuf_buf_t output = {NULL, 0};
    CHECK(rapidbuf_builder_finish(builder, &output) == RAPIDBUF_OK);
    rapidbuf_builder_destroy(builder);

    rapidbuf_reader_t reader = {NULL, 0};
    CHECK(rapidbuf_reader_open(output.data, output.size, &reader, &root) == RAPIDBUF_OK);
    rapidbuf_bool_view_t bool_view = {NULL, 0};
    rapidbuf_u32_view_t u32_view = {NULL, 0};
    rapidbuf_i64_view_t i64_view = {NULL, 0};
    rapidbuf_u64_view_t u64_view = {NULL, 0};
    rapidbuf_f32_view_t f32_view = {NULL, 0};
    rapidbuf_f64_view_t f64_view = {NULL, 0};
    rapidbuf_offset_t array = 0;
    CHECK(rapidbuf_obj_get_array(&reader, root, 1, &array) == RAPIDBUF_OK);
    CHECK(rapidbuf_get_arr_bool_view(&reader, array, &bool_view) == RAPIDBUF_OK);
    CHECK(bool_view.count == 3 && bool_view.data[0] == 0 && bool_view.data[1] == 1 && bool_view.data[2] == 1);
    CHECK(rapidbuf_obj_get_array(&reader, root, 2, &array) == RAPIDBUF_OK);
    CHECK(rapidbuf_get_arr_u32_view(&reader, array, &u32_view) == RAPIDBUF_OK && u32_view.data[1] == 4000000000U);
    CHECK(rapidbuf_obj_get_array(&reader, root, 3, &array) == RAPIDBUF_OK);
    CHECK(rapidbuf_get_arr_i64_view(&reader, array, &i64_view) == RAPIDBUF_OK);
    CHECK(i64_view.data[0] == INT64_MIN && i64_view.data[1] == INT64_MAX);
    CHECK(rapidbuf_obj_get_array(&reader, root, 4, &array) == RAPIDBUF_OK);
    CHECK(rapidbuf_get_arr_u64_view(&reader, array, &u64_view) == RAPIDBUF_OK && u64_view.data[1] == UINT64_MAX);
    CHECK(rapidbuf_obj_get_array(&reader, root, 5, &array) == RAPIDBUF_OK);
    CHECK(rapidbuf_get_arr_f32_view(&reader, array, &f32_view) == RAPIDBUF_OK && f32_view.data[1] == 3.5f);
    CHECK(rapidbuf_obj_get_array(&reader, root, 6, &array) == RAPIDBUF_OK);
    CHECK(rapidbuf_get_arr_f64_view(&reader, array, &f64_view) == RAPIDBUF_OK && f64_view.data[1] == -8.25);
    CHECK(rapidbuf_get_arr_i32_view(&reader, array, NULL) == RAPIDBUF_INVALID_ARGUMENT);
    rapidbuf_buf_free(&output);
}

void test_defaults_duplicates_sparse_ids_and_nested_arrays() {
    rapidbuf_builder_t *builder = NULL;
    rapidbuf_offset_t root = 0;
    CHECK(rapidbuf_builder_create(&builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_bool(builder, 1, 0) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_i32(builder, 2, 0) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_u32(builder, 3, 0) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_i64(builder, 4, 0) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_u64(builder, 5, 0) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_f32(builder, 6, 0.0f) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_f64(builder, 7, 0.0) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_string(builder, 8, "newest", 6) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_u32(builder, 9, 90) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_u32(builder, 9, 9) == RAPIDBUF_INVALID_ARGUMENT);
    CHECK(rapidbuf_set_obj_u32(builder, 8, 80) == RAPIDBUF_INVALID_ARGUMENT);
    CHECK(rapidbuf_set_obj_u32(builder, 32764, 1234) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_u32(builder, 32765, 1) == RAPIDBUF_OUT_OF_RANGE);
    const int32_t ints[] = {-2, 0, 2};
    CHECK(rapidbuf_array_begin(builder, 17) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_begin(builder, RAPIDBUF_NO_FIELD) == RAPIDBUF_OK);
    for (int i = 0; i < 3; ++i) CHECK(rapidbuf_add_arr_i32(builder, ints[i]) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_end(builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_end(builder) == RAPIDBUF_OK);
    rapidbuf_buf_t output = {NULL, 0};
    CHECK(rapidbuf_builder_finish(builder, &output) == RAPIDBUF_OK);
    rapidbuf_builder_destroy(builder);

    rapidbuf_reader_t reader = {NULL, 0};
    CHECK(rapidbuf_reader_open(output.data, output.size, &reader, &root) == RAPIDBUF_OK);
    rapidbuf_bool_t boolean = 1;
    int32_t signed32 = 1;
    uint32_t unsigned32 = 1;
    int64_t signed64 = 1;
    uint64_t unsigned64 = 1;
    float float32 = 1.0f;
    double float64 = 1.0;
    CHECK(rapidbuf_obj_get_bool(&reader, root, 1, &boolean) == RAPIDBUF_OK && boolean == 0);
    CHECK(rapidbuf_obj_get_i32(&reader, root, 2, &signed32) == RAPIDBUF_OK && signed32 == 0);
    CHECK(rapidbuf_obj_get_u32(&reader, root, 3, &unsigned32) == RAPIDBUF_OK && unsigned32 == 0);
    CHECK(rapidbuf_obj_get_i64(&reader, root, 4, &signed64) == RAPIDBUF_OK && signed64 == 0);
    CHECK(rapidbuf_obj_get_u64(&reader, root, 5, &unsigned64) == RAPIDBUF_OK && unsigned64 == 0);
    CHECK(rapidbuf_obj_get_f32(&reader, root, 6, &float32) == RAPIDBUF_OK && float32 == 0.0f);
    CHECK(rapidbuf_obj_get_f64(&reader, root, 7, &float64) == RAPIDBUF_OK && float64 == 0.0);
    CHECK(rapidbuf_obj_get_u32(&reader, root, 9, &unsigned32) == RAPIDBUF_OK && unsigned32 == 90);
    CHECK(rapidbuf_obj_get_u32(&reader, root, 32764, &unsigned32) == RAPIDBUF_OK && unsigned32 == 1234);
    rapidbuf_bool_t present = 0;
    CHECK(rapidbuf_obj_has(&reader, root, 1, &present) == RAPIDBUF_OK && present == 1);
    CHECK(rapidbuf_obj_has(&reader, root, 0, &present) == RAPIDBUF_OK && present == 0);
    signed32 = 1;
    CHECK(rapidbuf_obj_get_i32(&reader, root, 0, &signed32) == RAPIDBUF_OK && signed32 == 0);
    rapidbuf_offset_t outer = 0, inner = 0;
    CHECK(rapidbuf_obj_get_array(&reader, root, 17, &outer) == RAPIDBUF_OK);
    CHECK(rapidbuf_get_arr_array(&reader, outer, 0, &inner) == RAPIDBUF_OK);
    rapidbuf_i32_view_t view = {NULL, 0};
    CHECK(rapidbuf_get_arr_i32_view(&reader, inner, &view) == RAPIDBUF_OK);
    CHECK(view.count == 3 && view.data[0] == -2 && view.data[2] == 2);
    rapidbuf_buf_free(&output);
}

void test_native_flatbuffers_interop() {
    rapidbuf_buf_t output = make_buffer();
    const auto *root = flatbuffers::GetRoot<flatbuffers::Table>(output.data);
    CHECK(root->GetField<uint32_t>(flatbuffers::FieldIndexToOffset(0), 0) == 17);
    CHECK(root->GetField<int32_t>(flatbuffers::FieldIndexToOffset(2), 0) == -1234567);
    const auto *values = root->GetPointer<const flatbuffers::Vector<double> *>(
        flatbuffers::FieldIndexToOffset(10));
    CHECK(values != NULL && values->size() == 3 && values->Get(1) == -2.25);
    const auto *child = root->GetPointer<const flatbuffers::Table *>(
        flatbuffers::FieldIndexToOffset(20));
    const auto *nested = child == NULL ? NULL : child->GetPointer<const flatbuffers::String *>(
        flatbuffers::FieldIndexToOffset(100));
    CHECK(nested != NULL && nested->str() == "nested");
    rapidbuf_buf_free(&output);

    flatbuffers::FlatBufferBuilder fbb;
    const auto text = fbb.CreateString("native");
    const int32_t numbers[] = {4, 5, 6};
    const auto vector = fbb.CreateVector(numbers, 3);
    const auto start = fbb.StartTable();
    fbb.AddElement<uint32_t>(flatbuffers::FieldIndexToOffset(0), 11, 0);
    fbb.AddOffset(flatbuffers::FieldIndexToOffset(1), text);
    fbb.AddOffset(flatbuffers::FieldIndexToOffset(2), vector);
    fbb.Finish(flatbuffers::Offset<void>(fbb.EndTable(start)));

    rapidbuf_reader_t reader = {NULL, 0};
    rapidbuf_offset_t rapidbuf_root = 0;
    CHECK(rapidbuf_reader_open(fbb.GetBufferPointer(), fbb.GetSize(), &reader, &rapidbuf_root) == RAPIDBUF_OK);
    uint32_t number = 0;
    CHECK(rapidbuf_obj_get_u32(&reader, rapidbuf_root, 0, &number) == RAPIDBUF_OK && number == 11);
    rapidbuf_str_view_t string = {NULL, 0};
    CHECK(rapidbuf_obj_get_string(&reader, rapidbuf_root, 1, &string) == RAPIDBUF_OK);
    CHECK(string.size == 6 && std::memcmp(string.data, "native", 6) == 0);
    rapidbuf_offset_t array = 0;
    rapidbuf_i32_view_t view = {NULL, 0};
    CHECK(rapidbuf_obj_get_array(&reader, rapidbuf_root, 2, &array) == RAPIDBUF_OK);
    CHECK(rapidbuf_get_arr_i32_view(&reader, array, &view) == RAPIDBUF_OK);
    CHECK(view.count == 3 && view.data[0] == 4 && view.data[2] == 6);
}

void test_numeric_array_iteration() {
    rapidbuf_builder_t *builder = NULL;
    rapidbuf_offset_t root = 0;
    CHECK(rapidbuf_builder_create(&builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_begin(builder, 1) == RAPIDBUF_OK);
    for (int32_t i = 0; i < 128; ++i) CHECK(rapidbuf_add_arr_i32(builder, i) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_end(builder) == RAPIDBUF_OK);
    rapidbuf_buf_t output = {NULL, 0};
    CHECK(rapidbuf_builder_finish(builder, &output) == RAPIDBUF_OK);
    rapidbuf_builder_destroy(builder);

    rapidbuf_reader_t reader = {NULL, 0};
    CHECK(rapidbuf_reader_open(output.data, output.size, &reader, &root) == RAPIDBUF_OK);
    rapidbuf_offset_t array = 0;
    rapidbuf_i32_view_t values = {NULL, 0};
    CHECK(rapidbuf_obj_get_array(&reader, root, 1, &array) == RAPIDBUF_OK);
    CHECK(rapidbuf_get_arr_i32_view(&reader, array, &values) == RAPIDBUF_OK);
    CHECK(values.count == 128);
    for (uint32_t i = 0; i < values.count; ++i) CHECK(values.data[i] == static_cast<int32_t>(i));
    rapidbuf_buf_free(&output);
}

template <typename T>
void build_stream_array(rapidbuf_builder_t *builder, uint32_t field_id,
                        rapidbuf_status_t (RAPIDBUF_CALL *add)(rapidbuf_builder_t *, T),
                        const std::vector<T> &values) {
    CHECK(rapidbuf_array_begin(builder, field_id) == RAPIDBUF_OK);
    for (T value : values) CHECK(add(builder, value) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_end(builder) == RAPIDBUF_OK);
}

template <typename View, typename T>
void check_stream_array(const rapidbuf_reader_t *reader, rapidbuf_offset_t root, uint32_t field_id,
                        rapidbuf_status_t (RAPIDBUF_CALL *get_view)(
                            const rapidbuf_reader_t *, rapidbuf_offset_t, View *),
                        const std::vector<T> &expected) {
    rapidbuf_offset_t array = 0;
    View view = {NULL, 0};
    CHECK(rapidbuf_obj_get_array(reader, root, field_id, &array) == RAPIDBUF_OK);
    CHECK(get_view(reader, array, &view) == RAPIDBUF_OK);
    CHECK(view.count == expected.size());
    if (view.count != expected.size()) return;
    for (size_t i = 0; i < expected.size(); ++i) CHECK(view.data[i] == expected[i]);
}

void test_all_stream_scalar_arrays() {
    const std::vector<rapidbuf_bool_t> bools = {0, 7, 1};
    const std::vector<rapidbuf_bool_t> expected_bools = {0, 1, 1};
    const std::vector<int32_t> i32 = {-3, 0, 9};
    const std::vector<uint32_t> u32 = {0, 4000000000U};
    const std::vector<int64_t> i64 = {INT64_C(-8000000000), 4};
    const std::vector<uint64_t> u64 = {0, UINT64_MAX};
    const std::vector<float> f32 = {-0.0f, 2.5f};
    const std::vector<double> f64 = {-8.25, 1.0e100};

    rapidbuf_builder_t *builder = NULL;
    CHECK(rapidbuf_builder_create(&builder) == RAPIDBUF_OK);
    build_stream_array(builder, 1, rapidbuf_add_arr_bool, bools);
    build_stream_array(builder, 2, rapidbuf_add_arr_i32, i32);
    build_stream_array(builder, 3, rapidbuf_add_arr_u32, u32);
    build_stream_array(builder, 4, rapidbuf_add_arr_i64, i64);
    build_stream_array(builder, 5, rapidbuf_add_arr_u64, u64);
    build_stream_array(builder, 6, rapidbuf_add_arr_f32, f32);
    build_stream_array(builder, 7, rapidbuf_add_arr_f64, f64);
    rapidbuf_buf_t output = {NULL, 0};
    CHECK(rapidbuf_builder_finish(builder, &output) == RAPIDBUF_OK);
    rapidbuf_builder_destroy(builder);

    rapidbuf_reader_t reader = {NULL, 0};
    rapidbuf_offset_t root = 0;
    CHECK(rapidbuf_reader_open(output.data, output.size, &reader, &root) == RAPIDBUF_OK);
    check_stream_array(&reader, root, 1, rapidbuf_get_arr_bool_view, expected_bools);
    check_stream_array(&reader, root, 2, rapidbuf_get_arr_i32_view, i32);
    check_stream_array(&reader, root, 3, rapidbuf_get_arr_u32_view, u32);
    check_stream_array(&reader, root, 4, rapidbuf_get_arr_i64_view, i64);
    check_stream_array(&reader, root, 5, rapidbuf_get_arr_u64_view, u64);
    check_stream_array(&reader, root, 6, rapidbuf_get_arr_f32_view, f32);
    check_stream_array(&reader, root, 7, rapidbuf_get_arr_f64_view, f64);
    rapidbuf_buf_free(&output);
}

void expect_invalid_open(const uint8_t *data, uint32_t size) {
    rapidbuf_reader_t reader = {data, 1};
    rapidbuf_offset_t root = 1;
    CHECK(rapidbuf_reader_open(data, size, &reader, &root) == RAPIDBUF_INVALID_BUFFER);
    CHECK(reader.data == NULL && reader.size == 0 && root == 0);
}

void probe_reader_fields(const rapidbuf_reader_t *reader, rapidbuf_offset_t root) {
    rapidbuf_bool_t b = 0;
    int32_t i32 = 0;
    uint32_t u32 = 0;
    int64_t i64 = 0;
    uint64_t u64 = 0;
    float f32 = 0.0f;
    double f64 = 0.0;
    rapidbuf_str_view_t str = {NULL, 0};
    rapidbuf_bytes_view_t bytes = {NULL, 0};
    rapidbuf_offset_t child_obj = 0;
    rapidbuf_offset_t child_arr = 0;

    rapidbuf_obj_get_bool(reader, root, 0, &b);
    rapidbuf_obj_get_i32(reader, root, 1, &i32);
    rapidbuf_obj_get_u32(reader, root, 2, &u32);
    rapidbuf_obj_get_i64(reader, root, 3, &i64);
    rapidbuf_obj_get_u64(reader, root, 4, &u64);
    rapidbuf_obj_get_f32(reader, root, 5, &f32);
    rapidbuf_obj_get_f64(reader, root, 6, &f64);
    rapidbuf_obj_get_string(reader, root, 7, &str);
    rapidbuf_obj_get_bytes(reader, root, 8, &bytes);
    if (rapidbuf_obj_get_object(reader, root, 9, &child_obj) == RAPIDBUF_OK) {
        rapidbuf_obj_get_string(reader, child_obj, 0, &str);
        rapidbuf_obj_get_i32(reader, child_obj, 1, &i32);
    }
    if (rapidbuf_obj_get_array(reader, root, 10, &child_arr) == RAPIDBUF_OK) {
        uint32_t count = 0;
        rapidbuf_get_arr_size(reader, child_arr, &count);
        rapidbuf_i32_view_t i32_view = {NULL, 0};
        rapidbuf_get_arr_i32_view(reader, child_arr, &i32_view);
        rapidbuf_get_arr_string(reader, child_arr, 0, &str);
        rapidbuf_get_arr_bytes(reader, child_arr, 0, &bytes);
        rapidbuf_offset_t elem_obj = 0;
        if (rapidbuf_get_arr_object(reader, child_arr, 0, &elem_obj) == RAPIDBUF_OK) {
            rapidbuf_obj_get_i32(reader, elem_obj, 0, &i32);
        }
    }
}

void test_malformed_input_sweep() {
    rapidbuf_buf_t output = make_buffer();
    std::vector<uint8_t> changed(output.data, output.data + output.size);

    // 打开与深层字段读取必须安全拦截截断和字节破坏，绝不越界访问。
    for (uint32_t size = 0; size < output.size; ++size) {
        rapidbuf_reader_t reader = {NULL, 0};
        rapidbuf_offset_t root = 0;
        if (rapidbuf_reader_open(changed.data(), size, &reader, &root) == RAPIDBUF_OK) {
            probe_reader_fields(&reader, root);
        }
    }
    for (uint32_t i = 0; i < output.size; ++i) {
        for (uint32_t mask : {0x01U, 0x7fU, 0x80U, 0xffU}) {
            changed.assign(output.data, output.data + output.size);
            changed[i] ^= static_cast<uint8_t>(mask);
            rapidbuf_reader_t reader = {NULL, 0};
            rapidbuf_offset_t root = 0;
            if (rapidbuf_reader_open(changed.data(), static_cast<uint32_t>(changed.size()), &reader, &root) ==
                RAPIDBUF_OK) {
                probe_reader_fields(&reader, root);
            }
        }
    }
    rapidbuf_buf_free(&output);
}

void test_validation_and_errors() {
    CHECK(rapidbuf_get_abi_version() == 1);
    CHECK(rapidbuf_builder_create(NULL) == RAPIDBUF_INVALID_ARGUMENT);
    CHECK(rapidbuf_reader_open(NULL, 0, NULL, NULL) == RAPIDBUF_INVALID_ARGUMENT);
    int32_t dummy = 0;
    rapidbuf_i32_view_t invalid_view = {&dummy, 1};
    CHECK(rapidbuf_get_arr_i32_view(NULL, 0, &invalid_view) == RAPIDBUF_INVALID_ARGUMENT);
    CHECK(invalid_view.data == NULL && invalid_view.count == 0);

    rapidbuf_buf_t output = make_buffer();
    for (uint32_t size = 0; size < 4; ++size) expect_invalid_open(output.data, size);
    std::vector<uint8_t> changed(output.data, output.data + output.size);
    std::memset(changed.data(), 0xff, 4);
    expect_invalid_open(changed.data(), static_cast<uint32_t>(changed.size()));
    rapidbuf_buf_free(&output);

    rapidbuf_builder_t *builder = NULL;
    CHECK(rapidbuf_builder_create(&builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_string(builder, 1, NULL, 1) == RAPIDBUF_INVALID_ARGUMENT);
    CHECK(rapidbuf_set_obj_u32(builder, 0, 1) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_u32(builder, 32765, 1) == RAPIDBUF_OUT_OF_RANGE);
    CHECK(rapidbuf_object_end(builder) == RAPIDBUF_INVALID_STATE);
    CHECK(rapidbuf_object_begin(builder, RAPIDBUF_NO_FIELD) == RAPIDBUF_OUT_OF_RANGE);
    CHECK(rapidbuf_object_begin(builder, 2) == RAPIDBUF_OK);
    CHECK(rapidbuf_builder_finish(builder, &output) == RAPIDBUF_INVALID_STATE);
    CHECK(rapidbuf_object_end(builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_begin(builder, 3) == RAPIDBUF_OK);
    CHECK(rapidbuf_add_arr_i32(builder, 1) == RAPIDBUF_OK);
    CHECK(rapidbuf_add_arr_f64(builder, 1.0) == RAPIDBUF_TYPE_MISMATCH);
    CHECK(rapidbuf_set_obj_u32(builder, 3, 1) == RAPIDBUF_INVALID_STATE);
    const int32_t bad_arr[1] = {1};
    CHECK(rapidbuf_set_i32_array(builder, RAPIDBUF_NO_FIELD, bad_arr, 1) == RAPIDBUF_INVALID_STATE);
    CHECK(rapidbuf_array_end(builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_builder_finish(builder, &output) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_u32(builder, 1, 1) == RAPIDBUF_INVALID_STATE);
    rapidbuf_buf_free(&output);
    rapidbuf_builder_destroy(builder);
}

void test_finish_view() {
    rapidbuf_builder_t *builder = NULL;
    CHECK(rapidbuf_builder_create(&builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_i32(builder, 1, 42) == RAPIDBUF_OK);
    const int32_t vals[3] = {10, 20, 30};
    CHECK(rapidbuf_set_i32_array(builder, 2, vals, 3) == RAPIDBUF_OK);
    rapidbuf_bytes_view_t view = {NULL, 0};
    CHECK(rapidbuf_builder_finish_view(builder, &view) == RAPIDBUF_OK);
    CHECK(view.data != NULL && view.size > 0);
    rapidbuf_bytes_view_t secondView = {NULL, 0};
    CHECK(rapidbuf_builder_finish_view(builder, &secondView) == RAPIDBUF_INVALID_STATE);

    rapidbuf_reader_t reader = {NULL, 0};
    rapidbuf_offset_t root = 0;
    CHECK(rapidbuf_reader_open(view.data, view.size, &reader, &root) == RAPIDBUF_OK);
    int32_t field1 = 0;
    CHECK(rapidbuf_obj_get_i32(&reader, root, 1, &field1) == RAPIDBUF_OK && field1 == 42);
    rapidbuf_offset_t arr = 0;
    CHECK(rapidbuf_obj_get_array(&reader, root, 2, &arr) == RAPIDBUF_OK);
    rapidbuf_i32_view_t arrView = {NULL, 0};
    CHECK(rapidbuf_get_arr_i32_view(&reader, arr, &arrView) == RAPIDBUF_OK);
    CHECK(arrView.count == 3 && arrView.data[0] == 10 && arrView.data[1] == 20 && arrView.data[2] == 30);
    rapidbuf_builder_destroy(builder);
}

void test_cpp_oop_wrapper() {
    rapidbuf::Builder builder;
    CHECK(builder.valid());
    CHECK(builder.beginObject(0));
    CHECK(builder.setUint32(0, 7U));
    std::vector<int32_t> nestedI32s;
    nestedI32s.push_back(-5);
    nestedI32s.push_back(9);
    CHECK(builder.setInt32Array(1, nestedI32s));
    CHECK(builder.endObject());
    CHECK(builder.setBool(1, true));
    CHECK(builder.setInt32(2, -123));
    CHECK(builder.setUint32(3, 456U));
    CHECK(builder.setFloat64(4, 3.25));
    CHECK(builder.setString(5, std::string("hello")));
    std::vector<uint32_t> u32s;
    u32s.push_back(10U);
    u32s.push_back(20U);
    CHECK(builder.setUint32Array(6, u32s));
    std::vector<std::string> strs;
    strs.push_back("a");
    strs.push_back("bc");
    CHECK(builder.setStringArray(7, strs));
    std::vector<std::vector<uint8_t> > blobs(2);
    blobs[0].push_back(1U);
    blobs[0].push_back(2U);
    blobs[1].push_back(255U);
    CHECK(builder.setBytesArray(8, blobs));

    rapidbuf_bytes_view_t view = {NULL, 0U};
    CHECK(builder.finishView(view));
    CHECK(view.data != NULL && view.size > 0U);

    rapidbuf::Reader reader(view.data, view.size);
    CHECK(reader.valid());
    rapidbuf_offset_t header = 0U;
    uint32_t ver = 0U;
    std::vector<int32_t> nestedOut;
    CHECK(reader.getObject(0, header));
    CHECK(reader.getUint32(header, 0, ver) && ver == 7U);
    CHECK(reader.getInt32Array(header, 1, nestedOut) && nestedOut.size() == 2U && nestedOut[0] == -5 && nestedOut[1] == 9);
    bool b = false;
    int32_t i = 0;
    uint32_t u = 0U;
    double d = 0.0;
    std::string s;
    std::vector<uint32_t> u32Out;
    std::vector<std::string> strOut;
    std::vector<std::vector<uint8_t> > blobsOut;
    CHECK(reader.getBool(1, b) && b);
    CHECK(reader.getInt32(2, i) && i == -123);
    CHECK(reader.getUint32(3, u) && u == 456U);
    CHECK(reader.getFloat64(4, d) && d == 3.25);
    CHECK(reader.getString(5, s) && s == "hello");
    CHECK(reader.getUint32Array(6, u32Out) && u32Out.size() == 2U && u32Out[0] == 10U && u32Out[1] == 20U);
    rapidbuf_u32_view_t u32View = {NULL, 0U};
    CHECK(reader.getUint32View(6, u32View) && u32View.count == 2U && u32View.data[0] == 10U && u32View.data[1] == 20U);
    rapidbuf_offset_t u32Arr = 0U;
    CHECK(reader.getArray(6, u32Arr) && reader.readUint32View(u32Arr, u32View) && u32View.count == 2U);
    rapidbuf_i32_view_t nestedI32View = {NULL, 0U};
    CHECK(reader.getInt32View(header, 1, nestedI32View) && nestedI32View.count == 2U && nestedI32View.data[0] == -5);
    CHECK(reader.getStringArray(7, strOut) && strOut.size() == 2U && strOut[0] == "a" && strOut[1] == "bc");
    CHECK(reader.getBytesArray(8, blobsOut) && blobsOut.size() == 2U &&
          blobsOut[0].size() == 2U && blobsOut[0][0] == 1U && blobsOut[0][1] == 2U &&
          blobsOut[1].size() == 1U && blobsOut[1][0] == 255U);

    // Missing array fields must return true with empty containers/views (matching TS / C# / Python).
    u32Out.push_back(77U);
    strOut.push_back("stale");
    blobsOut.resize(1U);
    u32View.count = 99U;
    CHECK(reader.getUint32Array(999, u32Out) && u32Out.empty());
    CHECK(reader.getUint32View(999, u32View) && u32View.data == NULL && u32View.count == 0U);
    CHECK(reader.getStringArray(999, strOut) && strOut.empty());
    CHECK(reader.getBytesArray(999, blobsOut) && blobsOut.empty());

    // Zero-copy string / bytes views.
    rapidbuf_str_view_t strView = {NULL, 0U};
    rapidbuf_offset_t strArr = 0U;
    rapidbuf_offset_t bytesArr = 0U;
    CHECK(reader.getArray(7, strArr) && reader.getArray(8, bytesArr));
    CHECK(reader.getStringView(5, strView) && strView.size == 5U && std::memcmp(strView.data, "hello", 5U) == 0);
    CHECK(reader.getArrayStringView(strArr, 1, strView) && strView.size == 2U && std::memcmp(strView.data, "bc", 2U) == 0);
    rapidbuf_bytes_view_t bytesView = {NULL, 0U};
    CHECK(reader.getArrayBytesView(bytesArr, 1, bytesView) && bytesView.size == 1U && bytesView.data[0] == 255U);

    // Builder reset(), explicit zero/false retention, and 2D nested arrays.
    CHECK(builder.reset());
    CHECK(builder.setBool(1, false));
    CHECK(builder.setInt32(2, 0));
    CHECK(builder.beginArray(3));
    CHECK(builder.beginArray() && builder.addFloat64(1.5) && builder.addFloat64(1.5) && builder.endArray());
    CHECK(builder.beginArray() && builder.addFloat64(-2.5) && builder.addFloat64(-2.5) && builder.addFloat64(-2.5) && builder.endArray());
    CHECK(builder.endArray());
    CHECK(builder.finishView(view));

    rapidbuf::Reader r2(view.data, view.size);
    CHECK(r2.valid());
    CHECK(r2.has(1) && r2.has(2) && !r2.has(99));
    // Explicit false/0 must overwrite caller non-zero defaults and return true;
    // missing scalar/bytes fields must return false and preserve caller non-zero defaults.
    bool defaultTrue = true;
    int32_t defaultNonZero = 100;
    CHECK(r2.getBool(1, defaultTrue) && !defaultTrue);
    CHECK(r2.getInt32(2, defaultNonZero) && defaultNonZero == 0);
    bool keepTrue = true;
    int32_t keepI32 = 42;
    uint32_t keepU32 = 100U;
    double keepF64 = 10.5;
    std::vector<uint8_t> keepBytes(2U, 9U);
    CHECK(!r2.getBool(99, keepTrue) && keepTrue);
    CHECK(!r2.getInt32(99, keepI32) && keepI32 == 42);
    CHECK(!r2.getUint32(99, keepU32) && keepU32 == 100U);
    CHECK(!r2.getFloat64(99, keepF64) && keepF64 == 10.5);
    CHECK(!r2.getBytes(99, keepBytes) && keepBytes.size() == 2U && keepBytes[0] == 9U);
    rapidbuf_offset_t matArr = 0U;
    rapidbuf_offset_t r0 = 0U;
    rapidbuf_offset_t r1 = 0U;
    rapidbuf_f64_view_t rv = {NULL, 0U};
    CHECK(r2.getArray(3, matArr));
    CHECK(r2.getArrayArray(matArr, 0, r0) && r2.readFloat64View(r0, rv) && rv.count == 2U && rv.data[0] == 1.5);
    CHECK(r2.getArrayArray(matArr, 1, r1) && r2.readFloat64View(r1, rv) && rv.count == 3U && rv.data[2] == -2.5);

    // Null pointer with non-zero length must fail sticky check; C-str / vector add overloads must work.
    CHECK(builder.reset());
    CHECK(!builder.beginObject() && !builder.valid());
    CHECK(builder.reset());
    CHECK(!builder.beginArray() && !builder.valid());
    CHECK(builder.reset());
    CHECK(!builder.beginObject(RAPIDBUF_NO_FIELD) && !builder.valid());
    CHECK(builder.reset());
    CHECK(builder.beginArray(1) && !builder.beginObject(0U) && !builder.valid());
    CHECK(builder.reset());
    CHECK(builder.beginArray(1) && !builder.beginObject(RAPIDBUF_NO_FIELD) && !builder.valid());
    CHECK(builder.reset());
    CHECK(!builder.setString(1, NULL, 5U) && !builder.valid());
    CHECK(builder.reset());
    CHECK(builder.beginArray(1) && !builder.addString(NULL, 3U) && !builder.valid());
    CHECK(builder.reset());
    CHECK(builder.setString(1, static_cast<const char *>(NULL), 0U));
    CHECK(builder.beginArray(2) && builder.addString("cstr") && builder.addString(static_cast<const char *>(NULL)) && builder.endArray());
    std::vector<uint8_t> rawElem(2U, 7U);
    CHECK(builder.beginArray(3) && builder.addBytes(rawElem) && builder.endArray());
    CHECK(builder.finishView(view));
    rapidbuf::Reader r3(view.data, view.size);
    std::vector<std::string> cstrsOut;
    std::vector<std::vector<uint8_t> > rawElemsOut;
    CHECK(r3.getStringArray(2, cstrsOut) && cstrsOut.size() == 2U && cstrsOut[0] == "cstr" && cstrsOut[1].empty());
    CHECK(r3.getBytesArray(3, rawElemsOut) && rawElemsOut.size() == 1U && rawElemsOut[0].size() == 2U && rawElemsOut[0][0] == 7U);
}

void test_table_inline_overflow_guard() {
    rapidbuf_builder_t *builder = NULL;
    CHECK(rapidbuf_builder_create(&builder) == RAPIDBUF_OK);
    // 8192 non-zero double fields => 65536 inline bytes + 4-byte soffset > 0xFFFF.
    for (uint32_t i = 0; i < 8192U; ++i) {
        CHECK(rapidbuf_set_obj_f64(builder, i, 1.0) == RAPIDBUF_OK);
    }
    rapidbuf_buf_t out = {NULL, 0U};
    CHECK(rapidbuf_builder_finish(builder, &out) == RAPIDBUF_OUT_OF_RANGE);
    CHECK(out.data == NULL && out.size == 0U);
    rapidbuf_builder_destroy(builder);
}

void test_corrupt_vtable_slots_and_unaligned_arrays() {
    // 1. Vtable slot overlapping soffset_t header (< 4) must return RAPIDBUF_INVALID_BUFFER.
    const uint8_t corrupt_overlap[] = {
        12, 0, 0, 0, // root table at 12
        6, 0,        // vtable_size = 6
        8, 0,        // object_size = 8
        2, 0,        // slot 0 = 2 (invalid: overlaps soffset_t [0..3])
        0, 0,
        8, 0, 0, 0,  // soffset = 8 -> vtable at 4
        42, 0, 0, 0
    };
    rapidbuf_reader_t reader = {NULL, 0};
    rapidbuf_offset_t root = 0;
    CHECK(rapidbuf_reader_open(corrupt_overlap, sizeof(corrupt_overlap), &reader, &root) == RAPIDBUF_OK);
    rapidbuf_bool_t present = RAPIDBUF_TRUE;
    int32_t i32 = 99;
    CHECK(rapidbuf_obj_has(&reader, root, 0, &present) == RAPIDBUF_INVALID_BUFFER && present == RAPIDBUF_FALSE);
    CHECK(rapidbuf_obj_get_i32(&reader, root, 0, &i32) == RAPIDBUF_INVALID_BUFFER && i32 == 0);

    // 2. Vtable slot exceeding table's declared object_size must return RAPIDBUF_INVALID_BUFFER.
    const uint8_t corrupt_past_obj[] = {
        12, 0, 0, 0,
        6, 0,
        8, 0,        // object_size = 8
        6, 0,        // slot 0 = 6 (6 + 4 = 10 > object_size 8)
        0, 0,
        8, 0, 0, 0,
        1, 2, 3, 4,
        5, 6, 7, 8   // trailing bytes inside buffer, but outside declared table
    };
    CHECK(rapidbuf_reader_open(corrupt_past_obj, sizeof(corrupt_past_obj), &reader, &root) == RAPIDBUF_OK);
    CHECK(rapidbuf_obj_get_i32(&reader, root, 0, &i32) == RAPIDBUF_INVALID_BUFFER);

    // 3. Vtable slot pointing past buffer end must fail rapidbuf_obj_has and rapidbuf::Reader::has.
    const uint8_t corrupt_has_oob[] = {
        12, 0, 0, 0,
        6, 0,
        8, 0,
        0xff, 0x7f,  // slot 0 = 32767
        0, 0,
        8, 0, 0, 0,
        1, 2, 3, 4
    };
    CHECK(rapidbuf_reader_open(corrupt_has_oob, sizeof(corrupt_has_oob), &reader, &root) == RAPIDBUF_OK);
    CHECK(rapidbuf_obj_has(&reader, root, 0, &present) == RAPIDBUF_INVALID_BUFFER && present == RAPIDBUF_FALSE);
    rapidbuf::Reader oopCorrupt(corrupt_has_oob, sizeof(corrupt_has_oob));
    CHECK(oopCorrupt.valid() && !oopCorrupt.has(0));

    // 4. Unaligned input buffers (+1, +3, +4, +7) must safely copy scalar arrays without alignment UB.
    rapidbuf::Builder builder;
    std::vector<uint8_t> boolIn(3);
    boolIn[0] = 1U; boolIn[1] = 0U; boolIn[2] = 1U;
    std::vector<int32_t> i32In(2);
    i32In[0] = -12345; i32In[1] = 67890;
    std::vector<int64_t> i64In(2);
    i64In[0] = INT64_C(-9000000000); i64In[1] = INT64_C(9000000000);
    std::vector<double> f64In(3);
    f64In[0] = 1.5; f64In[1] = -2.25; f64In[2] = 1024.75;
    CHECK(builder.setBoolArray(0, boolIn));
    CHECK(builder.setInt32Array(1, i32In));
    CHECK(builder.setInt64Array(2, i64In));
    CHECK(builder.setFloat64Array(3, f64In));
    rapidbuf_bytes_view_t view = {NULL, 0U};
    CHECK(builder.finishView(view));

    const uint32_t shifts[] = {1U, 3U, 4U, 7U};
    for (size_t s = 0; s < sizeof(shifts) / sizeof(shifts[0]); ++s) {
        const uint32_t shift = shifts[s];
        std::vector<uint8_t> padded(view.size + shift, 0xAAU);
        std::memcpy(&padded[shift], view.data, view.size);
        rapidbuf::Reader unaligned(&padded[shift], view.size);
        CHECK(unaligned.valid());
        std::vector<uint8_t> boolOut;
        std::vector<int32_t> i32Out;
        std::vector<int64_t> i64Out;
        std::vector<double> f64Out;
        CHECK(unaligned.getBoolArray(0, boolOut) && boolOut == boolIn);
        CHECK(unaligned.getInt32Array(1, i32Out) && i32Out == i32In);
        CHECK(unaligned.getInt64Array(2, i64Out) && i64Out == i64In);
        CHECK(unaligned.getFloat64Array(3, f64Out) && f64Out == f64In);
    }
}

} // namespace

int main() {
    test_round_trip();
    test_all_numeric_arrays();
    test_defaults_duplicates_sparse_ids_and_nested_arrays();
    test_numeric_array_iteration();
    test_all_stream_scalar_arrays();
    test_native_flatbuffers_interop();
    test_validation_and_errors();
    test_finish_view();
    test_cpp_oop_wrapper();
    test_table_inline_overflow_guard();
    test_corrupt_vtable_slots_and_unaligned_arrays();
    test_malformed_input_sweep();
    if (failures != 0) {
        std::fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    std::puts("rapidbuf direct reader tests passed");
    return 0;
}
