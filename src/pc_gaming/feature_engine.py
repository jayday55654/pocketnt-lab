#!/usr/bin/env python3
import argparse
import json
import sys
from pathlib import Path

def validate_manifest(data: dict) -> list[str]:
    errors = []
    if data.get("schema_version") != 2:
        errors.append("schema_version must be 2")
    gfx = data.get("graphics", {})
    if gfx.get("renderer_backend") not in {"vulkan", "opengl", "d3d12"}:
        errors.append("invalid graphics.renderer_backend")
    cont = data.get("container_and_virtualization", {})
    if not cont.get("runtime_layers"):
        errors.append("runtime_layers must not be empty")
    pacing = data.get("frame_pacing_and_power", {})
    if pacing.get("frame_queue_depth", 0) < 1:
        errors.append("frame_queue_depth must be >= 1")
    tel = data.get("overlay_and_telemetry", {})
    for req in ("fps", "frametime_ms", "gpu_util", "temp_c"):
        if req not in tel.get("metrics", []):
            errors.append(f"missing telemetry metric: {req}")
    return errors

def parse_profile(path: Path) -> dict[str, str]:
    out = {}
    if not path.exists():
        return out
    for raw in path.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        k, v = line.split("=", 1)
        out[k.strip()] = v.strip().strip('"').strip("'")
    return out

def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--manifest", required=True)
    ap.add_argument("--profile", default="")
    ap.add_argument("--emit-env", default="")
    ap.add_argument("--strict", action="store_true")
    args = ap.parse_args()

    data = json.loads(Path(args.manifest).read_text(encoding="utf-8"))
    errs = validate_manifest(data)
    if errs:
        for e in errs:
            print(f"MANIFEST ERROR: {e}", file=sys.stderr)
        return 1

    prof = parse_profile(Path(args.profile)) if args.profile else {}
    gfx = data["graphics"]
    cont = data["container_and_virtualization"]
    pacing = data["frame_pacing_and_power"]
    tel = data["overlay_and_telemetry"]

    env = {
        "POCKET_PC_STRICT_CI": "1" if data.get("strict_ci") else "0",
        "POCKET_RENDERER_BACKEND": str(gfx["renderer_backend"]),
        "POCKET_COMPOSITOR": str(gfx["android_ui_compositor"]),
        "POCKET_CPU_TRANSLATOR": str(cont["cpu_translation"]),
        "POCKET_FRAME_QUEUE_DEPTH": str(pacing["frame_queue_depth"]),
        "POCKET_FPS_CAP": str(prof.get("FRAME_CAP", pacing["fps_cap"])),
        "POCKET_OVERLAY_ENABLED": "1" if (tel.get("enabled", True) and prof.get("ENABLE_OVERLAY", "1") == "1") else "0",
        "PROTON_ENABLE_NVAPI": "0",
        "WINEESYNC": "1" if cont.get("esync") else "0",
        "WINEFSYNC": "1" if cont.get("fsync") else "0",
    }
    if prof.get("ENABLE_SYNC", cont.get("ntsync", "auto")) == "ntsync":
        env["WINE_ENABLE_NTSYNC"] = "1"
    overrides = cont.get("dll_overrides", {})
    if overrides:
        env["WINEDLLOVERRIDES"] = ";".join(f"{k}={v}" for k, v in overrides.items())
    if prof.get("DXVK_HUD"):
        env["DXVK_HUD"] = prof["DXVK_HUD"]
    if prof.get("VKD3D_CONFIG"):
        env["VKD3D_CONFIG"] = prof["VKD3D_CONFIG"]

    if args.emit_env:
        out = Path(args.emit_env)
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text("\n".join(f'export {k}="{v}"' for k, v in sorted(env.items())) + "\n", encoding="utf-8")
    print(f"OK: validated {args.manifest} ({len(env)} keys)")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
