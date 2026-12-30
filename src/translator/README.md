# Translation Layer Notes
- x64 -> ARM64: Upstream PocketNT uses Prism; open-source research alternatives include FEX-Emu and Box64.
- x86 / WOW64: Missing 32-bit thunking blocks legacy installers, launchers, and anti-cheat helpers.
- D3D -> Vulkan: Requires DXVK (D3D9-11) and VKD3D-Proton (D3D12) plus ANativeWindow swapchain bridging.
