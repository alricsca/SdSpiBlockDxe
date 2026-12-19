## @file
#  SdSpiBlockDxe Platform Description File (v3.0.0 — Pure UEFI / Zero-Shim)
#
#  Builds:
#    1. SdMmcConfigOverrideDxe.efi  - Zero-flag optional SdMmcConfig.ini override driver
#    2. SdMmcPciHcDxe.efi           - Unmodified EDK2 standard PCIe SDHCI host driver
#    3. SdDxe.efi                   - Unmodified EDK2 standard SD block driver
#    4. SdSpiBlockDxe.efi           - Optional pure PI 1.8 SPI-mode SD block driver
#
#  SPDX-License-Identifier: BSD-2-Clause-Patent
##

[Defines]
  PLATFORM_NAME                  = SdSpiBlockDxe
  PLATFORM_GUID                  = 8B7AAF6A-C2D5-4B19-BF1B-6A5DB68F8B71
  PLATFORM_VERSION               = 3.0.0
  DSC_SPECIFICATION              = 0x0001001A
  OUTPUT_DIRECTORY               = Build/SdSpiBlockDxe
  SUPPORTED_ARCHITECTURES        = IA32|X64|AARCH64
  BUILD_TARGETS                  = DEBUG|RELEASE
  SKUID_IDENTIFIER               = DEFAULT

!ifndef BUILD_EXAMPLES
  DEFINE BUILD_EXAMPLES = FALSE
!endif

[LibraryClasses]
  BaseLib|MdePkg/Library/BaseLib/BaseLib.inf
  BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
  DebugLib|MdePkg/Library/UefiDebugLibConOut/UefiDebugLibConOut.inf
  DebugPrintErrorLevelLib|MdePkg/Library/BaseDebugPrintErrorLevelLib/BaseDebugPrintErrorLevelLib.inf
  DevicePathLib|MdePkg/Library/UefiDevicePathLib/UefiDevicePathLib.inf
  MemoryAllocationLib|MdePkg/Library/UefiMemoryAllocationLib/UefiMemoryAllocationLib.inf
  PcdLib|MdePkg/Library/BasePcdLibNull/BasePcdLibNull.inf
  PrintLib|MdePkg/Library/BasePrintLib/BasePrintLib.inf
  RegisterFilterLib|MdePkg/Library/RegisterFilterLibNull/RegisterFilterLibNull.inf
  StackCheckLib|MdePkg/Library/StackCheckLibNull/StackCheckLibNull.inf
  TimerLib|MdePkg/Library/BaseTimerLibNullTemplate/BaseTimerLibNullTemplate.inf
  UefiBootServicesTableLib|MdePkg/Library/UefiBootServicesTableLib/UefiBootServicesTableLib.inf
  UefiDriverEntryPoint|MdePkg/Library/UefiDriverEntryPoint/UefiDriverEntryPoint.inf
  UefiLib|MdePkg/Library/UefiLib/UefiLib.inf
  UefiRuntimeServicesTableLib|MdePkg/Library/UefiRuntimeServicesTableLib/UefiRuntimeServicesTableLib.inf
  SdSpiCrcLib|SdSpiBlockDxe/Library/SdSpiCrcLib/SdSpiCrcLib.inf

[LibraryClasses.X64, LibraryClasses.IA32]
  IoLib|MdePkg/Library/BaseIoLibIntrinsic/BaseIoLibIntrinsic.inf

[PcdsFixedAtBuild]
  gEfiMdePkgTokenSpaceGuid.PcdDebugPropertyMask|0x2F
  gEfiMdePkgTokenSpaceGuid.PcdDebugPrintErrorLevel|0x80000040
  gSdSpiBlockDxeTokenSpaceGuid.PcdForceSpiCrcCheck|TRUE
  gSdSpiBlockDxeTokenSpaceGuid.PcdSpiMaxClockFrequencyHz|25000000
  gSdSpiBlockDxeTokenSpaceGuid.PcdSdCardPowerOnDelayMs|10

[Components]
  # Pure UEFI zero-flag companion-config SDHCI override driver
  SdSpiBlockDxe/ConfigOverride/SdMmcConfigOverrideDxe.inf

  # Unmodified EDK2 standard PCIe SDHCI + SD Block drivers
  MdeModulePkg/Bus/Pci/SdMmcPciHcDxe/SdMmcPciHcDxe.inf
  MdeModulePkg/Bus/Sd/SdDxe/SdDxe.inf

  # Optional pure UEFI PI 1.8 SPI-mode SD block driver (embedded/SBC SPI-wired slots)
  SdSpiBlockDxe/SdSpiBlockDxe.inf

!if $(BUILD_EXAMPLES) == TRUE
  # Optional standalone third-party Extension API 2 reference example (decoupled from core)
  SdSpiBlockDxe/Examples/RtsxPciPassThruDxe/RtsxPciPassThruDxe.inf
!endif
