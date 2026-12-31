#include "elf_check.hpp"

#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <elf.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace pocketnt::vk {
namespace {

bool read_exact(int fd, void* buf, size_t len, off_t off) {
  auto* p = static_cast<unsigned char*>(buf);
  size_t done = 0;
  while (done < len) {
    ssize_t n = pread(fd, p + done, len - done, off + static_cast<off_t>(done));
    if (n <= 0) return false;
    done += static_cast<size_t>(n);
  }
  return true;
}

unsigned expected_elf_machine() {
#if defined(__aarch64__)
  return EM_AARCH64;
#elif defined(__x86_64__)
  return EM_X86_64;
#elif defined(__arm__)
  return EM_ARM;
#elif defined(__i386__)
  return EM_386;
#else
  return 0;
#endif
}

bool is_blocked_prefix(const char* path) {
  static const char* const kBlocked[] = {"/sdcard", "/storage", "/mnt",
                                         "/media", "/data/media"};
  for (const char* prefix : kBlocked) {
    size_t n = std::strlen(prefix);
    if (std::strncmp(path, prefix, n) == 0 &&
        (path[n] == '\0' || path[n] == '/')) {
      return true;
    }
  }
  return false;
}

}  // namespace

const char* elf_check_text(ElfCheck check) {
  switch (check) {
    case ElfCheck::Ok: return "ok";
    case ElfCheck::Missing: return "file not found";
    case ElfCheck::BadElf: return "not a valid ELF64 file";
    case ElfCheck::WrongMachine: return "wrong ELF machine";
    case ElfCheck::NotShared: return "not a shared object";
    case ElfCheck::NoLoad: return "no PT_LOAD segments";
    case ElfCheck::BadAlignment: return "LOAD segments below 16 KB alignment";
  }
  return "unknown ELF error";
}

bool is_blocked_load_path(const char* path) {
  if (!path || !path[0]) return true;
  if (is_blocked_prefix(path)) return true;
  size_t len = std::strlen(path);
  if (std::strstr(path, "/../") != nullptr) return true;
  if (len >= 3 && std::strcmp(path + len - 3, "/..") == 0) return true;
  char resolved[PATH_MAX];
  if (realpath(path, resolved)) return is_blocked_prefix(resolved);
  if (path[0] == '/') return false;
  char cwd[PATH_MAX];
  if (getcwd(cwd, sizeof(cwd))) {
    char joined[PATH_MAX * 2];
    std::snprintf(joined, sizeof(joined), "%s/%s", cwd, path);
    if (is_blocked_prefix(joined)) return true;
  }
  return false;
}

ElfCheck check_elf_load_alignment(const char* path, unsigned long min_align) {
  if (!path || !path[0]) return ElfCheck::Missing;
  if (min_align < 4096ul) min_align = 4096ul;
  int fd = open(path, O_RDONLY | O_CLOEXEC);
  if (fd < 0) return ElfCheck::Missing;
  struct stat st{};
  if (fstat(fd, &st) != 0 || st.st_size < static_cast<off_t>(sizeof(Elf64_Ehdr))) {
    close(fd);
    return ElfCheck::BadElf;
  }
  Elf64_Ehdr eh{};
  if (!read_exact(fd, &eh, sizeof(eh), 0) ||
      std::memcmp(eh.e_ident, ELFMAG, SELFMAG) != 0 ||
      eh.e_ident[EI_CLASS] != ELFCLASS64 ||
      eh.e_ident[EI_DATA] != ELFDATA2LSB ||
      eh.e_phentsize != sizeof(Elf64_Phdr) || eh.e_phnum == 0 ||
      eh.e_phnum > 256) {
    close(fd);
    return ElfCheck::BadElf;
  }
  if (eh.e_type != ET_DYN) {
    close(fd);
    return ElfCheck::NotShared;
  }
  unsigned want = expected_elf_machine();
  if (want != 0 && eh.e_machine != want) {
    close(fd);
    return ElfCheck::WrongMachine;
  }
  unsigned long long file_size = static_cast<unsigned long long>(st.st_size);
  if (eh.e_phoff > file_size ||
      static_cast<unsigned long long>(eh.e_phnum) * sizeof(Elf64_Phdr) >
          file_size - eh.e_phoff) {
    close(fd);
    return ElfCheck::BadElf;
  }
  bool found = false;
  for (unsigned i = 0; i < eh.e_phnum; ++i) {
    Elf64_Phdr ph{};
    off_t off = static_cast<off_t>(eh.e_phoff +
                                   static_cast<unsigned long long>(i) * sizeof(Elf64_Phdr));
    if (!read_exact(fd, &ph, sizeof(ph), off)) {
      close(fd);
      return ElfCheck::BadElf;
    }
    if (ph.p_type != PT_LOAD) continue;
    found = true;
    if (ph.p_align < min_align || (ph.p_align % min_align) != 0) {
      close(fd);
      return ElfCheck::BadAlignment;
    }
  }
  close(fd);
  return found ? ElfCheck::Ok : ElfCheck::NoLoad;
}

}  // namespace pocketnt::vk
