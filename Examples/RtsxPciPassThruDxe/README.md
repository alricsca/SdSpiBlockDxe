# RtsxPciPassThruDxe — Standalone Third-Party Extension API Example

This is an optional, **completely decoupled** reference example demonstrating **Extension API 2** from [SdSpiBlockDxe_ConfigAndExtensionApi_v1.0.md](../../specifications/SdSpiBlockDxe_ConfigAndExtensionApi_v1.0.md): implementing UEFI's standard `EFI_SD_MMC_PASS_THRU_PROTOCOL` for a proprietary non-SDHCI PCIe card reader (RealTek **RTS5264**, `0x10EC:0x5264`) without modifying any core drivers or introducing a shim framework.

## Architecture

```text
  Built-in UEFI Firmware:  PartitionDxe -> FatDxe -> UEFI Boot Manager
                                   ▲
                        EFI_BLOCK_IO_PROTOCOL / 2
                                   │
  Unmodified EDK2:             SdDxe.efi
                                   ▲
                     EFI_SD_MMC_PASS_THRU_PROTOCOL
                                   │
  This Example:          RtsxPciPassThruDxe.efi   (standalone, depends only on MdePkg)
                                   ▲
                          EFI_PCI_IO_PROTOCOL     (0x10EC:0x5264, BAR1 MMIO + ADMA)
```

Notice `[Packages]` in `RtsxPciPassThruDxe.inf` depends **only on `MdePkg/MdePkg.dec`**—zero dependency on `SdSpiBlockDxe` or `SdMmcConfigOverrideDxe`.

## Building

Enable optional examples when invoking `build.sh`:

```sh
BUILD_EXAMPLES=TRUE ./build.sh X64 RELEASE
```

Output binary: `../edk2/Build/SdSpiBlockDxe/RELEASE_GCC/X64/RtsxPciPassThruDxe.efi`

## Usage (EFI Shell / Bootloader)

Load alongside unmodified EDK2 `SdDxe.efi` (no flags required):

```sh
load \EFI\Drivers\RtsxPciPassThruDxe.efi
load \EFI\Drivers\SdDxe.efi
connect -r
map -r
```

> **Hardware validation note:** QEMU does not emulate the RealTek RTS5264 PCIe silicon (`0x10EC:0x5264`), so register/DMA/clock/response logic is verified by host unit tests (`tests/unit_tests.c`) and requires physical RTS5264 hardware for live end-to-end validation.
