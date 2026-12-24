#include "rapidbuf.h"
#include "detail.h"

extern "C"
{
    RAPIDBUF_EXPORT uint32_t RAPIDBUF_CALL rapidbuf_get_abi_version(void)
    {
        return rapidbuf_detail::kAbiVersion;
    }

    /** 协议版本。 */
    RAPIDBUF_EXPORT uint32_t RAPIDBUF_CALL rapidbuf_get_proto_version(void)
    {
        return rapidbuf_detail::kProtoVersion;
    }
}
