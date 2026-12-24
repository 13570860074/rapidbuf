#include "rapidbuf.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

int failures = 0;

#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #expr); \
    ++failures; } } while (0)

rapidbuf_offset_t array_field(const rapidbuf_reader_t *reader, rapidbuf_offset_t object, uint32_t id) {
    rapidbuf_offset_t value = 0;
    CHECK(rapidbuf_obj_get_array(reader, object, id, &value) == RAPIDBUF_OK);
    return value;
}

rapidbuf_buf_t build_sample() {
    rapidbuf_builder_t *builder = NULL;
    CHECK(rapidbuf_builder_create(&builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_u32(builder, 0, 17) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_bool(builder, 1, 0) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_i32(builder, 2, -1234567) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_u32(builder, 3, 42) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_i64(builder, 4, INT64_C(-8000000000)) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_u64(builder, 5, UINT64_C(15000000000)) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_f32(builder, 6, 1.25f) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_f64(builder, 7, -123.5) == RAPIDBUF_OK);
    const char text[] = {'a', '\0', 'b'};
    CHECK(rapidbuf_set_obj_string(builder, 8, text, 3) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_string(builder, 9, NULL, 0) == RAPIDBUF_OK);
    const uint8_t bytes[] = {0, 1, 2, 255};
    CHECK(rapidbuf_set_obj_bytes(builder, 10, bytes, 4) == RAPIDBUF_OK);

    const double doubles[] = {1.5, -2.25, 1000.0};
    CHECK(rapidbuf_set_f64_array(builder, 11, doubles, 3) == RAPIDBUF_OK);
    const int32_t ints[] = {-1, 0, 1};
    CHECK(rapidbuf_set_i32_array(builder, 12, ints, 3) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_begin(builder, 13) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_end(builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_f64_array(builder, 14, NULL, 0) == RAPIDBUF_OK);
    const rapidbuf_bool_t bools[] = {1, 0, 1};
    CHECK(rapidbuf_set_bool_array(builder, 15, bools, 3) == RAPIDBUF_OK);
    const int64_t i64s[] = {INT64_MIN, 4};
    CHECK(rapidbuf_set_i64_array(builder, 16, i64s, 2) == RAPIDBUF_OK);
    const uint64_t u64s[] = {0, UINT64_MAX};
    CHECK(rapidbuf_set_u64_array(builder, 17, u64s, 2) == RAPIDBUF_OK);
    const float f32s[] = {-0.0f, 2.5f};
    CHECK(rapidbuf_set_f32_array(builder, 18, f32s, 2) == RAPIDBUF_OK);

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
    CHECK(rapidbuf_array_begin(builder, 32) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_begin(builder, RAPIDBUF_NO_FIELD) == RAPIDBUF_OK);
    CHECK(rapidbuf_add_arr_i32(builder, 1) == RAPIDBUF_OK);
    CHECK(rapidbuf_add_arr_i32(builder, 2) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_end(builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_begin(builder, RAPIDBUF_NO_FIELD) == RAPIDBUF_OK);
    CHECK(rapidbuf_add_arr_i32(builder, 3) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_end(builder) == RAPIDBUF_OK);
    CHECK(rapidbuf_array_end(builder) == RAPIDBUF_OK);

    CHECK(rapidbuf_set_obj_i32(builder, 41, 0) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_u32(builder, 42, 0) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_i64(builder, 43, 0) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_u64(builder, 44, 0) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_f32(builder, 45, 0) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_f64(builder, 46, 0) == RAPIDBUF_OK);
    CHECK(rapidbuf_set_obj_u32(builder, 32764, 1234) == RAPIDBUF_OK);

    rapidbuf_buf_t output = {NULL, 0};
    CHECK(rapidbuf_builder_finish(builder, &output) == RAPIDBUF_OK);
    rapidbuf_builder_destroy(builder);
    return output;
}

void check_sample(const uint8_t *data, uint32_t size) {
    rapidbuf_reader_t reader = {NULL, 0};
    rapidbuf_offset_t root = 0;
    CHECK(rapidbuf_reader_open(data, size, &reader, &root) == RAPIDBUF_OK);
    if (root == 0) return;
    rapidbuf_bool_t boolean = 1;
    int32_t i32 = 0;
    uint32_t u32 = 0;
    int64_t i64 = 0;
    uint64_t u64 = 0;
    float f32 = 0;
    double f64 = 0;
    CHECK(rapidbuf_obj_get_u32(&reader, root, 0, &u32) == RAPIDBUF_OK && u32 == 17);
    CHECK(rapidbuf_obj_get_bool(&reader, root, 1, &boolean) == RAPIDBUF_OK && boolean == 0);
    CHECK(rapidbuf_obj_get_i32(&reader, root, 2, &i32) == RAPIDBUF_OK && i32 == -1234567);
    CHECK(rapidbuf_obj_get_u32(&reader, root, 3, &u32) == RAPIDBUF_OK && u32 == 42);
    CHECK(rapidbuf_obj_get_i64(&reader, root, 4, &i64) == RAPIDBUF_OK && i64 == INT64_C(-8000000000));
    CHECK(rapidbuf_obj_get_u64(&reader, root, 5, &u64) == RAPIDBUF_OK && u64 == UINT64_C(15000000000));
    CHECK(rapidbuf_obj_get_f32(&reader, root, 6, &f32) == RAPIDBUF_OK && f32 == 1.25f);
    CHECK(rapidbuf_obj_get_f64(&reader, root, 7, &f64) == RAPIDBUF_OK && f64 == -123.5);
    rapidbuf_str_view_t string = {NULL, 0};
    CHECK(rapidbuf_obj_get_string(&reader, root, 8, &string) == RAPIDBUF_OK);
    CHECK(string.size == 3 && std::memcmp(string.data, "a\0b", 3) == 0);
    CHECK(rapidbuf_obj_get_string(&reader, root, 9, &string) == RAPIDBUF_OK && string.size == 0);
    rapidbuf_bytes_view_t bytes = {NULL, 0};
    CHECK(rapidbuf_obj_get_bytes(&reader, root, 10, &bytes) == RAPIDBUF_OK);
    CHECK(bytes.size == 4 && bytes.data[0] == 0 && bytes.data[3] == 255);

    rapidbuf_f64_view_t f64_view = {NULL, 0};
    CHECK(rapidbuf_get_arr_f64_view(&reader, array_field(&reader, root, 11), &f64_view) == RAPIDBUF_OK);
    CHECK(f64_view.count == 3 && f64_view.data[1] == -2.25);
    rapidbuf_i32_view_t i32_view = {NULL, 0};
    CHECK(rapidbuf_get_arr_i32_view(&reader, array_field(&reader, root, 12), &i32_view) == RAPIDBUF_OK);
    CHECK(i32_view.count == 3 && i32_view.data[2] == 1);
    uint32_t count = 1;
    CHECK(rapidbuf_get_arr_size(&reader, array_field(&reader, root, 13), &count) == RAPIDBUF_OK && count == 0);
    CHECK(rapidbuf_get_arr_f64_view(&reader, array_field(&reader, root, 14), &f64_view) == RAPIDBUF_OK && f64_view.count == 0);
    rapidbuf_bool_view_t bool_view = {NULL, 0};
    CHECK(rapidbuf_get_arr_bool_view(&reader, array_field(&reader, root, 15), &bool_view) == RAPIDBUF_OK);
    CHECK(bool_view.count == 3 && bool_view.data[0] == 1 && bool_view.data[1] == 0);
    rapidbuf_i64_view_t i64_view = {NULL, 0};
    CHECK(rapidbuf_get_arr_i64_view(&reader, array_field(&reader, root, 16), &i64_view) == RAPIDBUF_OK);
    CHECK(i64_view.count == 2 && i64_view.data[0] == INT64_MIN && i64_view.data[1] == 4);
    rapidbuf_u64_view_t u64_view = {NULL, 0};
    CHECK(rapidbuf_get_arr_u64_view(&reader, array_field(&reader, root, 17), &u64_view) == RAPIDBUF_OK);
    CHECK(u64_view.count == 2 && u64_view.data[1] == UINT64_MAX);
    rapidbuf_f32_view_t f32_view = {NULL, 0};
    CHECK(rapidbuf_get_arr_f32_view(&reader, array_field(&reader, root, 18), &f32_view) == RAPIDBUF_OK);
    CHECK(f32_view.count == 2 && f32_view.data[1] == 2.5f);

    rapidbuf_offset_t child = 0;
    CHECK(rapidbuf_obj_get_object(&reader, root, 20, &child) == RAPIDBUF_OK);
    CHECK(rapidbuf_obj_get_string(&reader, child, 100, &string) == RAPIDBUF_OK);
    CHECK(string.size == 6 && std::memcmp(string.data, "nested", 6) == 0);
    const rapidbuf_offset_t objects = array_field(&reader, child, 101);
    rapidbuf_offset_t item = 0;
    CHECK(rapidbuf_get_arr_object(&reader, objects, 0, &item) == RAPIDBUF_OK);
    CHECK(rapidbuf_obj_get_i32(&reader, item, 1, &i32) == RAPIDBUF_OK && i32 == 777);

    const rapidbuf_offset_t strings = array_field(&reader, root, 30);
    CHECK(rapidbuf_get_arr_string(&reader, strings, 0, &string) == RAPIDBUF_OK && string.size == 5);
    CHECK(rapidbuf_get_arr_string(&reader, strings, 1, &string) == RAPIDBUF_OK && string.size == 0);
    CHECK(rapidbuf_get_arr_string(&reader, strings, 2, &string) == RAPIDBUF_OK && string.size == 3);
    const rapidbuf_offset_t blobs = array_field(&reader, root, 31);
    CHECK(rapidbuf_get_arr_bytes(&reader, blobs, 0, &bytes) == RAPIDBUF_OK && bytes.size == 4);
    CHECK(rapidbuf_get_arr_bytes(&reader, blobs, 1, &bytes) == RAPIDBUF_OK && bytes.size == 0);
    const rapidbuf_offset_t nested = array_field(&reader, root, 32);
    rapidbuf_offset_t nested_values = 0;
    CHECK(rapidbuf_get_arr_array(&reader, nested, 0, &nested_values) == RAPIDBUF_OK);
    CHECK(rapidbuf_get_arr_i32_view(&reader, nested_values, &i32_view) == RAPIDBUF_OK);
    CHECK(i32_view.count == 2 && i32_view.data[0] == 1 && i32_view.data[1] == 2);
    CHECK(rapidbuf_get_arr_array(&reader, nested, 1, &nested_values) == RAPIDBUF_OK);
    CHECK(rapidbuf_get_arr_i32_view(&reader, nested_values, &i32_view) == RAPIDBUF_OK);
    CHECK(i32_view.count == 1 && i32_view.data[0] == 3);

    CHECK(rapidbuf_obj_get_i32(&reader, root, 41, &i32) == RAPIDBUF_OK && i32 == 0);
    CHECK(rapidbuf_obj_get_u32(&reader, root, 42, &u32) == RAPIDBUF_OK && u32 == 0);
    CHECK(rapidbuf_obj_get_i64(&reader, root, 43, &i64) == RAPIDBUF_OK && i64 == 0);
    CHECK(rapidbuf_obj_get_u64(&reader, root, 44, &u64) == RAPIDBUF_OK && u64 == 0);
    CHECK(rapidbuf_obj_get_f32(&reader, root, 45, &f32) == RAPIDBUF_OK && f32 == 0);
    CHECK(rapidbuf_obj_get_f64(&reader, root, 46, &f64) == RAPIDBUF_OK && f64 == 0);
    CHECK(rapidbuf_obj_get_u32(&reader, root, 32764, &u32) == RAPIDBUF_OK && u32 == 1234);
}

bool write_buffer(const char *path) {
    rapidbuf_buf_t output = build_sample();
    std::ofstream stream(path, std::ios::binary);
    stream.write(reinterpret_cast<const char *>(output.data), output.size);
    const bool ok = stream.good() && failures == 0;
    rapidbuf_buf_free(&output);
    return ok;
}

bool check_buffer(const char *path) {
    std::ifstream stream(path, std::ios::binary);
    const std::vector<uint8_t> data((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    check_sample(data.data(), static_cast<uint32_t>(data.size()));
    return failures == 0;
}

} // namespace

int main(int argc, char **argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: interop write|check <path>\n");
        return 2;
    }
    const std::string mode = argv[1];
    const bool ok = mode == "write" ? write_buffer(argv[2])
        : mode == "check" ? check_buffer(argv[2]) : false;
    if (!ok) {
        std::fprintf(stderr, "C++/TS interop failed (%d checks)\n", failures);
        return 1;
    }
    return 0;
}
