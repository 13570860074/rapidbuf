#if defined(RAPIDBUF_BUILD)
#include "rapidbuf.h"
#else
#include "../loader/cpp/rapidbuf-cpp.h"
#endif

uint32_t rapidbuf_test_abi_version_other_tu(void)
{
    return rapidbuf_get_abi_version();
}

rapidbuf_status_t rapidbuf_test_write_other_tu(
    rapidbuf_builder_t *builder, const double *values, uint32_t count)
{
    return rapidbuf_set_f64_array(builder, 7, values, count);
}
