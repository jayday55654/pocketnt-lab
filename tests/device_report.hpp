#pragma once
#include "cpu_gate.h"
#include "vk_caps.h"

#include <cstdio>
#include <cstring>
#include <string>

/* Builds the PocketNT device report JSON (schema version 1).
 * Shared by tests/device_probe.cpp and the host schema test. */
namespace pocketnt_report {

inline std::string quote(const char* text) {
  std::string out = "\"";
  for (const unsigned char* p =
           reinterpret_cast<const unsigned char*>(text ? text : "");
       *p; ++p) {
    switch (*p) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (*p < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", *p);
          out += buf;
        } else {
          out += static_cast<char>(*p);
        }
    }
  }
  out += "\"";
  return out;
}

inline const char* bool_str(bool value) { return value ? "true" : "false"; }

/* Returns the exact VkResult name followed by '(' in a surface report, or
 * "none" when no Vulkan call returned an error. */
inline std::string surface_vk_result_name(const char* report) {
  if (!report) return "none";
  const char* p = report;
  while ((p = std::strstr(p, "VK_")) != nullptr) {
    const char* q = p + 3;
    while ((*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9') ||
           *q == '_') {
      ++q;
    }
    if (q > p + 3 && *q == '(') {
      return std::string(p, static_cast<size_t>(q - p));
    }
    ++p;
  }
  return "none";
}

inline std::string missing_array(const char* missing) {
  std::string out = "[";
  if (missing && missing[0]) {
    std::string text = missing;
    size_t start = 0;
    bool first = true;
    while (start <= text.size()) {
      size_t comma = text.find(',', start);
      size_t end = comma == std::string::npos ? text.size() : comma;
      std::string part = text.substr(start, end - start);
      if (!part.empty()) {
        if (!first) out += ",";
        out += quote(part.c_str());
        first = false;
      }
      if (comma == std::string::npos) break;
      start = comma + 1;
    }
  }
  out += "]";
  return out;
}

inline std::string build_json(const PocketntVkCaps& caps,
                              const PocketntCpuGate& cpu, int abi_bits,
                              unsigned long elf_load_align, int elf16k,
                              const char* triangle_report, int triangle_rc,
                              const char* turnip_report, int turnip_rc,
                              const char* surface_report = nullptr,
                              int surface_rc = -1) {
  const char* tri_status = "fail";
  if (triangle_rc == 0) {
    tri_status = "pass";
  } else if (triangle_report &&
             std::strncmp(triangle_report, "SKIP", 4) == 0) {
    tri_status = "skip";
  }
  char api[48];
  std::snprintf(api, sizeof(api), "%u.%u.%u", caps.api_major, caps.api_minor,
                caps.api_patch);
  std::string j;
  j += "{\"schema\":1";
  j += ",\"arch\":{\"abi\":" + quote(pocketnt_vk_abi_name()) +
       ",\"bits\":" + std::to_string(abi_bits) + "}";
  j += ",\"page\":{\"size_bytes\":" +
       std::to_string(caps.host_page_bytes) +
       ",\"requires_16k_shim\":" +
       bool_str(caps.requires_16k_shim != 0) + "}";
  j += ",\"elf\":{\"load_align\":" + std::to_string(elf_load_align) +
       ",\"all_load_16k\":" + bool_str(elf16k != 0) + "}";
  j += std::string(",\"cpu\":{\"arm64\":") + bool_str(cpu.is_arm64 != 0) +
       ",\"gate\":" + quote(cpu.status) +
       ",\"hwcap\":" + std::to_string(cpu.hwcap) +
       ",\"fp\":" + bool_str(cpu.fp != 0) +
       ",\"crc32\":" + bool_str(cpu.crc32 != 0) +
       ",\"missing\":" + missing_array(cpu.missing) + "}";
  j += ",\"vulkan\":{";
  j += "\"status\":" + std::to_string(caps.status);
  j += ",\"provider\":" + quote(caps.provider);
  j += ",\"path\":" + quote(caps.path);
  j += ",\"driver\":" + quote(caps.driver);
  j += ",\"device\":" + quote(caps.device);
  j += ",\"vendor\":" + quote(caps.vendor);
  j += ",\"vendor_id\":" + std::to_string(caps.vendor_id);
  j += ",\"device_id\":" + std::to_string(caps.device_id);
  j += ",\"driver_id\":" + std::to_string(caps.driver_id);
  j += ",\"api_version\":" + quote(api);
  j += ",\"api_major\":" + std::to_string(caps.api_major);
  j += ",\"api_minor\":" + std::to_string(caps.api_minor);
  j += ",\"api_patch\":" + std::to_string(caps.api_patch);
  j += ",\"android_surface\":" + std::string(bool_str(caps.android_surface != 0));
  j += ",\"bcn\":" + std::string(bool_str(caps.bcn != 0));
  j += ",\"external_memory_fd\":" + std::string(bool_str(caps.extmem_fd != 0));
  j += ",\"dma_buf\":" + std::string(bool_str(caps.dmabuf != 0));
  j += ",\"gpl\":" + std::string(bool_str(caps.gpl != 0));
  j += ",\"graphics_queue\":" + std::string(bool_str(caps.graphics_queue != 0));
  j += ",\"single_process\":" + std::string(bool_str(caps.single_process != 0));
  j += ",\"cross_process\":" + std::string(bool_str(caps.cross_process != 0));
  j += ",\"software\":" + std::string(bool_str(caps.software != 0));
  j += ",\"gpu_family\":" + quote(caps.gpu_family);
  j += ",\"turnip_installed\":" +
       std::string(bool_str(caps.turnip_installed != 0));
  j += ",\"fallback_reason\":" +
       quote(caps.fallback_reason[0] ? caps.fallback_reason : "none");
  j += "}";
  j += ",\"triangle\":{\"status\":" + quote(tri_status) +
       ",\"report\":" + quote(triangle_report ? triangle_report : "") + "}";
  j += ",\"turnip\":{\"ready\":" + std::string(bool_str(turnip_rc == 0)) +
       ",\"report\":" + quote(turnip_report ? turnip_report : "") + "}";
  const char* surface_status = "untested";
  std::string surface_vk = "none";
  std::string surface_text;
  if (surface_report && surface_report[0]) {
    surface_text = surface_report;
    if (surface_rc == 0 && std::strncmp(surface_report, "PASS", 4) == 0) {
      surface_status = "pass";
      surface_vk = "VK_SUCCESS";
    } else {
      surface_status = "fail";
      surface_vk = surface_vk_result_name(surface_report);
    }
  }
  j += ",\"surface\":{\"status\":" + quote(surface_status) +
       ",\"report\":" + quote(surface_text.c_str()) +
       ",\"vk_result\":" + quote(surface_vk.c_str()) + "}";
  const bool vk_ready = caps.status == 0;
  const char* req_page = caps.host_page_bytes == 4096 ? "pass" : "fail";
  const char* req_cpu = !cpu.is_arm64
                            ? "untested"
                            : (std::strcmp(cpu.status, "pass") == 0 ? "pass"
                                                                    : "fail");
  const char* req_api =
      (vk_ready && caps.api_major >= 1) ? "pass" : "fail";
  const char* req_surface = surface_status;
  const char* req_bcn = (vk_ready && caps.bcn != 0) ? "pass" : "fail";
  const char* req_mem =
      (vk_ready && caps.extmem_fd != 0 && caps.gpl != 0) ? "pass" : "fail";
  j += ",\"requirements\":{\"page_size_4k\":" + quote(req_page) +
       ",\"cpu_gate\":" + quote(req_cpu) +
       ",\"vulkan_api\":" + quote(req_api) +
       ",\"android_surface\":" + quote(req_surface) +
       ",\"bcn\":" + quote(req_bcn) +
       ",\"memory_features\":" + quote(req_mem) + "}";
  j += "}";
  return j;
}

}  // namespace pocketnt_report
