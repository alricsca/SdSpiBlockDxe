# SdSpiBlockDxe — Design and Architecture Document (Pure UEFI / Zero-Shim Edition)

**Version:** 3.0.0  
**Maintainer:** alricsca  
**License:** Dual-licensed — BSD-2-Clause-Patent / GNU GPL v3+  
**Purpose:** Architecture specification for a pure UEFI-compliant, installable SD/MMC boot driver stack that requires zero proprietary shims, runs zero-flag by default, automatically consumes an optional declarative companion config file when present, and documents standard UEFI protocol APIs for third-party hardware extensions.

---

## Table of Contents

1. Overview & Architectural Shift (v2.2.0 → v3.0.0)
2. Core Design Principles
3. Layered UEFI Stack Architecture
4. Zero-Flag Discovery & Companion Config File (`SdMmcConfig.ini`)
5. Standard UEFI Extension APIs (Replacing Vendor Shims)
6. Optional PI 1.8 SPI-Mode SD Block Driver (Embedded/SBC Scope)
7. Block I/O, Partitioning & UEFI Boot Flow
8. Media Handling, Card Types & Constraints
9. EDK2 Package & Component Organization
10. Deployment & Boot Loading (No Flags Required)
11. Testing & Validation Strategy
12. Migration & Pending Work
13. References

---

## 1. Overview & Architectural Shift (v2.2.0 → v3.0.0)

Earlier revisions (v2.1.1 – v2.2.0) attempted to merge two fundamentally incompatible worlds inside a single SPI block driver:

1. A generic SD-over-SPI block driver, and
2. A 30-slot proprietary vendor shim framework attempting to drive non-SPI PCIe card readers (such as RealTek RTS5209/RTS5264) and legacy BIOS flash SPI controllers.

That coupling poisoned both sides: the core driver accumulated non-standard protocols (`EFI_GPIO_PROTOCOL`, fabricated `gEfiSpiIoProtocolGuid`, misused `EFI_LEGACY_SPI_CONTROLLER_PROTOCOL`), locking/concurrency complexity, and platform-specific hacks, while still being unable to cleanly drive standard onboard PC SD card readers.

**v3.0.0 cleanly separates these concerns using standard UEFI/PI protocol boundaries:**

| Removed from v2.2.0                                                                  | Replaced in v3.0.0 With                                                                                                                                      |
| ------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| 30-slot custom shim registry (`SD_SPI_SHIM_VTABLE`, `SdSpiShim.c`)                   | Standard UEFI protocols: **`EDKII_SD_MMC_OVERRIDE_PROTOCOL`** (for SDHCI quirks) and **`EFI_SD_MMC_PASS_THRU_PROTOCOL`** (for proprietary host controllers)  |
| `SdSpiShimOverride` NVRAM variable & `SdSpiTool.efi` CLI flags                       | **Zero-flag default behavior** + automatic sibling config file discovery (`SdMmcConfig.ini`) next to the `.efi` binary                                       |
| Built-in RealTek / Haswell vendor shims inside core driver                           | Independent, installable third-party `.efi` drivers implementing standard UEFI protocols                                                                     |
| Fabricated `gEfiSpiIoProtocolGuid` & non-existent `SetChipSelect`/`Transfer` methods | Compliant PI 1.8 **`EFI_SPI_HC_PROTOCOL` + `EFI_SPI_CONFIGURATION_PROTOCOL`** (or `EFI_SPI_IO_PROTOCOL` bound via driver-specific `SpiPeripheralDriverGuid`) |
| `EFI_LEGACY_SPI_CONTROLLER_PROTOCOL` (BIOS NOR flash only)                           | Removed                                                                                                                                                      |
| Non-standard `EFI_GPIO_PROTOCOL`                                                     | Removed; in-band SPI/SD card detection (`CMD0`/`CMD13`) and CSD write-protect bits                                                                           |
| SDUC in SPI mode (prohibited by SD spec)                                             | Scoped accurately to SDSC, SDHC, SDXC (and legacy MMC) in SPI mode; full SD modes via `EFI_SD_MMC_PASS_THRU_PROTOCOL`                                        |

---

## 2. Core Design Principles

1. **Pure UEFI First:** Core drivers consume and produce only standard UEFI 2.8+ / EDK2 MdePkg/MdeModulePkg protocols (plus UEFI PI 1.8 strictly for the optional SPI-mode module).
2. **Zero-Flag UX:** Loading the `.efi` driver(s) works immediately with safe, standards-compliant defaults. Users never have to pass CLI arguments or manage NVRAM override variables.
3. **Smart Optional Configuration:** If a declarative `SdMmcConfig.ini` file exists in the same filesystem directory as the loaded `.efi` image, the driver automatically reads and applies matching quirks/tuning; if absent (or loaded from a Firmware Volume), it falls back silently to defaults.
4. **No Proprietary Shims in Core:** Hardware that requires custom register-level programming beyond declarative quirks is cleanly delegated to standalone `.efi` drivers implementing documented, standard UEFI protocols.
5. **Bootable ESP Support:** Any exposed card installs `EFI_BLOCK_IO_PROTOCOL`, `EFI_BLOCK_IO2_PROTOCOL`, and `EFI_DEVICE_PATH_PROTOCOL`, enabling UEFI's native `PartitionDxe` + `FatDxe` stack to mount the FAT32 EFI System Partition and boot `\EFI\BOOT\BOOT<ARCH>.EFI`.

---

## 3. Layered UEFI Stack Architecture

### 3.1 Primary Path — Onboard PC / Laptop SD Readers (Pure UEFI)

Most standard x86/ARM systems wire onboard SD readers to PCIe (SDHCI or proprietary bridges) or internal USB, not SPI. The pure UEFI stack uses UEFI's native `EFI_SD_MMC_PASS_THRU_PROTOCOL` boundary:

```text
  ┌─────────────────────────────────────────────────────────────────────┐
  │ Built-in UEFI Firmware:  PartitionDxe → FatDxe → UEFI Boot Manager  │
  └──────────────────────────────────▲──────────────────────────────────┘
                                     │ EFI_BLOCK_IO_PROTOCOL / BLOCK_IO2
                                     │ EFI_DEVICE_PATH_PROTOCOL
  ┌──────────────────────────────────┴──────────────────────────────────┐
  │ Block Layer:  EDK2 SdDxe.efi (100% generic, unmodified)             │
  └──────────────────────────────────▲──────────────────────────────────┘
                                     │ EFI_SD_MMC_PASS_THRU_PROTOCOL
           ┌─────────────────────────┴──────────────────────────┐
           │                                                    │
  ┌────────┴──────────────────────────┐    ┌────────────────────┴──────────────────┐
  │ Standard PCIe SDHCI Host Driver   │    │ Optional 3rd-Party Host Driver(s)     │
  │ EDK2 SdMmcPciHcDxe.efi            │    │ (Standalone .efi per silicon family,  │
  │   ▲                               │    │  e.g. RealTek RTS52xx, Alcor, TI)     │
  │   │ EDKII_SD_MMC_OVERRIDE_PROTOCOL│    │                                       │
  │   │ (optional, zero-flag)         │    │ Consumes: EFI_PCI_IO_PROTOCOL         │
  │ ┌─┴─────────────────────────────┐ │    │ Produces: EFI_SD_MMC_PASS_THRU_PROTOCOL│
  │ │ SdMmcConfigOverrideDxe.efi    │ │    └────────────────────▲──────────────────┘
  │ │ Auto-reads sibling            │ │                         │
  │ │ SdMmcConfig.ini if present    │ │                         │
  │ └───────────────────────────────┘ │                         │
  └────────▲──────────────────────────┘                         │
           │ EFI_PCI_IO_PROTOCOL                                │
  ┌────────┴────────────────────────────────────────────────────┴───────┐
  │ Platform UEFI Firmware (PCI Bus Driver — exposed on all PCs)        │
  └─────────────────────────────────────────────────────────────────────┘
```

- **Internal USB SD Readers:** Already handled natively by UEFI's built-in `UsbMassStorageDxe` (`EFI_USB_IO_PROTOCOL` → `EFI_BLOCK_IO_PROTOCOL`).
- **Standard PCIe SDHCI Readers (PCI Class `0x08`/`0x05`):** Handled out of the box by `SdMmcPciHcDxe.efi` + `SdDxe.efi`, enhanced automatically if `SdMmcConfigOverrideDxe.efi` finds `SdMmcConfig.ini`.
- **Non-SDHCI Proprietary PCIe Readers (e.g., RealTek RTS5209/RTS5264):** Supported cleanly by interested third parties via standalone `.efi` drivers implementing `EFI_SD_MMC_PASS_THRU_PROTOCOL` (no modification to `SdDxe` or the config driver).

### 3.2 Optional Path — SPI-Wired SD Slots (Embedded / SBC Platforms)

For platforms where an SD/MMC socket is physically wired to a general-purpose SPI bus and the firmware implements the **UEFI PI 1.8 SPI stack**:

```text
  PartitionDxe → FatDxe → UEFI Boot Manager
                     ▲
    EFI_BLOCK_IO_PROTOCOL / EFI_BLOCK_IO2_PROTOCOL / EFI_DEVICE_PATH_PROTOCOL
                     │
           SdSpiBlockDxe.efi   (optional sibling SdMmcConfig.ini for SPI tuning)
                     ▲
    EFI_SPI_HC_PROTOCOL + EFI_SPI_CONFIGURATION_PROTOCOL  (Recommended)
       — OR —
    EFI_SPI_IO_PROTOCOL (installed under gSdSpiBlockPeripheralDriverGuid)
                     ▲
    Platform PI 1.8 SPI Host Controller & Board Configuration Drivers
```

---

## 4. Zero-Flag Discovery & Companion Config File (`SdMmcConfig.ini`)

### 4.1 Automatic Discovery Rules

At `DriverEntry`, the config module performs zero-flag discovery:

1. Open `EFI_LOADED_IMAGE_PROTOCOL` on `ImageHandle`.
2. Check if `LoadedImage->DeviceHandle` supports `EFI_SIMPLE_FILE_SYSTEM_PROTOCOL`.
   - If not (e.g., driver is dispatched from a BIOS Firmware Volume), return `EFI_SUCCESS` and use built-in defaults.
3. Derive the parent directory from `LoadedImage->FilePath` and attempt to open `SdMmcConfig.ini` in that directory (with optional fallback to `\EFI\Drivers\SdMmcConfig.ini`).
4. If the file does not exist, return `EFI_SUCCESS` and use built-in defaults.
5. If present, read into memory (bounded to `MAX_CONFIG_FILE_SIZE`, e.g., 64 KiB), parse into an in-memory quirk table, and close the file handle immediately so no volume lock is held.
6. Malformed entries are logged via `DEBUG_WARN` and skipped; valid entries still apply, and parse failure never blocks driver startup.

### 4.2 Config File Scope (Declarative Quirks Only)

`SdMmcConfig.ini` uses plain-text INI syntax with sections matched in specificity order:

1. `[pci:VVVV:DDDD:SSSS:PPPP]` (PCI Vendor, Device, Subsystem Vendor, Subsystem Device)
2. `[pci:VVVV:DDDD]` (PCI Vendor, Device)
3. `[spi:<GUID>]` (SPI peripheral driver GUID or controller match)
4. `[default]` (fallback overrides)

Supported directive classes:

- **Binding control:** `Ignore = true|false`
- **Clock & bus overrides:** `BaseClockMHz`, `MaxClockMHz`, `MaxBusWidth` (`1` or `4`), `DisableUhs`, `DisableHighSpeed`, `DisableAdma2`, `ForcePio`
- **SDHCI capability masks:** `CapClearMask` (64-bit hex), `CapSetMask` (64-bit hex)
- **Timing & detection:** `PowerOnDelayMs`, `ResetDelayUs`, `CsDelayUs` (SPI), `ForceCardPresent`
- **Bounded declarative register ops** (attached to `ResetPre`, `ResetPost`, `InitHostPre`, `InitHostPost`): `pci_write8/16/32`, `mmio_write8/16/32`, `mmio_poll32`, `stall_us` (strictly bounded op count and timeout; no loops or arbitrary code).

> See [SdSpiBlockDxe_ConfigAndExtensionApi_v1.0.md](SdSpiBlockDxe_ConfigAndExtensionApi_v1.0.md) for the complete grammar, semantics, and examples.

---

## 5. Standard UEFI Extension APIs (Replacing Vendor Shims)

Instead of a proprietary in-driver shim registry, interested parties extend hardware support using **standard UEFI/EDK2 protocols**:

1. **Extension API 1 — Complex SDHCI Quirks (`EDKII_SD_MMC_OVERRIDE_PROTOCOL`)**
   - Defined in EDK2 `MdeModulePkg/Include/Protocol/SdMmcOverride.h` (`gEdkiiSdMmcOverrideProtocolGuid`, Version 3).
   - Exposes two callbacks:
     - `Capability(ControllerHandle, Slot, SdMmcHcSlotCapability, BaseClkFreq)`
     - `NotifyPhase(ControllerHandle, Slot, PhaseType, PhaseData)`
   - Used when an SDHCI controller requires dynamic C logic (e.g., PLL calculation, runtime tuning, or ACPI interaction) that cannot be expressed in `SdMmcConfig.ini`.
2. **Extension API 2 — Non-SDHCI Proprietary Host Controllers (`EFI_SD_MMC_PASS_THRU_PROTOCOL`)**
   - Defined in UEFI 2.6+ / `MdePkg/Include/Protocol/SdMmcPassThru.h` (`gEfiSdMmcPassThruProtocolGuid`).
   - Exposes five functions: `PassThru`, `GetNextSlot`, `BuildDevicePath`, `GetSlotNumber`, `ResetDevice`.
   - Any standalone `.efi` driver producing this protocol automatically integrates with EDK2's `SdDxe.efi` → `EFI_BLOCK_IO_PROTOCOL` → `PartitionDxe` → `FatDxe` → UEFI Boot.
   - Examples of hardware suited for this API: RealTek `RTS5209`/`RTS5229`/`RTS5264` PCIe readers, Alcor PCIe readers, or custom FPGA/MMIO SD controllers.
3. **Extension API 3 — PI 1.8 SPI Host Controllers (`EFI_SPI_HC_PROTOCOL` + `EFI_SPI_CONFIGURATION_PROTOCOL`)**
   - Defined in UEFI PI 1.8 / `MdePkg/Include/Protocol/SpiHc.h` and `SpiConfiguration.h`.
   - Platform firmware declares the SPI-wired SD slot in `EFI_SPI_CONFIGURATION_PROTOCOL` using `gSdSpiBlockPeripheralDriverGuid` so `SdSpiBlockDxe.efi` binds automatically without board-specific shims.

---

## 6. Optional PI 1.8 SPI-Mode SD Block Driver (Embedded/SBC Scope)

When targeting an embedded/SBC platform with a physically SPI-wired SD slot, `SdSpiBlockDxe.efi` follows strict PI 1.8 and SD Physical Layer 7.10 rules:

### 6.1 PI 1.8 Protocol Binding & Chip Select Compliance

- **Recommended binding (`EFI_SPI_HC_PROTOCOL` + `EFI_SPI_CONFIGURATION_PROTOCOL`):**
  - Uses standard `EFI_DRIVER_BINDING_PROTOCOL` on handles exposing `gEfiSpiHcProtocolGuid` and `EFI_DEVICE_PATH_PROTOCOL`.
  - Matches peripherals on the bus whose `SpiPeripheral->SpiPeripheralDriverGuid` equals `gSdSpiBlockPeripheralDriverGuid`.
  - Direct access to `SpiHc->ChipSelect()`, `SpiHc->Clock()`, and `SpiHc->Transaction()` guarantees:
    1. **≥ 74 dummy clocks with CS explicitly deasserted (High)** before `CMD0`.
    2. **Explicit clock transitions:** 100–400 kHz during card initialization, then up to `Min(SpiPart->MaxClockHz, SpiPeripheral->MaxClockHz, 25 MHz)` for data transfer.
    3. **Continuous CS assertion** across variable-length R1/data-token/busy polling loops.
- **Alternative binding (`EFI_SPI_IO_PROTOCOL`):**
  - Binds via `LocateHandleBuffer` + `RegisterProtocolNotify` on `gSdSpiBlockPeripheralDriverGuid` (matching EDK2's `SpiNorFlashJedecSfdpDxe`, as `SpiBusDxe` does not install a Device Path on child peripheral handles and there is no generic `gEfiSpiIoProtocolGuid`).
  - Must handle `EFI_SPI_IO_PROTOCOL.Transaction()` asserting/deasserting CS per call (using `UpdateSpiPeripheral()` for CS-high dummy clocks and clock-rate switching when the underlying `SpiBusDxe` ignores `ClockHz`).

### 6.2 SPI Command Frame & CRC

- 6-byte command frame: `[0x40 | CMD] [ARG31:24] [ARG23:16] [ARG15:8] [ARG7:0] [CRC7<<1 | 0x01]`.
- CRC7 polynomial: `x^7 + x^3 + 1` (`0x89`); CRC16 polynomial: `x^16 + x^12 + x^5 + 1` (`0x1021`).
- Initialization order (mandatory per SD Physical Layer spec):
  1. Power stabilization delay (≥ 1 ms, configurable via `PowerOnDelayMs`).
  2. Set SPI clock to 100–400 kHz.
  3. Deassert CS (`CS = High`) and clock ≥ 74 dummy cycles (10+ bytes of `0xFF` on MOSI).
  4. Assert CS (`CS = Low`) and send `CMD0` (expect `R1 = 0x01` idle state).
  5. Send `CMD8` (`0x000001AA`) to detect SDv2+ vs. SDv1/MMC.
  6. Poll `CMD55` + `ACMD41` (with HCS bit for SDv2+) or `CMD1` (for MMC) every 10–20 ms up to 1 second until `R1_IDLE_STATE` clears.
  7. Send `CMD58` (read OCR; check CCS bit `BIT6` in big-endian `Ocr[0]`, i.e., bit 30 of 32-bit OCR) to distinguish SDSC vs. SDHC/SDXC.
  8. Optionally configure CRC via `CMD59` according to `PcdForceSpiCrcCheck` / config.
  9. For SDSC cards, send `CMD16(512)` to set 512-byte block size.
  10. Send `CMD9` to read CSD, parse capacity and write-protect bits (`PERM_WRITE_PROTECT` / `TMP_WRITE_PROTECT`).
  11. Raise SPI clock to operational rate (≤ 25 MHz).

---

## 7. Block I/O, Partitioning & UEFI Boot Flow

Both the SDHCI/PassThru stack (`SdDxe.efi`) and the optional SPI-mode driver (`SdSpiBlockDxe.efi`) must satisfy UEFI 2.8+ Block I/O requirements:

- **Protocols Produced per Card Child Handle:**
  - `EFI_BLOCK_IO_PROTOCOL` (Revision 2+, `BlockSize = 512`, `RemovableMedia = TRUE`, accurate `LastBlock`, `MediaId` incremented on media change).
  - `EFI_BLOCK_IO2_PROTOCOL` (properly populates `Token->TransactionStatus` and calls `gBS->SignalEvent(Token->Event)` when `Token != NULL && Token->Event != NULL`).
  - `EFI_DEVICE_PATH_PROTOCOL` (valid parent device path + unique child node; must use newly generated real RFC-4122 GUIDs, never placeholder GUIDs).
- **Bounds & Buffer Validation:**
  - Reject `Lba > LastBlock`, integer overflow on `Lba + BlockCount`, and `Lba + BlockCount - 1 > LastBlock` with `EFI_INVALID_PARAMETER`.
  - Enforce `BufferSize % BlockSize == 0` (`EFI_BAD_BUFFER_SIZE`) and bounce-buffer unaligned pointers if `IoAlign > 1`.
- **Automatic Filesystem & Boot Integration:**
  - Once `EFI_BLOCK_IO_PROTOCOL` + `EFI_DEVICE_PATH_PROTOCOL` are installed and connected (`connect -r` or BDS connect), UEFI's built-in `PartitionDxe` parses GPT/MBR and `FatDxe` mounts the FAT32 ESP, exposing `EFI_SIMPLE_FILE_SYSTEM_PROTOCOL` for boot.

---

## 8. Media Handling, Card Types & Constraints

| Mode                               | Supported Card Types                                                                                | Max Clock                                      | Card Detect / Write Protect                                                                                       |
| ---------------------------------- | --------------------------------------------------------------------------------------------------- | ---------------------------------------------- | ----------------------------------------------------------------------------------------------------------------- |
| **SDHCI / `EFI_SD_MMC_PASS_THRU`** | SDSC, SDHC, SDXC, SDUC (host-dependent), eMMC/MMC                                                   | Per SDHCI / card capabilities (up to UHS-I/II) | Host controller native CD/WP status registers (or `ForceCardPresent` config quirk)                                |
| **SPI Mode (`SdSpiBlockDxe`)**     | SDSC (≤ 2 GB), SDHC (2–32 GB), SDXC (32 GB–2 TB), Legacy MMC _(SDUC does **not** support SPI mode)_ | 100–400 kHz init; ≤ 25 MHz operational         | In-band SPI detection (`CMD0` init / `CMD13` media check) + CSD write-protect flags (no GPIO protocol dependency) |

- **Timeouts:** Must use `GetTimeInNanoSecond(GetPerformanceCounter())` from `TimerLib` (never raw counter division) and stay watchdog-safe during multi-block I/O.

---

## 9. EDK2 Package & Component Organization

```text
SdSpiBlockDxe/
├── SdSpiBlockDxe.dec                          # Package declarations, GUIDs, PCDs
├── SdSpiBlockDxe.dsc                          # Package build file (X64, IA32, AARCH64)
├── ConfigOverride/                            # Pure UEFI companion-file quirk module
│   ├── SdMmcConfigOverrideDxe.inf             # Produces EDKII_SD_MMC_OVERRIDE_PROTOCOL
│   ├── SdMmcConfigOverrideDxe.c               # LoadedImage -> SimpleFS -> SdMmcConfig.ini
│   ├── ConfigParser.c / ConfigParser.h        # Bounded INI & reg-op parser
│   └── SdMmcConfig.example.ini                # Documented sample config
├── SdSpiBlockDxe/                             # Optional pure PI 1.8 SPI-mode SD block driver
│   ├── SdSpiBlockDxe.inf                      # Pure PI 1.8 INF (no shims, no GPIO, no LegacySpi)
│   ├── SdSpiBlockDxe.c / .h                   # DriverBinding / Entry / Unload
│   ├── SdSpiBlockIo.c / .h                    # EFI_BLOCK_IO + EFI_BLOCK_IO2
│   ├── SdSpiDevice.c / .h                     # SD-over-SPI state machine & init
│   ├── SdSpiCommands.c / .h                   # Command framing, R1/R3/R7, busy wait
│   ├── SdSpiHw.c / .h                         # Compliant PI 1.8 EFI_SPI_HC / EFI_SPI_IO wrapper
│   ├── CsdParser.c                            # CSD v1/v2 capacity & WP parsing
│   └── SdSpiDevicePath.c / .h                 # Valid child Device Path construction
├── Library/
│   ├── SdSpiCrcLib/                           # CRC7 & CRC16 unit-tested library
│   ├── SdSpiBufferLib/                        # Alignment & bounce-buffer helpers
│   └── SdSpiDebugLib/                         # Clean EDK2 DebugLib wrapper
├── specifications/
│   ├── SdSpiBlockDxe_DesignArchitecture_v3.0.0.md
│   ├── SdSpiBlockDxe_ConfigAndExtensionApi_v1.0.md
│   ├── SdSpiBlockDxe_Spec.json
│   ├── SdSpiBlockDxe_Roadmap_v3.0.0.pbext
│   └── SdSpiBlockDxe_ValidationMatrix_v3.0.0.pbext
└── tests/                                     # Host unit tests (CRC, CSD, ConfigParser)
```

_For standard PCIe SDHCI onboarding, `SdSpiBlockDxe.dsc` can also build EDK2's unmodified `MdeModulePkg/Bus/Pci/SdMmcPciHcDxe/SdMmcPciHcDxe.inf` and `MdeModulePkg/Bus/Sd/SdDxe/SdDxe.inf` directly into the release bundle alongside `SdMmcConfigOverrideDxe.efi`._

---

## 10. Deployment & Boot Loading (No Flags Required)

End users copy the `.efi` driver(s) (and optionally `SdMmcConfig.ini`) into a single directory on any BIOS-readable ESP (internal drive or boot helper USB), e.g., `\EFI\Drivers\`:

- **Standard PCIe SDHCI onboard reader:**
  1. `SdMmcConfigOverrideDxe.efi` _(optional — only needed if quirks are required; harmless with no `.ini`)_
  2. `SdMmcPciHcDxe.efi` _(unmodified EDK2)_
  3. `SdDxe.efi` _(unmodified EDK2)_
  4. `SdMmcConfig.ini` _(optional — auto-detected in the same directory)_
- **Proprietary PCIe reader (with third-party driver):**
  1. `<Vendor>SdHcDxe.efi` _(third-party `EFI_SD_MMC_PASS_THRU_PROTOCOL` driver)_
  2. `SdDxe.efi` _(unmodified EDK2)_
- **PI 1.8 SPI-wired embedded SD slot:**
  1. `SdSpiBlockDxe.efi`
  2. `SdMmcConfig.ini` _(optional)_

**Loading mechanisms (zero CLI flags):**

- **UEFI Boot Manager (`Driver####` / `DriverOrder`):** Register via `bcfg driver add` once; firmware loads them automatically before `BootOrder`.
- **Bootloader driver directory:** Drop into rEFInd (`drivers_x64/`) or OpenCore (`UEFI -> Drivers`) — works even on OEM BIOSes that ignore `DriverOrder`.
- **EFI Shell (`startup.nsh`):**
  ```sh
  load \EFI\Drivers\SdMmcConfigOverrideDxe.efi
  load \EFI\Drivers\SdMmcPciHcDxe.efi
  load \EFI\Drivers\SdDxe.efi
  connect -r
  map -r
  ```

---

## 11. Testing & Validation Strategy

- **Unit Tests (Host / EDK2 UnitTestFramework):**
  - `ConfigParser`: missing file fallback, section matching precedence, hex mask parsing, malformed line resilience, register-op bounds enforcement.
  - `SdSpiCrcLib`: CRC7 & CRC16 known-answer test vectors.
  - `CsdParser`: CSD v1.0 (SDSC), CSD v2.0 (SDHC/SDXC), write-protect bits, overflow checks.
- **Integration Tests (QEMU / OVMF + Real Hardware):**
  - OVMF with QEMU `-device sdhci-pci -device sd-card`: verify zero-flag boot of FAT32 ESP with `SdMmcConfigOverrideDxe.efi` (both with and without `SdMmcConfig.ini`), `SdMmcPciHcDxe.efi`, and `SdDxe.efi`.
  - Verify `EFI_BLOCK_IO2_PROTOCOL` token signaling and out-of-bounds LBA rejection.
  - SPI-mode verification on PI 1.8 SPI test harness or SBC hardware (74-clock CS-high init, 400 kHz → 25 MHz switch, single/multi-block R/W, FAT mount).

---

## 12. Migration & Pending Work

1. Remove legacy `Shims/`, `SdSpiShim.c`, `SdSpiShim.h`, and shim hooks from `SdSpiBlockDxe.c` / `SdSpiBlockDxe.h`.
2. Implement `ConfigOverride/` (`SdMmcConfigOverrideDxe` + `ConfigParser`) producing `EDKII_SD_MMC_OVERRIDE_PROTOCOL`.
3. Update `SdSpiBlockDxe.dsc` to build `SdMmcConfigOverrideDxe`, EDK2 `SdMmcPciHcDxe`, EDK2 `SdDxe`, and the cleaned-up `SdSpiBlockDxe`.
4. Fix existing bugs in the SPI-mode driver (`SdSpiHw.c` real PI 1.8 calls, `SdSpiDevice.c` init order / `Ocr[0] & BIT6` / `GetTimeInNanoSecond`, `SdSpiBlockIo.c` `BlockIo2` token signaling & LBA range bounds, `SdSpiBlockDxe.c` unload function & real GUIDs, `SdSpiBlockDxe.inf` synchronization).
5. Add QEMU/OVMF automated SDHCI boot validation script.
6. _(Optional / Post-Core Reference Example)_ Implement a completely standalone, decoupled example driver under `Examples/RtsxPciPassThruDxe/` demonstrating **Extension API 2 (`EFI_SD_MMC_PASS_THRU_PROTOCOL`)** for the RealTek RTS5264 PCIe reader (referencing `projects/rts5264`). This lives strictly outside the core build and validates that third-party proprietary controllers plug cleanly into unmodified EDK2 `SdDxe.efi` without touching core code.

---

## 13. References

- UEFI Specification 2.8+ (Block I/O, Block I/O 2, Device Path, PCI I/O, SD/MMC Pass Thru Protocol, Loaded Image, Simple File System)
- UEFI Platform Initialization (PI) Specification 1.8 (SPI Configuration, SPI Host Controller, SPI I/O Protocols)
- EDK2 `MdeModulePkg`: `SdMmcOverride.h`, `SdMmcPciHcDxe`, `SdDxe`, `SpiBusDxe`
- SD Physical Layer Simplified Specification v7.10 & SD Host Controller Simplified Specification v4.20
- Companion Documents:
  - [SdSpiBlockDxe_ConfigAndExtensionApi_v1.0.md](SdSpiBlockDxe_ConfigAndExtensionApi_v1.0.md)
  - [SdSpiBlockDxe_Spec.json](SdSpiBlockDxe_Spec.json)
  - [SdSpiBlockDxe_Roadmap_v3.0.0.pbext](SdSpiBlockDxe_Roadmap_v3.0.0.pbext)
  - [SdSpiBlockDxe_ValidationMatrix_v3.0.0.pbext](SdSpiBlockDxe_ValidationMatrix_v3.0.0.pbext)
