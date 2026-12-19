# SdSpiBlockDxe — Agent & Developer Architecture Guide (v3.0.0)

**Version:** 3.0.0  
**Maintainer:** alricsca  
**License:** Dual-licensed — BSD-2-Clause-Patent / GNU GPL v3+  
**Purpose:** Single-page developer/agent reference for the pure UEFI, zero-shim SD/MMC boot driver stack.

---

## 1. Core Architectural Decision (v3.0.0)

v3.0.0 removes the v2.2.0 proprietary shim framework (`Shims/`, `SdSpiShim.*`, `SdSpiShimOverride`, `SdSpiTool.efi`) and strictly enforces **standard UEFI / EDK2 protocol boundaries** so that generic block/boot logic and vendor-specific hardware drivers stay completely decoupled:

1. **Zero-Flag Default Behavior:** Drivers work out of the box with standards-compliant defaults and require no CLI flags or NVRAM variables.
2. **Optional Companion Configuration (`SdMmcConfig.ini`):** At `DriverEntry`, the driver inspects `EFI_LOADED_IMAGE_PROTOCOL` (`DeviceHandle` + `FilePath`) for a sibling `SdMmcConfig.ini` file. If present, declarative quirks/tuning are applied automatically; if absent (or dispatched from a Firmware Volume), defaults are used silently.
3. **Standard UEFI Extension APIs (No Proprietary Shims):**
   * **Complex SDHCI quirks:** Implement EDK2's `EDKII_SD_MMC_OVERRIDE_PROTOCOL` (`MdeModulePkg/Include/Protocol/SdMmcOverride.h`).
   * **Proprietary non-SDHCI host controllers (e.g., RealTek RTS52xx, Alcor):** Implement an independent `.efi` driver producing UEFI's standard `EFI_SD_MMC_PASS_THRU_PROTOCOL` (`MdePkg/Include/Protocol/SdMmcPassThru.h`) so EDK2's unmodified `SdDxe.efi` automatically exposes `EFI_BLOCK_IO_PROTOCOL` → `PartitionDxe` → `FatDxe` → UEFI Boot.
   * **Embedded SPI-wired SD slots:** Expose the slot through UEFI PI 1.8 `EFI_SPI_HC_PROTOCOL` + `EFI_SPI_CONFIGURATION_PROTOCOL` (using `gSdSpiBlockPeripheralDriverGuid`).

---

## 2. Protocol & Stack Rules (Strict Compliance)

* **Primary Onboard SD Boot Bundle (PCIe SDHCI):**
  * `SdMmcConfigOverrideDxe.efi` (optional, auto-reads sibling `SdMmcConfig.ini`, produces `EDKII_SD_MMC_OVERRIDE_PROTOCOL`)
  * `MdeModulePkg/Bus/Pci/SdMmcPciHcDxe/SdMmcPciHcDxe.inf` (unmodified EDK2)
  * `MdeModulePkg/Bus/Sd/SdDxe/SdDxe.inf` (unmodified EDK2)
* **Optional Pure PI 1.8 SPI-Mode Block Driver (`SdSpiBlockDxe.efi`):**
  * Scoped strictly to embedded/SBC platforms with a physically SPI-wired SD slot and a PI 1.8 SPI stack.
  * **Recommended:** Bind via `EFI_DRIVER_BINDING_PROTOCOL` on `EFI_SPI_HC_PROTOCOL` + `EFI_SPI_CONFIGURATION_PROTOCOL` (enables ≥ 74 dummy clocks with CS high, dynamic 400 kHz → 25 MHz clock switching, and continuous CS across polling).
  * **Alternative:** Bind via `LocateHandleBuffer` + `RegisterProtocolNotify` on `gSdSpiBlockPeripheralDriverGuid` for `EFI_SPI_IO_PROTOCOL` (never reference a non-existent `gEfiSpiIoProtocolGuid`, and use only `Transaction()` / `UpdateSpiPeripheral()`).
  * **Do NOT use:** `EFI_LEGACY_SPI_CONTROLLER_PROTOCOL` (BIOS NOR flash locking only), non-standard `EFI_GPIO_PROTOCOL`, or proprietary shim vtables.
  * **Supported SPI card types:** SDSC, SDHC, SDXC, and legacy MMC (not SDUC, which does not support SPI mode).

---

## 3. Authoritative Specification Files

* [SdSpiBlockDxe_DesignArchitecture_v3.0.0.md](specifications/SdSpiBlockDxe_DesignArchitecture_v3.0.0.md) — Full architecture, layering, SPI/SDHCI protocols, build layout, and boot deployment.
* [SdSpiBlockDxe_ConfigAndExtensionApi_v1.0.md](specifications/SdSpiBlockDxe_ConfigAndExtensionApi_v1.0.md) — `SdMmcConfig.ini` schema, section precedence, bounded register-op syntax, and third-party UEFI protocol checklists.
* [SdSpiBlockDxe_Spec.json](specifications/SdSpiBlockDxe_Spec.json) — Machine-readable unified v3.0 specification.
* [SdSpiBlockDxe_Roadmap_v3.0.0.pbext](specifications/SdSpiBlockDxe_Roadmap_v3.0.0.pbext) — Implementation milestones and changelog.
* [SdSpiBlockDxe_ValidationMatrix_v3.0.0.pbext](specifications/SdSpiBlockDxe_ValidationMatrix_v3.0.0.pbext) — Unit and QEMU/OVMF integration test matrix.

---

## 4. Implementation Guardrails for Contributors & Agents

1. **Never reintroduce a custom shim registry** or vendor-specific hardware probes inside generic block/override code.
2. **Keep `SdMmcConfig.ini` strictly bounded and optional:** Max 64 KiB file size, ≤ 16 register ops per phase, capped stall/poll timeouts, and silent fallback to defaults on missing file or Firmware Volume launch.
3. **UEFI Block I/O correctness:**
   * Always validate `Lba <= LastBlock`, no `Lba + BlockCount` overflow, and `Lba + BlockCount - 1 <= LastBlock`.
   * In `EFI_BLOCK_IO2_PROTOCOL`, set `Token->TransactionStatus` and signal `Token->Event` when `Token != NULL && Token->Event != NULL`.
   * Use `TimerLib` (`GetTimeInNanoSecond(GetPerformanceCounter())`) for timeouts—never divide raw performance counters by magic constants.
   * Use real RFC-4122 GUIDs in `.inf`, `.dec`, and device path definitions.
4. **SPI-mode init order:** Wait ≥ 1 ms for power stabilization → set clock 100–400 kHz → send ≥ 74 dummy clocks with **CS deasserted (High)** → assert CS and send `CMD0` → `CMD8` → `CMD55`+`ACMD41`/`CMD1` → `CMD58` (check `Ocr[0] & BIT6` for CCS) → `CMD59` → `CMD16` (SDSC) → `CMD9` (CSD) → switch clock ≤ 25 MHz.
