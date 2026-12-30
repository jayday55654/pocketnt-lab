#pragma once
#include <cstddef>
namespace pocketnt::shim {
struct PageInfo { long host_page_bytes; bool requires_16k_translation; };
PageInfo query_page_info();
bool is_aligned_to_windows_page(std::size_t addr);
}
