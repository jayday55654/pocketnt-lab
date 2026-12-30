#include "page_guard.hpp"
#include <unistd.h>
namespace pocketnt::shim {
namespace { constexpr long kWindowsPageBytes = 4096; }
PageInfo query_page_info() {
  long sz = sysconf(_SC_PAGESIZE);
  if (sz <= 0) sz = kWindowsPageBytes;
  return PageInfo{sz, sz > kWindowsPageBytes};
}
bool is_aligned_to_windows_page(std::size_t addr) {
  return (addr % static_cast<std::size_t>(kWindowsPageBytes)) == 0;
}
}
