#pragma once
#include <cstdint>
#include <unordered_map>

namespace pocketnt::shim {

/* Item 7: 4 KB guest page mapping over 16 KB host pages.
 *
 * The abstraction tracks 4 KB-granular Win32 allocations on a 16 KB host page
 * kernel. Each guest page keeps its own protection and mapped state; each host
 * page keeps the union protection applied to the real host page plus the
 * count of mapped 4 KB subpages. A partial unmap of a host page keeps the
 * host mapping alive until the last 4 KB subpage is gone, and protection
 * differences inside one host page are counted as subpage conflicts. The
 * class never calls mmap/mprotect itself: it is the bookkeeping layer that a
 * real runtime adapter uses to issue host mprotect/munmap calls. */

enum PageProt : uint8_t {
  kProtNone = 0,
  kProtRead = 1u << 0,
  kProtWrite = 1u << 1,
  kProtExec = 1u << 2,
};

enum PageMapResult {
  kPageOk = 0,
  kPageErrArg = -1,
  kPageErrAlign = -2,
  kPageErrOverlap = -3,
  kPageErrUnmapped = -4,
};

struct PageMapStats {
  uint64_t mapped_guest_pages = 0;
  uint64_t mapped_host_pages = 0;
  uint64_t host_mprotect_calls = 0;
  uint64_t host_munmap_calls = 0;
  uint64_t partial_host_unmaps = 0;
  uint64_t subpage_conflicts = 0;
};

struct GuestPageInfo {
  bool mapped = false;
  uint8_t protection = kProtNone;
  uint64_t host_page = 0;
};

class PageMap {
 public:
  PageMap(uint32_t host_page_bytes, uint32_t guest_page_bytes);
  PageMap() : PageMap(16384, 4096) {}

  bool valid() const { return valid_; }
  uint32_t host_page_bytes() const { return host_page_bytes_; }
  uint32_t guest_page_bytes() const { return guest_page_bytes_; }

  uint64_t round_up_to_host_page(uint64_t size) const;
  uint64_t host_page_base(uint64_t guest_addr) const;

  /* Maps [guest_addr, guest_addr + size). Both must be aligned to the guest
   * page size. The range must not overlap an existing mapping. */
  int map(uint64_t guest_addr, uint64_t size, uint8_t protection);

  /* Changes protection for mapped guest pages. All pages must be mapped or
   * nothing changes. Host page protection becomes the union of its mapped
   * subpages; subpage differences count as conflicts. */
  int protect(uint64_t guest_addr, uint64_t size, uint8_t protection);

  /* Unmaps mapped guest pages. All pages must be mapped or nothing changes.
   * A host page is released (host munmap) only when its last mapped 4 KB
   * subpage is unmapped; earlier subpage unmaps count as partial unmap events
   * and re-apply the union protection of the remaining subpages. */
  int unmap(uint64_t guest_addr, uint64_t size);

  bool is_mapped(uint64_t guest_addr) const;
  bool query(uint64_t guest_addr, GuestPageInfo* out) const;
  bool host_page_protection(uint64_t host_page_base, uint8_t* prot_out) const;
  uint32_t host_page_mapped_subpages(uint64_t host_page_base) const;
  PageMapStats stats() const { return stats_; }

  static bool protection_valid(uint8_t p);
  static uint8_t protection_union(uint8_t a, uint8_t b);

 private:
  struct GuestEntry {
    uint8_t prot = kProtNone;
  };
  struct HostEntry {
    uint8_t prot = kProtNone;
    uint32_t subpages = 0;
  };

  bool aligned_guest(uint64_t value) const;
  uint8_t host_union_locked(uint64_t host_base) const;
  uint32_t host_mapped_locked(uint64_t host_base) const;

  uint32_t host_page_bytes_ = 16384;
  uint32_t guest_page_bytes_ = 4096;
  bool valid_ = false;
  std::unordered_map<uint64_t, GuestEntry> guest_;
  std::unordered_map<uint64_t, HostEntry> host_;
  PageMapStats stats_{};
};

}  // namespace pocketnt::shim
