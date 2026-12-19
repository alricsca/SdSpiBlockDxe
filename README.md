# SdSpiBlockDxe

A pure UEFI-compliant, zero-shim SD/MMC boot driver stack for exposing SD cards via `EFI_BLOCK_IO_PROTOCOL` / `EFI_BLOCK_IO2_PROTOCOL` so UEFI firmware (`PartitionDxe` + `FatDxe`) can mount FAT32 EFI System Partitions and boot directly from SD media.

## Architecture (v3.0.0)

* **Zero-Flag Defaults + Optional Companion Config:** Works out of the box with no CLI flags or NVRAM variables. If an optional `SdMmcConfig.ini` file is placed in the same directory as the `.efi` driver, matching controller quirks and timing overrides are loaded automatically; if absent, pure UEFI defaults are used.
* **Primary Onboard SD Reader Stack (PCIe SDHCI):** Uses unmodified EDK2 `SdMmcPciHcDxe.efi` + `SdDxe.efi` paired with an optional zero-flag `SdMmcConfigOverrideDxe.efi` (`EDKII_SD_MMC_OVERRIDE_PROTOCOL`) for data-driven SDHCI quirks.
* **Standard Third-Party Extension APIs (No Proprietary Shims):**
  * Complex SDHCI quirks → implement EDK2's `EDKII_SD_MMC_OVERRIDE_PROTOCOL`.
  * Non-SDHCI proprietary PCIe readers (e.g., RealTek RTS52xx, Alcor) → implement a standalone `.efi` driver producing UEFI's standard `EFI_SD_MMC_PASS_THRU_PROTOCOL` (automatically consumed by EDK2 `SdDxe.efi`).
* **Optional Pure UEFI PI 1.8 SPI-Mode Block Driver (`SdSpiBlockDxe.efi`):** For embedded/SBC platforms where an SD socket is physically wired to a PI 1.8-exposed SPI bus (`EFI_SPI_HC_PROTOCOL` + `EFI_SPI_CONFIGURATION_PROTOCOL` or `EFI_SPI_IO_PROTOCOL` via `gSdSpiBlockPeripheralDriverGuid`).

## Specifications

* [Design & Architecture (v3.0.0)](specifications/SdSpiBlockDxe_DesignArchitecture_v3.0.0.md)
* [Configuration File & Extension API Reference (v1.0.0)](specifications/SdSpiBlockDxe_ConfigAndExtensionApi_v1.0.md)
* [Unified Machine-Readable Spec (JSON)](specifications/SdSpiBlockDxe_Spec.json)
* [Roadmap (v3.0.0)](specifications/SdSpiBlockDxe_Roadmap_v3.0.0.pbext)
* [Validation Matrix (v3.0.0)](specifications/SdSpiBlockDxe_ValidationMatrix_v3.0.0.pbext)

## License

This project is dual-licensed:

- [GNU GPL v3 (or later)](LICENSE.txt)
- [BSD 2-Clause License](BSD-2-Clause.txt)

You may choose which license you prefer to use.

Note: This project depends on EDK2, which is itself licensed under the BSD-2-Clause-Patent license (with some components under MIT or similar permissive licenses). Any portions of EDK2 code incorporated into this project remain under their original licenses.
