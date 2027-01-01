#include "audio_probe.h"
#include "cpu_gate.h"
#include "device_report.hpp"
#include "net_probe.h"
#include "vk_caps.h"

#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <elf.h>

namespace {

unsigned long self_min_load_align(bool* all_16k) {
  unsigned long min_align = 0;
  *all_16k = false;
  int fd = open("/proc/self/exe", O_RDONLY);
  if (fd < 0) return 0;
  Elf64_Ehdr eh{};
  if (read(fd, &eh, sizeof(eh)) != static_cast<ssize_t>(sizeof(eh)) ||
      std::memcmp(eh.e_ident, ELFMAG, SELFMAG) != 0 ||
      eh.e_ident[EI_CLASS] != ELFCLASS64 || eh.e_phentsize != sizeof(Elf64_Phdr)) {
    close(fd);
    return 0;
  }
  bool ok = true;
  bool found = false;
  for (unsigned i = 0; i < eh.e_phnum; ++i) {
    Elf64_Phdr ph{};
    off_t off = static_cast<off_t>(eh.e_phoff + i * sizeof(Elf64_Phdr));
    if (pread(fd, &ph, sizeof(ph), off) != static_cast<ssize_t>(sizeof(ph))) {
      ok = false;
      break;
    }
    if (ph.p_type != PT_LOAD) continue;
    found = true;
    if (min_align == 0 || ph.p_align < min_align) min_align = ph.p_align;
    if (ph.p_align < 16384 || (ph.p_align % 16384) != 0) ok = false;
  }
  close(fd);
  *all_16k = found && ok;
  return min_align;
}

}  // namespace

int main() {
  PocketntVkCaps caps{};
  bool elf16k = false;
  unsigned long align = self_min_load_align(&elf16k);
  long page = sysconf(_SC_PAGESIZE);
  if (page <= 0) page = 0;
  std::printf("PocketNT arch: abi=%s bits=%d page=%ld shim=%d elf_load_align=%lu elf16k=%s\n",
              pocketnt_vk_abi_name(), pocketnt_vk_abi_bits(), page,
              page > 4096 ? 1 : 0, align, elf16k ? "yes" : "no");

  PocketntCpuGate cpu{};
  int cpu_rc = pocketnt_cpu_gate_query(&cpu);
  (void)cpu_rc;
  std::printf("PocketNT cpu: abi=%s gate=%s hwcap=0x%lx fp=%d crc32=%d missing=\"%s\"\n",
              pocketnt_vk_abi_name(), cpu.status, cpu.hwcap, cpu.fp, cpu.crc32,
              cpu.missing);

  char treport[192] = {};
  int trc = pocketnt_vk_turnip_prepare(treport, sizeof(treport));
  std::printf("PocketNT turnip: %s (%s)\n", trc == 0 ? "READY" : "NONE",
              treport[0] ? treport : "no Turnip ZIP installed");

  PocketntAudioProbe audio{};
  int audio_rc = pocketnt_audio_probe_run(&audio);
  std::printf("PocketNT audio: platform_ok=%d backend=%s aaudio=%d opensles=%d "
              "sdl3=%d integration=%d sample_rate=%d buffer_frames=%d "
              "buffer_ms=%d underruns=%d rc=%d summary=\"%s\"\n",
              audio.platform_ok, audio.backend, audio.aaudio, audio.opensles,
              audio.sdl3, audio.integration, audio.sample_rate,
              audio.buffer_frames, audio.buffer_ms, audio.underruns, audio_rc,
              audio.summary);

  PocketntNetProbe net{};
  int net_rc = pocketnt_net_probe_run(&net);
  std::printf("PocketNT net: ready=%d tcp=%d udp=%d queued_send=%d "
              "ephemeral_bind=%d tcp_port=%d udp_port=%d dns_ipv4=%d "
              "dns_ipv6=%d ipv6_loopback=%d dual_stack=%d dns=\"%s\" "
              "stack=\"%s\" rc=%d status=\"%s\" summary=\"%s\"\n",
              net.ready, net.tcp_loopback, net.udp_loopback,
              net.udp_queued_send, net.ephemeral_bind, net.tcp_port,
              net.udp_port, net.dns_ipv4, net.dns_ipv6, net.ipv6_loopback,
              net.dual_stack, net.dns_state, net.stack_state, net_rc,
              net.status, net.summary);

  int rc = pocketnt_vk_probe_caps(&caps);
  if (rc != 0) {
    std::printf("PocketNT vk: status=%d (%s) page=%ld shim=%d family=%s "
                "fallback_reason=\"%s\"\n",
                caps.status, pocketnt_vk_status_text(caps.status),
                caps.host_page_bytes, caps.requires_16k_shim,
                caps.gpu_family[0] ? caps.gpu_family : "unknown",
                caps.fallback_reason[0] ? caps.fallback_reason : "none");
    std::printf("PocketNT triangle: SKIP no Vulkan backend\n");
    std::string json = pocketnt_report::build_json(
        caps, cpu, pocketnt_vk_abi_bits(), align, elf16k ? 1 : 0,
        "SKIP no Vulkan backend", -1, treport, trc, nullptr, -1);
    std::printf("PocketNT report: %s\n", json.c_str());
    std::fflush(stdout);
    return elf16k ? 2 : 1;
  }

  std::printf("PocketNT vk: status=0 provider=%s path=%s driver=\"%s\" device=\"%s\" "
              "vendor=%s vendor_id=0x%04x device_id=0x%04x driver_id=%u "
              "api=%u.%u.%u bcn=%d extmem_fd=%d dmabuf=%d gpl=%d gfx=%d "
              "android_surface=%d single_process=%d cross_process=%d software=%d "
              "gpu_family=%s turnip=%d page=%ld shim=%d fallback_reason=\"%s\"\n",
              caps.provider, caps.path, caps.driver, caps.device,
              caps.vendor, caps.vendor_id, caps.device_id, caps.driver_id,
              caps.api_major, caps.api_minor, caps.api_patch,
              caps.bcn, caps.extmem_fd, caps.dmabuf, caps.gpl, caps.graphics_queue,
              caps.android_surface, caps.single_process, caps.cross_process,
              caps.software, caps.gpu_family, caps.turnip_installed,
              caps.host_page_bytes, caps.requires_16k_shim,
              caps.fallback_reason[0] ? caps.fallback_reason : "none");

  char report[256] = {};
  int tr = pocketnt_vk_triangle_run(report, sizeof(report));
  const char* tri_text = report[0] ? report : "FAIL no report";
  std::printf("PocketNT triangle: %s\n", tri_text);
  std::string json = pocketnt_report::build_json(
      caps, cpu, pocketnt_vk_abi_bits(), align, elf16k ? 1 : 0, tri_text, tr,
      treport, trc, nullptr, -1);
  std::printf("PocketNT report: %s\n", json.c_str());
  std::fflush(stdout);
  if (!elf16k) return 1;
  return tr == 0 ? 0 : 1;
}
