#ifndef RAPIDBUF_DETAIL_H
#define RAPIDBUF_DETAIL_H

#include <stdint.h>
#include <limits>

#include <flatbuffers/base.h>

namespace rapidbuf_detail
{
    /** 公开 C ABI 版本与底层协议版本。 */
    constexpr uint32_t kAbiVersion = 1U;
    constexpr uint32_t kProtoVersion = 1U;

    /** 缓冲区大小上限（< 2 GiB）；最高位保留给 Reader 数组句柄标记，同时匹配 FlatBuffers soffset_t 上限。 */
    constexpr uint32_t kMaxBufferSize = 0x7fffffffU;

    /** 最大字段 ID：槽位偏移及其 vtable 项都必须能用 FlatBuffers voffset_t 表示。 */
    constexpr uint32_t kMaxFieldId =
        (static_cast<uint32_t>((std::numeric_limits<flatbuffers::voffset_t>::max)()) -
         3U * sizeof(flatbuffers::voffset_t)) /
        sizeof(flatbuffers::voffset_t);

    /** 将业务 field_id 映射为 FlatBuffers vtable 槽位偏移（前两项为 vtable_size/object_size）；越界返回 0。 */
    inline flatbuffers::voffset_t field_slot(uint32_t field_id)
    {
        return field_id <= kMaxFieldId
                   ? static_cast<flatbuffers::voffset_t>((field_id + 2U) * sizeof(flatbuffers::voffset_t))
                   : 0;
    }
} // namespace rapidbuf_detail

#endif
