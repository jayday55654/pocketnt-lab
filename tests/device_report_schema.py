#!/usr/bin/env python3
"""Validate one PocketNT device report JSON object (schema version 1).

Usage: device_report_schema.py <report.json | ->
Exit code 0 when the report matches the schema, 1 otherwise.
"""
import json
import re
import sys

ABIS = {"ARM64", "X86_64", "OTHER"}
GPU_FAMILIES = {"adreno", "mali", "xclipse", "powervr", "swiftshader", "unknown"}
GATES = {"pass", "blocked", "n/a"}

VULKAN_KEYS = [
    "status", "provider", "path", "driver", "device", "vendor", "vendor_id",
    "device_id", "driver_id", "api_version", "api_major", "api_minor",
    "api_patch", "android_surface", "bcn", "external_memory_fd", "dma_buf",
    "gpl", "graphics_queue", "single_process", "cross_process", "software",
    "gpu_family", "turnip_installed", "fallback_reason",
]
VULKAN_BOOLS = [
    "android_surface", "bcn", "external_memory_fd", "dma_buf", "gpl",
    "graphics_queue", "single_process", "cross_process", "software",
    "turnip_installed",
]
VULKAN_STRINGS = [
    "provider", "path", "driver", "device", "vendor", "api_version",
    "gpu_family", "fallback_reason",
]
VULKAN_IDS = ["vendor_id", "device_id", "driver_id"]


def validate(report):
    errors = []

    def err(msg):
        errors.append(msg)

    def is_int(value):
        return isinstance(value, int) and not isinstance(value, bool)

    def check_keys(obj, keys, where):
        if not isinstance(obj, dict):
            err(f"{where}: expected object")
            return False
        missing = sorted(set(keys) - set(obj))
        extra = sorted(set(obj) - set(keys))
        if missing:
            err(f"{where}: missing keys {missing}")
        if extra:
            err(f"{where}: unknown keys {extra}")
        return not missing and not extra

    def need_str(obj, key, where, allow_empty=False):
        value = obj.get(key)
        if not isinstance(value, str):
            err(f"{where}.{key}: expected string")
            return False
        if not allow_empty and not value:
            err(f"{where}.{key}: must not be empty")
            return False
        return True

    def need_bool(obj, key, where):
        if not isinstance(obj.get(key), bool):
            err(f"{where}.{key}: expected boolean")
            return False
        return True

    def need_int(obj, key, where, minimum=0, maximum=None):
        value = obj.get(key)
        if not is_int(value):
            err(f"{where}.{key}: expected integer")
            return False
        if value < minimum or (maximum is not None and value > maximum):
            err(f"{where}.{key}: out of range ({value})")
            return False
        return True

    if not check_keys(report, ["schema", "arch", "page", "elf", "cpu",
                               "vulkan", "triangle", "turnip", "surface",
                               "requirements"], "report"):
        return errors
    if not is_int(report.get("schema")) or report["schema"] != 1:
        err("report.schema: expected 1")

    arch = report.get("arch")
    if check_keys(arch, ["abi", "bits"], "arch"):
        if arch.get("abi") not in ABIS:
            err(f"arch.abi: unexpected value {arch.get('abi')!r}")
        need_int(arch, "bits", "arch")
        if arch.get("abi") in ("ARM64", "X86_64") and arch.get("bits") != 64:
            err("arch.bits: 64-bit ABI must report bits=64")

    page = report.get("page")
    if check_keys(page, ["size_bytes", "requires_16k_shim"], "page"):
        if need_int(page, "size_bytes", "page", minimum=1):
            if need_bool(page, "requires_16k_shim", "page"):
                if page["requires_16k_shim"] != (page["size_bytes"] > 4096):
                    err("page.requires_16k_shim: must match size_bytes > 4096")

    elf = report.get("elf")
    if check_keys(elf, ["load_align", "all_load_16k"], "elf"):
        if need_int(elf, "load_align", "elf"):
            if need_bool(elf, "all_load_16k", "elf") and elf["all_load_16k"]:
                align = elf["load_align"]
                if align < 16384 or align % 16384 != 0:
                    err("elf.load_align: all_load_16k requires a 16 KB multiple")

    cpu = report.get("cpu")
    if check_keys(cpu, ["arm64", "gate", "hwcap", "fp", "crc32", "missing"], "cpu"):
        need_bool(cpu, "arm64", "cpu")
        need_int(cpu, "hwcap", "cpu")
        need_bool(cpu, "fp", "cpu")
        need_bool(cpu, "crc32", "cpu")
        if cpu.get("gate") not in GATES:
            err(f"cpu.gate: unexpected value {cpu.get('gate')!r}")
        missing = cpu.get("missing")
        if not isinstance(missing, list) or any(
                not isinstance(v, str) for v in missing):
            err("cpu.missing: expected list of strings")
            missing = None
        if isinstance(cpu.get("arm64"), bool):
            if not cpu["arm64"]:
                if cpu.get("gate") != "n/a":
                    err("cpu.gate: non-arm64 must be n/a")
                if cpu.get("hwcap") != 0 or cpu.get("fp") is not False or \
                        cpu.get("crc32") is not False:
                    err("cpu: non-arm64 must report zero hwcap and false bits")
                if missing is not None and missing != []:
                    err("cpu.missing: non-arm64 must have no missing features")
            else:
                expected = []
                if cpu.get("fp") is False:
                    expected.append("FEAT_FP")
                if cpu.get("crc32") is False:
                    expected.append("FEAT_CRC32")
                if missing is not None and missing != expected:
                    err(f"cpu.missing: expected {expected}, got {missing}")
                want_gate = "pass" if not expected else "blocked"
                if cpu.get("gate") != want_gate:
                    err(f"cpu.gate: expected {want_gate}")

    vulkan = report.get("vulkan")
    if check_keys(vulkan, VULKAN_KEYS, "vulkan"):
        need_int(vulkan, "status", "vulkan", minimum=-1000, maximum=0)
        for key in VULKAN_STRINGS:
            need_str(vulkan, key, "vulkan",
                     allow_empty=key not in ("gpu_family", "fallback_reason"))
        for key in VULKAN_BOOLS:
            need_bool(vulkan, key, "vulkan")
        for key in VULKAN_IDS:
            need_int(vulkan, key, "vulkan", minimum=0, maximum=0xFFFFFFFF)
        for key in ("api_major", "api_minor", "api_patch"):
            need_int(vulkan, key, "vulkan")
        if vulkan.get("gpu_family") not in GPU_FAMILIES:
            err(f"vulkan.gpu_family: unexpected value {vulkan.get('gpu_family')!r}")
        if vulkan.get("status") == 0:
            for key in ("provider", "path", "driver", "device", "vendor"):
                need_str(vulkan, key, "vulkan")
            if is_int(vulkan.get("api_major")) and vulkan["api_major"] < 1:
                err("vulkan.api_major: usable driver must report API >= 1")
            want_api = (f"{vulkan.get('api_major')}.{vulkan.get('api_minor')}."
                        f"{vulkan.get('api_patch')}")
            if vulkan.get("api_version") != want_api:
                err(f"vulkan.api_version: expected {want_api}")
            if vulkan.get("single_process") != (
                    vulkan.get("android_surface") is True and
                    vulkan.get("graphics_queue") is True):
                err("vulkan.single_process: must equal android_surface && graphics_queue")
            if vulkan.get("cross_process") != (
                    vulkan.get("external_memory_fd") is True and
                    vulkan.get("dma_buf") is True):
                err("vulkan.cross_process: must equal external_memory_fd && dma_buf")
        elif is_int(vulkan.get("status")):
            for key in VULKAN_BOOLS:
                if vulkan.get(key) is not False:
                    err(f"vulkan.{key}: must be false when status != 0")
            for key in ("api_major", "api_minor", "api_patch"):
                if vulkan.get(key) != 0:
                    err(f"vulkan.{key}: must be 0 when status != 0")
            if vulkan.get("api_version") != "0.0.0":
                err("vulkan.api_version: must be 0.0.0 when status != 0")

    surface = report.get("surface")
    surface_status = None
    if check_keys(surface, ["status", "report", "vk_result"], "surface"):
        surface_status = surface.get("status")
        if surface_status not in ("pass", "fail", "untested"):
            err(f"surface.status: unexpected value {surface_status!r}")
        if need_str(surface, "vk_result", "surface"):
            vk_result = surface["vk_result"]
            if vk_result != "none" and not re.fullmatch(
                    r"VK_[A-Z0-9_]+", vk_result):
                err(f"surface.vk_result: unexpected value {vk_result!r}")
            if need_str(surface, "report", "surface", allow_empty=True):
                text = surface["report"]
                if surface_status == "pass":
                    if not text.startswith("PASS"):
                        err("surface.report: pass must start with PASS")
                    if vk_result != "VK_SUCCESS":
                        err("surface.vk_result: pass must be VK_SUCCESS")
                elif surface_status == "fail":
                    if not text.startswith("FAIL"):
                        err("surface.report: fail must start with FAIL")
                    match = re.search(r"(VK_[A-Z0-9_]+)\(-?\d+\)", text)
                    want = match.group(1) if match else "none"
                    if vk_result != want:
                        err(f"surface.vk_result: expected {want}")
                elif surface_status == "untested":
                    if text:
                        err("surface.report: untested must be empty")
                    if vk_result != "none":
                        err("surface.vk_result: untested must be none")
        if surface_status == "pass" and isinstance(vulkan, dict):
            if vulkan.get("status") != 0:
                err("surface.status: pass requires vulkan.status=0")
            if vulkan.get("android_surface") is not True:
                err("surface.status: pass requires vulkan.android_surface=true")

    triangle = report.get("triangle")
    if check_keys(triangle, ["status", "report"], "triangle"):
        status = triangle.get("status")
        if status not in ("pass", "fail", "skip"):
            err(f"triangle.status: unexpected value {status!r}")
        if need_str(triangle, "report", "triangle"):
            if status == "pass" and not triangle["report"].startswith("PASS"):
                err("triangle.report: pass must start with PASS")
            if status == "skip" and not triangle["report"].startswith("SKIP"):
                err("triangle.report: skip must start with SKIP")
        if isinstance(vulkan, dict):
            if (vulkan.get("status") == 0 and status == "skip" and
                    surface_status == "untested"):
                err("triangle.status: usable driver must not skip the triangle")
            if vulkan.get("status") != 0 and status != "skip":
                err("triangle.status: no usable driver must report skip")

    turnip = report.get("turnip")
    if check_keys(turnip, ["ready", "report"], "turnip"):
        need_bool(turnip, "ready", "turnip")
        need_str(turnip, "report", "turnip", allow_empty=True)

    req_keys = ["page_size_4k", "cpu_gate", "vulkan_api",
                "android_surface", "bcn", "memory_features"]
    req = report.get("requirements")
    if check_keys(req, req_keys, "requirements"):
        for key in req_keys:
            if req.get(key) not in ("pass", "fail", "untested"):
                err(f"requirements.{key}: expected pass, fail, or untested")

        if isinstance(page, dict) and is_int(page.get("size_bytes")):
            want = "pass" if page["size_bytes"] == 4096 else "fail"
            if req.get("page_size_4k") != want:
                err(f"requirements.page_size_4k: expected {want}")

        if isinstance(cpu, dict) and isinstance(cpu.get("arm64"), bool):
            if not cpu["arm64"]:
                want = "untested"
            else:
                want = "pass" if cpu.get("gate") == "pass" else "fail"
            if req.get("cpu_gate") != want:
                err(f"requirements.cpu_gate: expected {want}")

        if isinstance(vulkan, dict) and is_int(vulkan.get("status")):
            ready = vulkan["status"] == 0
            api_ok = (is_int(vulkan.get("api_major")) and
                      vulkan["api_major"] >= 1)
            checks = {
                "vulkan_api": ready and api_ok,
                "bcn": ready and vulkan.get("bcn") is True,
                "memory_features": (ready and
                                    vulkan.get("external_memory_fd") is True and
                                    vulkan.get("gpl") is True),
            }
            for key, ok in checks.items():
                want = "pass" if ok else "fail"
                if req.get(key) != want:
                    err(f"requirements.{key}: expected {want}")

        if isinstance(surface, dict) and surface.get("status") in (
                "pass", "fail", "untested"):
            want = surface["status"]
            if req.get("android_surface") != want:
                err(f"requirements.android_surface: expected {want}")

    return errors


def main():
    if len(sys.argv) > 2:
        sys.exit("usage: device_report_schema.py <report.json | ->")
    source = sys.argv[1] if len(sys.argv) == 2 else "-"
    try:
        text = sys.stdin.read() if source == "-" else open(
            source, "r", encoding="utf-8").read()
        report = json.loads(text)
    except (OSError, ValueError) as exc:
        sys.exit(f"FAIL: cannot read device report JSON: {exc}")
    errors = validate(report)
    if errors:
        for item in errors:
            print(f"FAIL: {item}", file=sys.stderr)
        sys.exit(1)
    print(f"device report schema ok: {len(text.strip())} bytes")


if __name__ == "__main__":
    main()
