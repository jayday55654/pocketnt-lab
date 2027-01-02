#include "page_map.h"

#include <limits>

namespace pocketnt::shim {

namespace {
bool add_overflow(uint64_t a, uint64_t b, uint64_t* out) {
  if (b > std::numeric_limits<uint64_t>::max() - a) return true;
  *out = a + b;
  return false;
}
}  // namespace

PageMap::PageMap(uint32_t host_page_bytes, uint32_t guest_page_bytes)
    : host_page_bytes_(host_page_bytes), guest_page_bytes_(guest_page_bytes) {
  valid_ = (host_page_bytes == 4096 || host_page_bytes == 16384) &&
           (guest_page_bytes == 4096 || guest_page_bytes == 16384) &&
           guest_page_bytes <= host_page_bytes &&
           host_page_bytes % guest_page_bytes == 0;
}

bool PageMap::protection_valid(uint8_t p) {
  return (p & ~static_cast<uint8_t>(kProtRead | kProtWrite | kProtExec)) == 0;
}

uint8_t PageMap::protection_union(uint8_t a, uint8_t b) {
  return static_cast<uint8_t>(a | b);
}

bool PageMap::aligned_guest(uint64_t value) const {
  return guest_page_bytes_ != 0 && (value % guest_page_bytes_) == 0;
}

uint64_t PageMap::round_up_to_host_page(uint64_t size) const {
  if (host_page_bytes_ == 0) return 0;
  uint64_t rem = size % host_page_bytes_;
  if (rem == 0) return size;
  uint64_t extra = host_page_bytes_ - rem;
  if (size > std::numeric_limits<uint64_t>::max() - extra) return 0;
  return size + extra;
}

uint64_t PageMap::host_page_base(uint64_t guest_addr) const {
  if (host_page_bytes_ == 0) return guest_addr;
  return guest_addr - (guest_addr % host_page_bytes_);
}

uint8_t PageMap::host_union_locked(uint64_t host_base) const {
  uint8_t prot = kProtNone;
  uint64_t end = host_base + host_page_bytes_;
  for (uint64_t addr = host_base; addr < end; addr += guest_page_bytes_) {
    auto it = guest_.find(addr);
    if (it != guest_.end()) prot = protection_union(prot, it->second.prot);
  }
  return prot;
}

uint32_t PageMap::host_mapped_locked(uint64_t host_base) const {
  uint32_t count = 0;
  uint64_t end = host_base + host_page_bytes_;
  for (uint64_t addr = host_base; addr < end; addr += guest_page_bytes_) {
    if (guest_.count(addr)) ++count;
  }
  return count;
}

int PageMap::map(uint64_t guest_addr, uint64_t size, uint8_t protection) {
  if (!valid_ || size == 0 || !protection_valid(protection)) {
    return kPageErrArg;
  }
  if (!aligned_guest(guest_addr) || !aligned_guest(size)) {
    return kPageErrAlign;
  }
  uint64_t end = 0;
  if (add_overflow(guest_addr, size, &end)) return kPageErrArg;

  for (uint64_t addr = guest_addr; addr < end; addr += guest_page_bytes_) {
    if (guest_.count(addr)) return kPageErrOverlap;
  }

  for (uint64_t addr = guest_addr; addr < end; addr += guest_page_bytes_) {
    guest_[addr] = GuestEntry{protection};
    ++stats_.mapped_guest_pages;
    uint64_t base = host_page_base(addr);
    auto hit = host_.find(base);
    if (hit == host_.end()) {
      HostEntry he;
      he.subpages = 1;
      he.prot = protection;
      host_[base] = he;
      ++stats_.mapped_host_pages;
      ++stats_.host_mprotect_calls;
    } else {
      ++hit->second.subpages;
      uint8_t union_prot = host_union_locked(base);
      if (union_prot != hit->second.prot) {
        hit->second.prot = union_prot;
        ++stats_.host_mprotect_calls;
      }
    }
  }
  return kPageOk;
}

int PageMap::protect(uint64_t guest_addr, uint64_t size, uint8_t protection) {
  if (!valid_ || size == 0 || !protection_valid(protection)) {
    return kPageErrArg;
  }
  if (!aligned_guest(guest_addr) || !aligned_guest(size)) {
    return kPageErrAlign;
  }
  uint64_t end = 0;
  if (add_overflow(guest_addr, size, &end)) return kPageErrArg;

  for (uint64_t addr = guest_addr; addr < end; addr += guest_page_bytes_) {
    if (!guest_.count(addr)) return kPageErrUnmapped;
  }

  for (uint64_t addr = guest_addr; addr < end; addr += guest_page_bytes_) {
    guest_[addr].prot = protection;
  }

  // Recompute each affected host page once.
  uint64_t first_host = host_page_base(guest_addr);
  uint64_t last_host = host_page_base(end - 1);
  for (uint64_t base = first_host; base <= last_host;
       base += host_page_bytes_) {
    auto hit = host_.find(base);
    if (hit == host_.end()) continue;
    uint8_t union_prot = host_union_locked(base);
    bool mixed = false;
    uint64_t host_end = base + host_page_bytes_;
    for (uint64_t addr = base; addr < host_end; addr += guest_page_bytes_) {
      auto g = guest_.find(addr);
      if (g == guest_.end()) continue;
      if (g->second.prot != union_prot && g->second.prot != protection) {
        mixed = true;
      }
      uint64_t next = addr + guest_page_bytes_;
      if (next < host_end) {
        auto g2 = guest_.find(next);
        if (g2 != guest_.end() && g2->second.prot != g->second.prot) {
          mixed = true;
        }
      }
    }
    if (mixed) ++stats_.subpage_conflicts;
    if (union_prot != hit->second.prot) {
      hit->second.prot = union_prot;
      ++stats_.host_mprotect_calls;
    }
    if (base == last_host) break;
  }
  return kPageOk;
}

int PageMap::unmap(uint64_t guest_addr, uint64_t size) {
  if (!valid_ || size == 0) return kPageErrArg;
  if (!aligned_guest(guest_addr) || !aligned_guest(size)) {
    return kPageErrAlign;
  }
  uint64_t end = 0;
  if (add_overflow(guest_addr, size, &end)) return kPageErrArg;

  for (uint64_t addr = guest_addr; addr < end; addr += guest_page_bytes_) {
    if (!guest_.count(addr)) return kPageErrUnmapped;
  }

  uint64_t first_host = host_page_base(guest_addr);
  uint64_t last_host = host_page_base(end - 1);
  for (uint64_t addr = guest_addr; addr < end; addr += guest_page_bytes_) {
    guest_.erase(addr);
    --stats_.mapped_guest_pages;
  }

  for (uint64_t base = first_host; base <= last_host;
       base += host_page_bytes_) {
    auto hit = host_.find(base);
    if (hit == host_.end()) continue;
    uint32_t remaining = host_mapped_locked(base);
    if (remaining == 0) {
      host_.erase(hit);
      --stats_.mapped_host_pages;
      ++stats_.host_munmap_calls;
    } else {
      ++stats_.partial_host_unmaps;
      uint8_t union_prot = host_union_locked(base);
      hit->second.subpages = remaining;
      if (union_prot != hit->second.prot) {
        hit->second.prot = union_prot;
        ++stats_.host_mprotect_calls;
      }
    }
    if (base == last_host) break;
  }
  return kPageOk;
}

bool PageMap::is_mapped(uint64_t guest_addr) const {
  if (!valid_) return false;
  uint64_t base = guest_addr - (guest_addr % guest_page_bytes_);
  return guest_.count(base) > 0;
}

bool PageMap::query(uint64_t guest_addr, GuestPageInfo* out) const {
  if (!out) return false;
  *out = GuestPageInfo{};
  if (!valid_) return false;
  uint64_t base = guest_addr - (guest_addr % guest_page_bytes_);
  auto it = guest_.find(base);
  if (it == guest_.end()) return false;
  out->mapped = true;
  out->protection = it->second.prot;
  out->host_page = host_page_base(base);
  return true;
}

bool PageMap::host_page_protection(uint64_t host_base, uint8_t* prot_out) const {
  if (!valid_ || !prot_out) return false;
  uint64_t base = host_page_base(host_base);
  auto it = host_.find(base);
  if (it == host_.end()) return false;
  *prot_out = it->second.prot;
  return true;
}

uint32_t PageMap::host_page_mapped_subpages(uint64_t host_base) const {
  if (!valid_) return 0;
  auto it = host_.find(host_page_base(host_base));
  return it == host_.end() ? 0 : it->second.subpages;
}

}  // namespace pocketnt::shim
