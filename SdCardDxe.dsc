[Defines]
  PLATFORM_NAME                  = SdCardPlatform
  PLATFORM_GUID                  = 9A8B7C6D-5E4F-3A2B-1C0D-FFEEDDCCBBAA
  PLATFORM_VERSION               = 1.0
  DSC_SPECIFICATION              = 0x00010005
  OUTPUT_DIRECTORY               = Build/SdCardEfiDrv
  SUPPORTED_ARCHITECTURES        = IA32|X64
  BUILD_TARGETS                  = DEBUG|RELEASE
  SKUID_IDENTIFIER               = DEFAULT

  #
  # GPIO Configuration
  # To enable GPIO, set ENABLE_GPIO=TRUE and provide SOC_NAME.
  # e.g., build -D ENABLE_GPIO=TRUE -D SOC_NAME=MySoC
  #
  !ifndef ENABLE_GPIO
    DEFINE ENABLE_GPIO = FALSE
  !endif

  !if $(ENABLE_GPIO) == TRUE
    !ifndef SOC_NAME
      !error "SOC_NAME must be defined when ENABLE_GPIO is TRUE"
    !endif
    DEFINE GPIO_LIB_PATH = Silicon/Intel/$(SOC_NAME)Pkg/Library/GpioLib/GpioLib.inf
  !else
    DEFINE GPIO_LIB_PATH = ../SdCardDxe/Library/GpioLib.inf
  !endif

[LibraryClasses]
  BaseLib|MdePkg/Library/BaseLib/BaseLib.inf
  BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
  DebugLib|MdePkg/Library/UefiDebugLibConOut/UefiDebugLibConOut.inf
  DebugPrintErrorLevelLib|MdePkg/Library/BaseDebugPrintErrorLevelLib/BaseDebugPrintErrorLevelLib.inf
  DevicePathLib|MdePkg/Library/UefiDevicePathLib/UefiDevicePathLib.inf
  FileHandleLib|MdePkg/Library/UefiFileHandleLib/UefiFileHandleLib.inf
  HiiLib|MdeModulePkg/Library/UefiHiiLib/UefiHiiLib.inf
  MemoryAllocationLib|MdePkg/Library/UefiMemoryAllocationLib/UefiMemoryAllocationLib.inf
  PcdLib|MdePkg/Library/DxePcdLib/DxePcdLib.inf
  PrintLib|MdePkg/Library/BasePrintLib/BasePrintLib.inf
  RegisterFilterLib|MdePkg/Library/RegisterFilterLibNull/RegisterFilterLibNull.inf
  ShellLib|ShellPkg/Library/UefiShellLib/UefiShellLib.inf
  SortLib|MdeModulePkg/Library/UefiSortLib/UefiSortLib.inf
  StackCheckLib|MdePkg/Library/StackCheckLib/StackCheckLib.inf
  StackCheckFailureHookLib|MdePkg/Library/StackCheckFailureHookLibNull/StackCheckFailureHookLibNull.inf
  UefiBootServicesTableLib|MdePkg/Library/UefiBootServicesTableLib/UefiBootServicesTableLib.inf
  UefiHiiLib|MdeModulePkg/Library/UefiHiiLib/UefiHiiLib.inf
  UefiHiiServicesLib|MdeModulePkg/Library/UefiHiiServicesLib/UefiHiiServicesLib.inf
  UefiLib|MdePkg/Library/UefiLib/UefiLib.inf
  UefiRuntimeServicesTableLib|MdePkg/Library/UefiRuntimeServicesTableLib/UefiRuntimeServicesTableLib.inf
  UefiShellLib|ShellPkg/Library/UefiShellLib/UefiShellLib.inf
  GpioLib|$(GPIO_LIB_PATH)

[LibraryClasses.common.UEFI_DRIVER]
  BaseLib|MdePkg/Library/BaseLib/BaseLib.inf
  BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
  BasePcdLibNull|MdePkg/Library/BasePcdLibNull/BasePcdLibNull.inf
  BaseTimerLibNullTemplate|MdePkg/Library/BaseTimerLibNullTemplate/BaseTimerLibNullTemplate.inf
  ByteSwapLib|MdePkg/Library/BaseLib/BaseLib.inf
  CRC16Lib|MdePkg/Library/BaseLib/BaseLib.inf
  DebugLib|MdePkg/Library/BaseDebugLibNull/BaseDebugLibNull.inf
  DevicePathLib|MdePkg/Library/UefiDevicePathLib/UefiDevicePathLib.inf
  MemoryAllocationLib|MdePkg/Library/UefiMemoryAllocationLib/UefiMemoryAllocationLib.inf
  PcdLib|MdePkg/Library/BasePcdLibNull/BasePcdLibNull.inf
  PrintLib|MdePkg/Library/BasePrintLib/BasePrintLib.inf
  TimerLib|MdePkg/Library/BaseTimerLibNullTemplate/BaseTimerLibNullTemplate.inf
  UefiBootServicesTableLib|MdePkg/Library/UefiBootServicesTableLib/UefiBootServicesTableLib.inf
  UefiDriverEntryPoint|MdePkg/Library/UefiDriverEntryPoint/UefiDriverEntryPoint.inf
  UefiLib|MdePkg/Library/UefiLib/UefiLib.inf
  GpioLib|$(GPIO_LIB_PATH)

[Components]
  ../SdCardDxe/SdCardDxe.inf

[PcdsFixedAtBuild.common]
  # GPIO pins - only used if GPIO support is enabled
  # Default to 0 (disabled) - will be overridden when GPIO is enabled
  gEfiSdCardDxeTokenSpaceGuid.PcdSdCardDetectGpio|0x00000000
  gEfiSdCardDxeTokenSpaceGuid.PcdSdCardWriteProtectGpio|0x00000000

[PcdsDynamicDefault.common]
  # Default to FALSE - try MMC/SD mode first, fall back to SPI if needed
  gEfiSdCardDxeTokenSpaceGuid.PcdSdCardSpiOnlyMode|FALSE
  
  # GPIO support is disabled by default, enabled only when ENABLE_GPIO=TRUE
  !if $(ENABLE_GPIO) == TRUE
    gEfiSdCardDxeTokenSpaceGuid.PcdSdCardGpioSupport|TRUE
  !else
    gEfiSdCardDxeTokenSpaceGuid.PcdSdCardGpioSupport|FALSE
  !endif

# Override GPIO pin values only when GPIO support is enabled
!if $(ENABLE_GPIO) == TRUE
[PcdsFixedAtBuild.common]
  gEfiSdCardDxeTokenSpaceGuid.PcdSdCardDetectGpio|0x0001000A
  gEfiSdCardDxeTokenSpaceGuid.PcdSdCardWriteProtectGpio|0x0001000B
!endif