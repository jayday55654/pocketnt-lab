#include "page_map.h"

#include <cstdint>
#include <cstdio>

using pocketnt::shim::PageMap;
using pocketnt::shim::PageMapStats;
using pocketnt::shim::GuestPageInfo;

namespace {

int checks = 0;
int failures = 0;

void check(bool ok, const char* name) {
  ++checks;
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", name);
    ++failures;
  }
}

constexpr uint8_t R = pocketnt::shim::kProtRead;
constexpr uint8_t W = pocketnt::shim::kProtWrite;
constexpr uint8_t X = pocketnt::shim::kProtExec;

}  // namespace

int main() {
  using namespace pocketnt::shim;

  // Config validation.
  check(!PageMap(8192, 4096).valid(), "unsupported host page size is invalid");
  check(!PageMap(4096, 16384).valid(), "guest page larger than host is invalid");
  check(PageMap(16384, 4096).valid() && PageMap(4096, 4096).valid(),
        "16K host and 4K host page maps are valid");
  check(PageMap(16384, 4096).round_up_to_host_page(1) == 16384 &&
            PageMap(16384, 4096).round_up_to_host_page(16384) == 16384 &&
            PageMap(16384, 4096).round_up_to_host_page(16385) == 32768,
        "round_up_to_host_page rounds to 16 KB host pages");

  PageMap map(16384, 4096);
  check(map.host_page_base(0x10400) == 0x10000 &&
            map.host_page_base(0x13fff) == 0x10000 &&
            map.host_page_base(0x14000) == 0x14000,
        "host_page_base rounds down to 16 KB boundaries");

  // Bad arguments and alignment.
  check(map.map(0, 4096, R) == kPageOk, "map one 4 KB page");
  check(map.map(0x20000, 0, R) == kPageErrArg, "zero size is rejected");
  check(map.map(0x20000, 4096, 0x80) == kPageErrArg,
        "invalid protection bits are rejected");
  check(map.map(0x20001, 4096, R) == kPageErrAlign,
        "unaligned guest address is rejected");
  check(map.map(0x20000, 4097, R) == kPageErrAlign,
        "unaligned size is rejected");
  check(map.map(0xFFFFFFFFFFFFF000ull, 8192, R) == kPageErrArg,
        "address overflow is rejected");
  check(map.map(0, 4096, R) == kPageErrOverlap,
        "overlapping mapping is rejected");

  // 4 KB pages over one 16 KB host page.
  PageMap m(16384, 4096);
  check(m.map(0x10000, 16384, R | W) == kPageOk,
        "map 16 KB as four 4 KB guest pages");
  PageMapStats st = m.stats();
  check(st.mapped_guest_pages == 4 && st.mapped_host_pages == 1 &&
            st.host_mprotect_calls == 1,
        "one host page backs four guest pages with one host mprotect");
  check(m.host_page_mapped_subpages(0x10000) == 4,
        "four mapped subpages recorded on host page");
  uint8_t prot = 0;
  check(m.host_page_protection(0x10400, &prot) && prot == (R | W),
        "host protection is union of subpages (host_page arg aligned down)");

  // Sub-page protection differences.
  check(m.protect(0x11000, 4096, R) == kPageOk,
        "protect only the second 4 KB page read-only");
  GuestPageInfo info;
  check(m.query(0x11000, &info) && info.mapped && info.protection == R &&
            info.host_page == 0x10000,
        "query reports per-4K protection and host page");
  check(m.query(0x10000, &info) && info.protection == (R | W),
        "neighbor 4 KB page keeps read-write protection");
  check(m.host_page_protection(0x10000, &prot) && prot == (R | W),
        "host page keeps union protection after one subpage change");
  st = m.stats();
  check(st.subpage_conflicts == 1 && st.host_mprotect_calls == 1,
        "subpage protection split counted as conflict without host mprotect");
  check(m.protect(0x11000, 4096, W) == kPageOk &&
            m.stats().subpage_conflicts == 2,
        "different subpage protection counts another conflict");
  check(m.protect(0x11000, 4096, R | W) == kPageOk &&
            m.stats().subpage_conflicts == 2 &&
            m.host_page_protection(0x10000, &prot) && prot == (R | W),
        "restoring uniform protection does not add conflicts");
  check(m.protect(0x11000, 4096, R) == kPageOk &&
            m.stats().subpage_conflicts == 3,
        "repeated split counts another conflict");

  // Host page whose union changes.
  check(m.map(0x14000, 4096, R | X) == kPageOk,
        "map a single 4 KB page in a second host page");
  check(m.host_page_mapped_subpages(0x14000) == 1 &&
            m.host_page_protection(0x14000, &prot) && prot == (R | X),
        "second host page protection set on first subpage");
  check(m.protect(0x15000, 4096, R) == kPageErrUnmapped,
        "protect rejects unmapped 4 KB page");
  check(m.query(0x14000, &info) && info.protection == (R | X),
        "failed protect is atomic and changes nothing");
  check(m.map(0x15000, 4096, R) == kPageOk,
        "map second subpage in second host page");
  check(m.host_page_mapped_subpages(0x14000) == 2,
        "second host page now has two mapped subpages");

  // Partial unmap tracking on the 16 KB host page.
  check(m.unmap(0x10000, 4096) == kPageOk,
        "unmap one 4 KB subpage of 16 KB host page");
  st = m.stats();
  check(st.partial_host_unmaps == 1 && st.host_munmap_calls == 0 &&
            st.mapped_host_pages == 2,
        "partial unmap keeps host page mapped");
  check(m.host_page_mapped_subpages(0x10000) == 3 &&
            m.host_page_protection(0x10000, &prot) && prot == (R | W) &&
            !m.is_mapped(0x10000) && m.is_mapped(0x11000),
        "partial unmap removes only the requested subpage");
  check(m.unmap(0x11000, 12288) == kPageOk,
        "unmap remaining three subpages of first host page");
  st = m.stats();
  check(st.partial_host_unmaps == 1 && st.host_munmap_calls == 1 &&
            st.mapped_host_pages == 1 && st.mapped_guest_pages == 2,
        "last subpage unmap releases the host page");
  check(m.unmap(0x14000, 8192) == kPageOk && m.stats().host_munmap_calls == 2 &&
            m.stats().mapped_host_pages == 0 &&
            m.stats().mapped_guest_pages == 0,
        "unmapping all subpages of second host page releases it");
  check(m.unmap(0x10000, 4096) == kPageErrUnmapped,
        "double unmap is rejected");

  // Atomic unmap failure across mapped and unmapped pages.
  check(m.map(0x30000, 8192, R | W) == kPageOk, "map two pages for atomic test");
  check(m.unmap(0x30000, 12288) == kPageErrUnmapped &&
            m.is_mapped(0x30000) && m.is_mapped(0x31000),
        "unmap with an unmapped page changes nothing");

  // 4 KB host mode: no subpage translation needed.
  PageMap direct(4096, 4096);
  check(direct.map(0x8000, 8192, W) == kPageOk &&
            direct.stats().mapped_host_pages == 2 &&
            direct.stats().host_mprotect_calls == 2,
        "4 KB host maps each 4 KB guest page to its own host page");
  check(direct.protect(0x9000, 4096, R) == kPageOk &&
            direct.host_page_protection(0x8000, &prot) && prot == W &&
            direct.host_page_protection(0x9000, &prot) && prot == R &&
            direct.stats().subpage_conflicts == 0,
        "4 KB host protection is independent per page");
  check(direct.unmap(0x8000, 4096) == kPageOk &&
            direct.stats().host_munmap_calls == 1 &&
            direct.stats().partial_host_unmaps == 0 &&
            direct.stats().mapped_host_pages == 1,
        "4 KB host unmap frees the host page directly");

  check(PageMap::protection_union(R, W) == (R | W) &&
            PageMap::protection_valid(R | W | X) &&
            !PageMap::protection_valid(0x08),
        "protection helpers");

  std::printf("page_map_check: %d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
