#pragma once
#include <cstddef>

namespace pocketnt::vk {

enum class ElfCheck {
  Ok = 0,
  Missing = -1,
  BadElf = -2,
  WrongMachine = -3,
  NotShared = -4,
  NoLoad = -5,
  BadAlignment = -6,
};

/* Checks ELF64 shared object type, host machine, and every PT_LOAD alignment. */
ElfCheck check_elf_load_alignment(const char* path, unsigned long min_align);
const char* elf_check_text(ElfCheck check);

/* True for shared-storage paths (/sdcard, /storage, /mnt, /media) and traversal. */
bool is_blocked_load_path(const char* path);

}
