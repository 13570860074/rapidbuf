#include "rapidbuf.h"

#include <flatbuffers/flatbuffer_builder.h>
#include <flatbuffers/verifier.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#if defined(_MSC_VER)
#include <intrin.h>
#define BENCHMARK_NOINLINE __declspec(noinline)
#else
#define BENCHMARK_NOINLINE __attribute__((noinline))
#endif

namespace {

using flatbuffers::FlatBufferBuilder;
using flatbuffers::Table;
using Clock = std::chrono::steady_clock;

const uint32_t kU32 = 1;
const uint32_t kI64 = 2;
const uint32_t kF64 = 3;
const uint32_t kString = 4;
const uint32_t kBytes = 5;
const uint32_t kF64Array = 6;
const uint32_t kChild = 7;
const uint32_t kI32Array = 8;
const char kText[] = "rapidbuf vs native flatbuffers";
const char kNestedText[] = "nested";
constexpr double kCalibrationTargetNs = 10000000.0;
constexpr double kMeasurementTargetNs = 40000000.0;
constexpr int kTimingRounds = 7;

struct Sample {
    std::vector<uint8_t> bytes;
    std::vector<double> doubles;
    std::vector<int32_t> ints;

    Sample() {
        for (uint32_t i = 0; i < 64; ++i) bytes.push_back(static_cast<uint8_t>(i * 3U));
        for (uint32_t i = 0; i < 128; ++i) doubles.push_back(static_cast<double>(i) * 0.25 - 7.0);
        for (int32_t i = 0; i < 32; ++i) ints.push_back(i * 17 - 100);
    }
};

const Sample g_sample;
volatile uint64_t g_sink = 0;

[[noreturn]] void fail(const char *message) {
    std::fprintf(stderr, "benchmark error: %s\n", message);
    std::exit(2);
}

void require(bool condition, const char *message) {
    if (!condition) fail(message);
}

void check(rapidbuf_status_t status) {
    if (status != RAPIDBUF_OK) fail("Rapidbuf C API returned an error");
}

flatbuffers::voffset_t slot(uint32_t field_id) {
    return flatbuffers::FieldIndexToOffset(static_cast<flatbuffers::voffset_t>(field_id));
}

struct OwnedBuffer {
    uint8_t *data;
    uint32_t size;
};

rapidbuf_buf_t build_rapidbuf() {
    rapidbuf_builder_t *builder = NULL;
    check(rapidbuf_builder_create(&builder));
    check(rapidbuf_set_obj_u32(builder, kU32, 42));
    check(rapidbuf_set_obj_i64(builder, kI64, INT64_C(-8000000000)));
    check(rapidbuf_set_obj_f64(builder, kF64, 3.25));
    check(rapidbuf_set_obj_string(builder, kString, kText, sizeof(kText) - 1));
    check(rapidbuf_set_obj_bytes(builder, kBytes, g_sample.bytes.data(),
                                 static_cast<uint32_t>(g_sample.bytes.size())));
    check(rapidbuf_set_f64_array(builder, kF64Array, g_sample.doubles.data(),
                                     static_cast<uint32_t>(g_sample.doubles.size())));
    check(rapidbuf_object_begin(builder, kChild));
    check(rapidbuf_set_obj_u32(builder, 1, 7));
    check(rapidbuf_set_obj_string(builder, 2, kNestedText, sizeof(kNestedText) - 1));
    check(rapidbuf_object_end(builder));
    check(rapidbuf_set_i32_array(builder, kI32Array, g_sample.ints.data(),
                                     static_cast<uint32_t>(g_sample.ints.size())));
    rapidbuf_buf_t output = {NULL, 0};
    check(rapidbuf_builder_finish(builder, &output));
    rapidbuf_builder_destroy(builder);
    return output;
}

OwnedBuffer build_native() {
    FlatBufferBuilder fbb;
    const auto text = fbb.CreateString(kText, sizeof(kText) - 1);
    const auto bytes = fbb.CreateVector(g_sample.bytes);
    const auto doubles = fbb.CreateVector(g_sample.doubles);
    const auto ints = fbb.CreateVector(g_sample.ints);
    const auto nested_text = fbb.CreateString(kNestedText, sizeof(kNestedText) - 1);

    const auto child_start = fbb.StartTable();
    fbb.AddElement<uint32_t>(slot(1), 7, 0);
    fbb.AddOffset(slot(2), nested_text);
    const auto child = fbb.EndTable(child_start);

    const auto root_start = fbb.StartTable();
    fbb.AddElement<uint32_t>(slot(kU32), 42, 0);
    fbb.AddElement<int64_t>(slot(kI64), INT64_C(-8000000000), 0);
    fbb.AddElement<double>(slot(kF64), 3.25, 0.0);
    fbb.AddOffset(slot(kString), text);
    fbb.AddOffset(slot(kBytes), bytes);
    fbb.AddOffset(slot(kF64Array), doubles);
    fbb.AddOffset(slot(kChild), flatbuffers::Offset<void>(child));
    fbb.AddOffset(slot(kI32Array), ints);
    const auto root = fbb.EndTable(root_start);
    fbb.Finish(flatbuffers::Offset<void>(root));

    OwnedBuffer output = {NULL, static_cast<uint32_t>(fbb.GetSize())};
    output.data = static_cast<uint8_t *>(std::malloc(output.size));
    require(output.data != NULL, "malloc failed");
    std::memcpy(output.data, fbb.GetBufferPointer(), output.size);
    return output;
}

uint64_t double_bits(double value) {
    uint64_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

BENCHMARK_NOINLINE uint64_t read_rapidbuf(const rapidbuf_reader_t *reader, rapidbuf_offset_t root,
                                          rapidbuf_offset_t child) {
    uint32_t u32 = 0;
    int64_t i64 = 0;
    double f64 = 0.0;
    rapidbuf_str_view_t text = {NULL, 0};
    rapidbuf_bytes_view_t bytes = {NULL, 0};
    rapidbuf_f64_view_t doubles = {NULL, 0};
    rapidbuf_i32_view_t ints = {NULL, 0};
    rapidbuf_offset_t array = 0;
    check(rapidbuf_obj_get_u32(reader, root, kU32, &u32));
    check(rapidbuf_obj_get_i64(reader, root, kI64, &i64));
    check(rapidbuf_obj_get_f64(reader, root, kF64, &f64));
    check(rapidbuf_obj_get_string(reader, root, kString, &text));
    check(rapidbuf_obj_get_bytes(reader, root, kBytes, &bytes));
    check(rapidbuf_obj_get_array(reader, root, kF64Array, &array));
    check(rapidbuf_get_arr_f64_view(reader, array, &doubles));
    check(rapidbuf_obj_get_array(reader, root, kI32Array, &array));
    check(rapidbuf_get_arr_i32_view(reader, array, &ints));
    uint32_t nested = 0;
    check(rapidbuf_obj_get_u32(reader, child, 1, &nested));
    return u32 + static_cast<uint64_t>(i64) + double_bits(f64) + text.size + text.data[0] +
           bytes.size + bytes.data[bytes.size - 1] + doubles.count +
           double_bits(doubles.data[doubles.count - 1]) + ints.count +
           static_cast<uint32_t>(ints.data[ints.count - 1]) + nested;
}

BENCHMARK_NOINLINE uint64_t read_native(const Table *root, const Table *child) {
    const uint32_t u32 = root->GetField<uint32_t>(slot(kU32), 0);
    const int64_t i64 = root->GetField<int64_t>(slot(kI64), 0);
    const double f64 = root->GetField<double>(slot(kF64), 0.0);
    const flatbuffers::String *text = root->GetPointer<const flatbuffers::String *>(slot(kString));
    const auto *bytes = root->GetPointer<const flatbuffers::Vector<uint8_t> *>(slot(kBytes));
    const auto *doubles = root->GetPointer<const flatbuffers::Vector<double> *>(slot(kF64Array));
    const auto *ints = root->GetPointer<const flatbuffers::Vector<int32_t> *>(slot(kI32Array));
    const uint32_t nested = child->GetField<uint32_t>(slot(1), 0);
    return u32 + static_cast<uint64_t>(i64) + double_bits(f64) + text->size() + text->data()[0] +
           bytes->size() + bytes->data()[bytes->size() - 1] + doubles->size() +
           double_bits(doubles->data()[doubles->size() - 1]) + ints->size() +
           static_cast<uint32_t>(ints->data()[ints->size() - 1]) + nested;
}

const Table *open_native(const uint8_t *data, uint32_t size) {
    if (size < sizeof(flatbuffers::uoffset_t)) return NULL;
    flatbuffers::Verifier verifier(data, size);
    const size_t root_offset = verifier.VerifyOffset<flatbuffers::uoffset_t>(0);
    if (root_offset == 0) return NULL;
    const Table *root = reinterpret_cast<const Table *>(data + root_offset);
    return root->VerifyTableStart(verifier) && verifier.EndTable() ? root : NULL;
}

inline void compiler_barrier() {
    // 防止编译器把重复读取合并，确保每轮都经过公开读取路径。
#if defined(_MSC_VER)
    _ReadWriteBarrier();
#else
    __asm__ __volatile__("" ::: "memory");
#endif
}

template <typename Function>
double elapsed_ns(uint64_t iterations, Function &function) {
    const Clock::time_point start = Clock::now();
    for (uint64_t i = 0; i < iterations; ++i) function();
    return static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(
        Clock::now() - start).count());
}

template <typename Function>
uint64_t calibrate(Function &function) {
    uint64_t iterations = 1;
    for (;;) {
        const double ns = elapsed_ns(iterations, function);
        if (ns >= kCalibrationTargetNs) {
            const double scaled = static_cast<double>(iterations) * kMeasurementTargetNs / ns;
            return (std::max)(uint64_t(1), static_cast<uint64_t>(scaled));
        }
        require(iterations <= (UINT64_C(1) << 31), "calibration did not converge");
        iterations *= 2;
    }
}

struct Timing {
    double ns;
    uint64_t iterations;
};

template <typename Function>
Timing measure(Function function) {
    const uint64_t iterations = calibrate(function);
    std::vector<double> samples;
    samples.reserve(kTimingRounds);
    for (int round = 0; round < kTimingRounds; ++round) {
        samples.push_back(elapsed_ns(iterations, function) / static_cast<double>(iterations));
    }
    std::nth_element(samples.begin(), samples.begin() + samples.size() / 2, samples.end());
    Timing result = {samples[samples.size() / 2], iterations};
    return result;
}

void print_timing(const char *name, const Timing &rapidbuf, const Timing &native) {
    std::printf("%-24s %12.1f %12.1f %10.2fx\n", name, rapidbuf.ns, native.ns,
                rapidbuf.ns / native.ns);
}

} // namespace

int main() {
    rapidbuf_buf_t rapidbuf_data = build_rapidbuf();
    OwnedBuffer native_data = build_native();
    rapidbuf_reader_t reader = {NULL, 0};
    rapidbuf_offset_t root = 0;
    check(rapidbuf_reader_open(rapidbuf_data.data, rapidbuf_data.size, &reader, &root));
    rapidbuf_offset_t child = 0;
    check(rapidbuf_obj_get_object(&reader, root, kChild, &child));
    const Table *native_root = open_native(native_data.data, native_data.size);
    require(native_root != NULL, "native verification failed");
    const Table *native_child = native_root->GetPointer<const Table *>(slot(kChild));
    require(native_child != NULL, "native child is missing");
    require(read_rapidbuf(&reader, root, child) == read_native(native_root, native_child),
            "read results differ");

    std::printf("Rapidbuf streaming writer vs native FlatBuffers (median of %d rounds)\n",
                kTimingRounds);
    std::printf("%-24s %12s %12s %10s\n", "operation", "rapidbuf ns", "native ns", "ratio");

    Timing rapidbuf_build = measure([] {
        rapidbuf_buf_t data = build_rapidbuf();
        g_sink ^= data.size + data.data[0];
        rapidbuf_buf_free(&data);
    });
    Timing native_build = measure([] {
        OwnedBuffer data = build_native();
        g_sink ^= data.size + data.data[0];
        std::free(data.data);
    });
    print_timing("build + owning copy", rapidbuf_build, native_build);

    Timing rapidbuf_open = measure([&] {
        rapidbuf_reader_t current = {NULL, 0};
        rapidbuf_offset_t current_root = 0;
        check(rapidbuf_reader_open(rapidbuf_data.data, rapidbuf_data.size, &current, &current_root));
        rapidbuf_offset_t current_child = 0;
        check(rapidbuf_obj_get_object(&current, current_root, kChild, &current_child));
        g_sink ^= read_rapidbuf(&current, current_root, current_child);
    });
    Timing native_open = measure([&] {
        const Table *current = open_native(native_data.data, native_data.size);
        require(current != NULL, "native verification failed");
        const Table *current_child = current->GetPointer<const Table *>(slot(kChild));
        g_sink ^= read_native(current, current_child);
    });
    print_timing("open + root + read", rapidbuf_open, native_open);

    Timing rapidbuf_read = measure([&] {
        compiler_barrier();
        g_sink ^= read_rapidbuf(&reader, root, child);
    });
    Timing native_read = measure([&] {
        compiler_barrier();
        g_sink ^= read_native(native_root, native_child);
    });
    print_timing("cached reader read", rapidbuf_read, native_read);

    std::printf("\nBuffer size: rapidbuf=%u bytes, native=%u bytes, delta=%+d bytes (%.2fx)\n",
                rapidbuf_data.size, native_data.size,
                static_cast<int>(rapidbuf_data.size) - static_cast<int>(native_data.size),
                static_cast<double>(rapidbuf_data.size) / native_data.size);
    std::printf("Iterations: build=%llu/%llu, open=%llu/%llu, read=%llu/%llu\n",
                static_cast<unsigned long long>(rapidbuf_build.iterations),
                static_cast<unsigned long long>(native_build.iterations),
                static_cast<unsigned long long>(rapidbuf_open.iterations),
                static_cast<unsigned long long>(native_open.iterations),
                static_cast<unsigned long long>(rapidbuf_read.iterations),
                static_cast<unsigned long long>(native_read.iterations));
    std::printf("Checksum: %llu\n", static_cast<unsigned long long>(g_sink));

    rapidbuf_buf_free(&rapidbuf_data);
    std::free(native_data.data);
    return 0;
}
