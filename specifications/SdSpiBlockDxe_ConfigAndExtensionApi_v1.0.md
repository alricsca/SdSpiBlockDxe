# SdSpiBlockDxe — Configuration File & Extension API Reference

**Version:** 1.0.0 (for Architecture v3.0.0)  
**Purpose:** Specification for the zero-flag companion configuration file (`SdMmcConfig.ini`) and the standard UEFI protocol extension APIs for third-party controller support.

---

## 1. Zero-Flag Companion Configuration (`SdMmcConfig.ini`)

### 1.1 Discovery & Fallback Semantics
When the driver initializes (`DriverEntry`), it resolves `SdMmcConfig.ini` automatically without CLI flags or UEFI variables:

1. Open `gEfiLoadedImageProtocolGuid` on `ImageHandle`.
2. Open `gEfiSimpleFileSystemProtocolGuid` on `LoadedImage->DeviceHandle`.
   * If unavailable (e.g., driver loaded from a Firmware Volume), skip config loading silently and operate with built-in defaults.
3. Extract the directory prefix from `LoadedImage->FilePath` and search in order:
   1. `<DriverDirectory>\SdMmcConfig.ini`
   2. `\EFI\Drivers\SdMmcConfig.ini`
4. If no file is found, operate with built-in defaults (`EFI_SUCCESS`, no user prompt or error).
5. If found, read up to **65,536 bytes** (64 KiB), parse into an in-memory table, and immediately close all file/root handles.
6. Invalid keys or malformed values emit a `DEBUG_WARN` log and are ignored; they must never prevent driver startup.

---

### 1.2 File Syntax & Section Precedence

* Plain ASCII/UTF-8 text (optional UTF-8 BOM tolerated), LF or CRLF line endings.
* Comments start with `#` or `;`. Blank lines are ignored.
* Keys are case-insensitive; boolean values accept `true`/`false`, `1`/`0`, `yes`/`no`.
* Hexadecimal integers use `0x` prefix; decimal integers have no prefix.

**Section matching precedence (most specific wins; unset keys inherit from `[default]`):**

1. `[pci:VVVV:DDDD:SSSS:PPPP]` — Exact PCI Vendor ID, Device ID, Subsystem Vendor ID, Subsystem Device ID (4-digit hex each).
2. `[pci:VVVV:DDDD]` — PCI Vendor ID and Device ID.
3. `[spi:XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX]` — Specific SPI peripheral driver GUID (optional SPI-mode driver).
4. `[default]` — Global defaults applied to any matched controller.

---

### 1.3 Supported Configuration Keys

| Key | Type | Scope | Default | Description |
|---|---|---|---|---|
| `Ignore` | `BOOLEAN` | All | `false` | If `true`, do not bind/manage the matched controller. |
| `BaseClockMHz` | `UINT32` | SDHCI | `0` (hw) | Override base clock frequency reported in SDHCI capabilities (`0` = use hardware register). |
| `MaxClockMHz` | `UINT32` | SDHCI / SPI | `0` (hw) | Cap operational bus clock frequency in MHz (`0` = no cap; SPI defaults to ≤ 25 MHz). |
| `MaxBusWidth` | `UINT8` | SDHCI | `0` (hw) | Cap bus width (`1`, `4`, or `8`; `0` = use hardware default). |
| `DisableUhs` | `BOOLEAN` | SDHCI | `false` | Clear SDR50 / SDR104 / DDR50 capability bits (forces legacy DS/HS 3.3V operation). |
| `DisableHighSpeed` | `BOOLEAN` | SDHCI | `false` | Clear High-Speed capability bit (forces Default Speed ≤ 25 MHz). |
| `DisableAdma2` | `BOOLEAN` | SDHCI | `false` | Clear ADMA2 capability bit. |
| `ForcePio` | `BOOLEAN` | SDHCI | `false` | Clear ADMA2 and SDMA capability bits (forces PIO transfers). |
| `CapClearMask` | `UINT64` | SDHCI | `0x0` | Bitmask of bits to clear in the 64-bit SDHCI Capabilities register. |
| `CapSetMask` | `UINT64` | SDHCI | `0x0` | Bitmask of bits to set in the 64-bit SDHCI Capabilities register (applied after `CapClearMask`). |
| `PowerOnDelayMs` | `UINT32` | All | `10` | Post-power-on stabilization delay in milliseconds (capped at 1000 ms). |
| `ResetDelayUs` | `UINT32` | All | `100` | Delay in microseconds after controller reset (capped at 100,000 µs). |
| `CsDelayUs` | `UINT32` | SPI | `5` | Delay in microseconds around chip-select transitions (capped at 1000 µs). |
| `ForceCrcCheck` | `BOOLEAN` | SPI | `true` | Enable CRC7/CRC16 verification (`CMD59`) in SPI mode. |
| `ForceCardPresent` | `BOOLEAN` | SDHCI | `false` | Treat slot as populated even if hardware card-detect pin reads absent. |
| `ResetPre` | `RegOpList` | SDHCI | *(empty)* | Register operations executed at `EdkiiSdMmcResetPre`. |
| `ResetPost` | `RegOpList` | SDHCI | *(empty)* | Register operations executed at `EdkiiSdMmcResetPost`. |
| `InitHostPre` | `RegOpList` | SDHCI | *(empty)* | Register operations executed at `EdkiiSdMmcInitHostPre`. |
| `InitHostPost` | `RegOpList` | SDHCI | *(empty)* | Register operations executed at `EdkiiSdMmcInitHostPost`. |

---

### 1.4 Bounded Declarative Register Operations (`RegOpList`)

For SDHCI controllers that require simple PCI config space or BAR0 MMIO tweaks during initialization phases, `ResetPre`, `ResetPost`, `InitHostPre`, and `InitHostPost` accept a semicolon-separated list of up to **16 operations** per phase:

* `pci_write8(offset, clear_mask, set_bits)` — Read-modify-write 8-bit PCI config register via `EFI_PCI_IO_PROTOCOL.Pci.Read/Write`.
* `pci_write16(offset, clear_mask, set_bits)` — Read-modify-write 16-bit PCI config register.
* `pci_write32(offset, clear_mask, set_bits)` — Read-modify-write 32-bit PCI config register.
* `mmio_write8(bar, offset, clear_mask, set_bits)` — Read-modify-write 8-bit MMIO register via `EFI_PCI_IO_PROTOCOL.Mem.Read/Write`.
* `mmio_write32(bar, offset, clear_mask, set_bits)` — Read-modify-write 32-bit MMIO register.
* `mmio_poll32(bar, offset, mask, expected, timeout_us)` — Poll 32-bit MMIO register until `(val & mask) == expected` (capped at `timeout_us ≤ 500000`).
* `stall_us(microseconds)` — `gBS->Stall(microseconds)` (capped at `100000` µs per op).

**Safety rules:**
* `pci_write*` offsets must stay within standard/extended PCI config bounds (`< 0x1000`) and naturally aligned.
* `bar` must be in `0..5`.
* Register ops are strictly linear and bounded (no branching or loops). Hardware requiring stateful DMA, command rings, or complex power-rail state machines **must** use the Extension APIs below.

---

### 1.5 Example `SdMmcConfig.ini`

```ini
# SdMmcConfig.ini — Place alongside SdMmcConfigOverrideDxe.efi (optional)

[default]
PowerOnDelayMs = 10

# Example: O2Micro / BayHub PCIe SDHCI reader requiring DS/HS fallback
[pci:1217:8621]
MaxClockMHz = 50
DisableUhs = true
ForceCardPresent = true
InitHostPre = pci_write8(0xD0, 0x00, 0x10); stall_us(100)

# Example: Ignore a non-working secondary SDHCI slot
[pci:8086:0f16]
Ignore = true
```

---

## 2. Third-Party Driver Extension APIs

When hardware behavior goes beyond what `SdMmcConfig.ini` can express, interested parties implement an independent, standard UEFI DXE `.efi` driver using one of the official UEFI/EDK2 protocol interfaces below—**with zero changes or recompilation required in the core drivers**.

---

### 2.1 API A: Complex SDHCI Quirks (`EDKII_SD_MMC_OVERRIDE_PROTOCOL`)

**Use when:** The onboard reader is SDHCI-based (`SdMmcPciHcDxe`), but needs custom C code for capability calculation, UHS voltage/signaling switching, clock tuning, or ACPI/platform calls.

* **Header:** `MdeModulePkg/Include/Protocol/SdMmcOverride.h`
* **GUID:** `gEdkiiSdMmcOverrideProtocolGuid` (`{ 0xeaf9e3c1, 0xc9cd, 0x46db, { 0xa5, 0xe5, 0x5a, 0x12, 0x4c, 0x83, 0x23, 0x23 } }`)
* **Version:** `EDKII_SD_MMC_OVERRIDE_PROTOCOL_VERSION` (`0x3`)

```c
typedef struct _EDKII_SD_MMC_OVERRIDE {
  UINTN                        Version;
  EDKII_SD_MMC_CAPABILITY      Capability;
  EDKII_SD_MMC_NOTIFY_PHASE    NotifyPhase;
} EDKII_SD_MMC_OVERRIDE;
```

**Implementation Checklist:**
1. Create a standard `UEFI_DRIVER` module that installs `gEdkiiSdMmcOverrideProtocolGuid` in `DriverEntry`.
2. In `Capability()`, inspect the controller's `EFI_PCI_IO_PROTOCOL` (or `EFI_DEVICE_PATH_PROTOCOL`) on `ControllerHandle`; return `EFI_SUCCESS` after updating `SdMmcHcSlotCapability` / `BaseClkFreq`, or `EFI_SUCCESS` untouched for unrelated controllers.
3. In `NotifyPhase()`, handle any subset of:
   * `EdkiiSdMmcResetPre` / `EdkiiSdMmcResetPost`
   * `EdkiiSdMmcInitHostPre` / `EdkiiSdMmcInitHostPost`
   * `EdkiiSdMmcUhsSignaling`
   * `EdkiiSdMmcSwitchClockFreqPost`
   * `EdkiiSdMmcGetOperatingParam`
4. Load your `.efi` driver before `SdMmcPciHcDxe.efi` (or reconnect via `connect -r`).

---

### 2.2 API B: Proprietary / Non-SDHCI Host Controllers (`EFI_SD_MMC_PASS_THRU_PROTOCOL`)

**Use when:** The onboard SD reader does **not** follow the SDHCI register specification (e.g., **RealTek RTS5209 / RTS5229 / RTS5264** PCIe readers, Alcor PCIe bridges, TI/JMicron bridges, or custom MMIO controllers).

* **Header:** `MdePkg/Include/Protocol/SdMmcPassThru.h` (UEFI 2.6+ Standard)
* **GUID:** `gEfiSdMmcPassThruProtocolGuid` (`{ 0x716ef0d9, 0xff83, 0x4f69, { 0x81, 0xe9, 0x51, 0x8b, 0xd3, 0x9a, 0x8e, 0x70 } }`)

```c
struct _EFI_SD_MMC_PASS_THRU_PROTOCOL {
  UINT32                                    IoAlign;
  EFI_SD_MMC_PASS_THRU_PASSTHRU             PassThru;
  EFI_SD_MMC_PASS_THRU_GET_NEXT_SLOT        GetNextSlot;
  EFI_SD_MMC_PASS_THRU_BUILD_DEVICE_PATH    BuildDevicePath;
  EFI_SD_MMC_PASS_THRU_GET_SLOT_NUMBER      GetSlotNumber;
  EFI_SD_MMC_PASS_THRU_RESET_DEVICE         ResetDevice;
};
```

**Implementation Checklist:**
1. Implement a standard `UEFI_DRIVER` using `EFI_DRIVER_BINDING_PROTOCOL`.
2. In `Supported()`, open `gEfiPciIoProtocolGuid` with `EFI_OPEN_PROTOCOL_BY_DRIVER`, verify PCI Vendor/Device IDs, and close the protocol.
3. In `Start()`:
   * Initialize the controller hardware (power rails, clock, DMA/command buffers) using `EFI_PCI_IO_PROTOCOL`.
   * Install `gEfiSdMmcPassThruProtocolGuid` on `ControllerHandle`.
4. Implement the 5 PassThru methods:
   * `GetNextSlot`: Enumerate slot indices (`0xFF` → first slot `0`, then `EFI_NOT_FOUND`).
   * `BuildDevicePath`: Allocate and return an `SD_DEVICE_PATH` node (`MESSAGING_DEVICE_PATH`, `MSG_SD_DP`) for populated slots (`EFI_NOT_FOUND` if empty).
   * `GetSlotNumber`: Extract slot number from an `SD_DEVICE_PATH` node.
   * `PassThru`: Translate `EFI_SD_MMC_PASS_THRU_COMMAND_PACKET` (`SdMmcCmdBlk`, `InDataBuffer`/`OutDataBuffer`, `Timeout`) into hardware commands and populate `SdMmcStatusBlk` (`Resp0`–`Resp3`) and `TransactionStatus`.
   * `ResetDevice`: Power-cycle / reset the card in `Slot`.
5. In `Stop()`, uninstall `gEfiSdMmcPassThruProtocolGuid`, power down the controller, and close `gEfiPciIoProtocolGuid`.
6. **Automatic Integration:** Load `<Vendor>SdHcDxe.efi` + EDK2 `SdDxe.efi`. `SdDxe` automatically binds to `gEfiSdMmcPassThruProtocolGuid`, runs full SD card initialization, installs `EFI_BLOCK_IO_PROTOCOL` / `EFI_BLOCK_IO2_PROTOCOL`, and UEFI's `PartitionDxe` + `FatDxe` mount the FAT32 EFI System Partition for booting.

---

### 2.3 API C: Platform SPI Exposure for Embedded SD Slots (UEFI PI 1.8)

**Use when:** An embedded board or SBC wires an SD socket directly to an SPI bus and wants to use `SdSpiBlockDxe.efi`.

* **Headers:** `MdePkg/Include/Protocol/SpiHc.h`, `MdePkg/Include/Protocol/SpiConfiguration.h`, `MdePkg/Include/Protocol/SpiIo.h`
* **Board Integration Checklist:**
  1. Platform SPI Host Controller driver installs `gEfiSpiHcProtocolGuid` alongside `gEfiDevicePathProtocolGuid` on the SPI controller handle.
  2. Platform Board Configuration driver installs `gEfiSpiConfigurationProtocolGuid` listing an `EFI_SPI_PERIPHERAL` entry for the SD slot with:
     * `SpiPeripheralDriverGuid = &gSdSpiBlockPeripheralDriverGuid`
     * `SpiPart->MaxClockHz <= 25000000` (25 MHz)
     * `SpiPart->ChipSelectPolarity = FALSE` (active-low CS)
     * `ClockPolarity = FALSE`, `ClockPhase = FALSE` (SPI Mode 0)
  3. Load `SdSpiBlockDxe.efi`. It automatically locates the matching SPI peripheral, executes SD-over-SPI initialization (including ≥ 74 dummy clocks with CS high), and installs `EFI_BLOCK_IO_PROTOCOL` / `EFI_BLOCK_IO2_PROTOCOL` / `EFI_DEVICE_PATH_PROTOCOL`.
