/** @file
  Zero-flag companion configuration SD/MMC Override DXE Driver.

  Automatically discovers an optional sibling SdMmcConfig.ini file next to this
  .efi image and exposes matching SDHCI quirks via EDKII_SD_MMC_OVERRIDE_PROTOCOL.
  When no config file is present (or when loaded from a Firmware Volume), this
  driver operates transparently with pure UEFI defaults.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <IndustryStandard/Pci.h>
#include <Protocol/DevicePath.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/PciIo.h>
#include <Protocol/SdMmcOverride.h>
#include <Protocol/SimpleFileSystem.h>
#include <Guid/FileInfo.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include "ConfigParser.h"

#define SD_MMC_CONFIG_FILENAME       L"SdMmcConfig.ini"
#define SD_MMC_CONFIG_FALLBACK_PATH  L"\\EFI\\Drivers\\SdMmcConfig.ini"

//
// SDHCI 64-bit Capability register bit definitions matching EDK2 SD_MMC_HC_SLOT_CAP.
//
#define SDHCI_CAP_ADMA2       BIT19
#define SDHCI_CAP_HIGH_SPEED  BIT21
#define SDHCI_CAP_SDMA        BIT22
#define SDHCI_CAP_SDR50       BIT32
#define SDHCI_CAP_SDR104      BIT33
#define SDHCI_CAP_DDR50       BIT34
#define SDHCI_CAP_UHS_II      BIT35

STATIC SD_MMC_CONFIG_TABLE  mConfigTable;
STATIC EFI_HANDLE           mOverrideHandle = NULL;

/**
  Extract the parent directory path from a LoadedImage FilePath device path
  and append FileName.

  @param[in]  ImageFilePath  Device path from EFI_LOADED_IMAGE_PROTOCOL->FilePath.
  @param[in]  FileName       Sibling filename to append.

  @return Newly allocated CHAR16 path string, or NULL if unavailable.
**/
STATIC
CHAR16 *
BuildSiblingConfigPath (
  IN EFI_DEVICE_PATH_PROTOCOL  *ImageFilePath,
  IN CONST CHAR16              *FileName
  )
{
  CHAR16  *PathText;
  CHAR16  *LastSlash;
  UINTN   DirLen;
  UINTN   NameLen;
  CHAR16  *Result;

  if (ImageFilePath == NULL) {
    return NULL;
  }

  PathText = ConvertDevicePathToText (ImageFilePath, TRUE, TRUE);
  if (PathText == NULL) {
    return NULL;
  }

  LastSlash = NULL;
  for (DirLen = 0; PathText[DirLen] != L'\0'; DirLen++) {
    if ((PathText[DirLen] == L'\\') || (PathText[DirLen] == L'/')) {
      LastSlash = &PathText[DirLen];
    }
  }

  NameLen = StrLen (FileName);
  if (LastSlash == NULL) {
    // Image was in root directory
    Result = AllocatePool ((1 + NameLen + 1) * sizeof (CHAR16));
    if (Result != NULL) {
      Result[0] = L'\\';
      CopyMem (&Result[1], FileName, (NameLen + 1) * sizeof (CHAR16));
    }

    FreePool (PathText);
    return Result;
  }

  DirLen = (UINTN)(LastSlash - PathText) + 1; // Include trailing separator
  Result = AllocatePool ((DirLen + NameLen + 1) * sizeof (CHAR16));
  if (Result != NULL) {
    CopyMem (Result, PathText, DirLen * sizeof (CHAR16));
    CopyMem (Result + DirLen, FileName, (NameLen + 1) * sizeof (CHAR16));
  }

  FreePool (PathText);
  return Result;
}

/**
  Read a file from Root up to SD_MMC_CONFIG_MAX_FILE_SIZE bytes.
**/
STATIC
EFI_STATUS
ReadConfigFileFromVolume (
  IN  EFI_FILE_PROTOCOL  *Root,
  IN  CONST CHAR16       *FilePath,
  OUT CHAR8              **Buffer,
  OUT UINTN              *BufferSize
  )
{
  EFI_STATUS         Status;
  EFI_FILE_PROTOCOL  *File;
  EFI_FILE_INFO      *FileInfo;
  UINTN              InfoSize;
  UINTN              ReadSize;
  CHAR8              *Data;

  *Buffer     = NULL;
  *BufferSize = 0;

  Status = Root->Open (
                   Root,
                   &File,
                   (CHAR16 *)FilePath,
                   EFI_FILE_MODE_READ,
                   0
                   );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  InfoSize = 0;
  FileInfo = NULL;
  Status   = File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, NULL);
  if (Status != EFI_BUFFER_TOO_SMALL) {
    File->Close (File);
    return EFI_DEVICE_ERROR;
  }

  FileInfo = AllocatePool (InfoSize);
  if (FileInfo == NULL) {
    File->Close (File);
    return EFI_OUT_OF_RESOURCES;
  }

  Status = File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, FileInfo);
  if (EFI_ERROR (Status)) {
    FreePool (FileInfo);
    File->Close (File);
    return Status;
  }

  if (FileInfo->FileSize > SD_MMC_CONFIG_MAX_FILE_SIZE) {
    DEBUG ((
      DEBUG_WARN,
      "SdMmcConfigOverride: %s exceeds %u byte limit, ignoring\n",
      FilePath,
      SD_MMC_CONFIG_MAX_FILE_SIZE
      ));
    FreePool (FileInfo);
    File->Close (File);
    return EFI_BAD_BUFFER_SIZE;
  }

  ReadSize = (UINTN)FileInfo->FileSize;
  FreePool (FileInfo);

  if (ReadSize == 0) {
    File->Close (File);
    return EFI_SUCCESS;
  }

  Data = AllocatePool (ReadSize);
  if (Data == NULL) {
    File->Close (File);
    return EFI_OUT_OF_RESOURCES;
  }

  Status = File->Read (File, &ReadSize, Data);
  File->Close (File);
  if (EFI_ERROR (Status)) {
    FreePool (Data);
    return Status;
  }

  *Buffer     = Data;
  *BufferSize = ReadSize;
  return EFI_SUCCESS;
}

/**
  Attempt zero-flag discovery of SdMmcConfig.ini from the image's filesystem.
  Silently returns with built-in defaults if no file or filesystem is present.
**/
STATIC
VOID
TryLoadCompanionConfig (
  IN EFI_HANDLE  ImageHandle
  )
{
  EFI_STATUS                       Status;
  EFI_LOADED_IMAGE_PROTOCOL        *LoadedImage;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *SimpleFs;
  EFI_FILE_PROTOCOL                *Root;
  CHAR16                           *SiblingPath;
  CHAR8                            *Buffer;
  UINTN                            BufferSize;

  Status = gBS->HandleProtocol (
                  ImageHandle,
                  &gEfiLoadedImageProtocolGuid,
                  (VOID **)&LoadedImage
                  );
  if (EFI_ERROR (Status) || (LoadedImage == NULL) || (LoadedImage->DeviceHandle == NULL)) {
    return;
  }

  Status = gBS->HandleProtocol (
                  LoadedImage->DeviceHandle,
                  &gEfiSimpleFileSystemProtocolGuid,
                  (VOID **)&SimpleFs
                  );
  if (EFI_ERROR (Status) || (SimpleFs == NULL)) {
    // Dispatched from Firmware Volume or non-FS handle: silently use defaults.
    DEBUG ((DEBUG_INFO, "SdMmcConfigOverride: No filesystem on image handle, using defaults\n"));
    return;
  }

  Status = SimpleFs->OpenVolume (SimpleFs, &Root);
  if (EFI_ERROR (Status) || (Root == NULL)) {
    return;
  }

  Buffer      = NULL;
  BufferSize  = 0;
  SiblingPath = BuildSiblingConfigPath (LoadedImage->FilePath, SD_MMC_CONFIG_FILENAME);

  if (SiblingPath != NULL) {
    Status = ReadConfigFileFromVolume (Root, SiblingPath, &Buffer, &BufferSize);
    if (!EFI_ERROR (Status)) {
      DEBUG ((DEBUG_INFO, "SdMmcConfigOverride: Loaded config from %s (%u bytes)\n", SiblingPath, (UINT32)BufferSize));
    }

    FreePool (SiblingPath);
  } else {
    Status = EFI_NOT_FOUND;
  }

  if (EFI_ERROR (Status)) {
    Status = ReadConfigFileFromVolume (Root, SD_MMC_CONFIG_FALLBACK_PATH, &Buffer, &BufferSize);
    if (!EFI_ERROR (Status)) {
      DEBUG ((
        DEBUG_INFO,
        "SdMmcConfigOverride: Loaded config from %s (%u bytes)\n",
        SD_MMC_CONFIG_FALLBACK_PATH,
        (UINT32)BufferSize
        ));
    }
  }

  Root->Close (Root);

  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_INFO, "SdMmcConfigOverride: No %s found, using pure UEFI defaults\n", SD_MMC_CONFIG_FILENAME));
    return;
  }

  Status = SdMmcConfigParseBuffer (Buffer, BufferSize, &mConfigTable);
  if (Buffer != NULL) {
    FreePool (Buffer);
  }

  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "SdMmcConfigOverride: Config parse failed (%r), using defaults\n", Status));
    SdMmcConfigInitTable (&mConfigTable);
    return;
  }

  if (mConfigTable.WarningCount > 0) {
    DEBUG ((
      DEBUG_WARN,
      "SdMmcConfigOverride: Parsed %u sections with %u warnings\n",
      (UINT32)mConfigTable.SectionCount,
      (UINT32)mConfigTable.WarningCount
      ));
  }
}

/**
  Resolve the effective config for ControllerHandle via its PCI I/O protocol.
**/
STATIC
BOOLEAN
ResolveConfigForHandle (
  IN  EFI_HANDLE           ControllerHandle,
  OUT EFI_PCI_IO_PROTOCOL  **PciIoOut OPTIONAL,
  OUT SD_MMC_CONFIG_ENTRY  *Effective
  )
{
  EFI_STATUS           Status;
  EFI_PCI_IO_PROTOCOL  *PciIo;
  UINT16               VendorId;
  UINT16               DeviceId;
  UINT16               SubsysVendorId;
  UINT16               SubsysDeviceId;

  if (PciIoOut != NULL) {
    *PciIoOut = NULL;
  }

  if (!mConfigTable.Loaded) {
    return FALSE;
  }

  Status = gBS->HandleProtocol (
                  ControllerHandle,
                  &gEfiPciIoProtocolGuid,
                  (VOID **)&PciIo
                  );
  if (EFI_ERROR (Status) || (PciIo == NULL)) {
    return FALSE;
  }

  if (PciIoOut != NULL) {
    *PciIoOut = PciIo;
  }

  VendorId       = 0;
  DeviceId       = 0;
  SubsysVendorId = 0;
  SubsysDeviceId = 0;

  Status = PciIo->Pci.Read (PciIo, EfiPciIoWidthUint16, PCI_VENDOR_ID_OFFSET, 1, &VendorId);
  if (EFI_ERROR (Status)) {
    return FALSE;
  }

  Status = PciIo->Pci.Read (PciIo, EfiPciIoWidthUint16, PCI_DEVICE_ID_OFFSET, 1, &DeviceId);
  if (EFI_ERROR (Status)) {
    return FALSE;
  }

  PciIo->Pci.Read (PciIo, EfiPciIoWidthUint16, PCI_SVID_OFFSET, 1, &SubsysVendorId);
  PciIo->Pci.Read (PciIo, EfiPciIoWidthUint16, PCI_SID_OFFSET, 1, &SubsysDeviceId);

  return SdMmcConfigResolvePci (
           &mConfigTable,
           VendorId,
           DeviceId,
           SubsysVendorId,
           SubsysDeviceId,
           Effective
           );
}

/**
  Execute a bounded list of declarative register ops on a PCI controller.
**/
STATIC
EFI_STATUS
ExecuteRegOpList (
  IN EFI_PCI_IO_PROTOCOL       *PciIo,
  IN CONST SD_MMC_REG_OP_LIST  *OpList
  )
{
  EFI_STATUS  Status;
  UINTN       Index;
  UINT8       Val8;
  UINT16      Val16;
  UINT32      Val32;
  UINT32      Elapsed;

  if ((OpList == NULL) || (OpList->Count == 0)) {
    return EFI_SUCCESS;
  }

  for (Index = 0; Index < OpList->Count; Index++) {
    CONST SD_MMC_REG_OP  *Op = &OpList->Ops[Index];

    switch (Op->Type) {
      case SdMmcRegOpPciWrite8:
        if (PciIo == NULL) {
          return EFI_UNSUPPORTED;
        }

        Status = PciIo->Pci.Read (PciIo, EfiPciIoWidthUint8, Op->Offset, 1, &Val8);
        if (EFI_ERROR (Status)) {
          return Status;
        }

        Val8   = (UINT8)((Val8 & ~(UINT8)Op->Arg1) | (UINT8)Op->Arg2);
        Status = PciIo->Pci.Write (PciIo, EfiPciIoWidthUint8, Op->Offset, 1, &Val8);
        if (EFI_ERROR (Status)) {
          return Status;
        }

        break;

      case SdMmcRegOpPciWrite16:
        if (PciIo == NULL) {
          return EFI_UNSUPPORTED;
        }

        Status = PciIo->Pci.Read (PciIo, EfiPciIoWidthUint16, Op->Offset, 1, &Val16);
        if (EFI_ERROR (Status)) {
          return Status;
        }

        Val16  = (UINT16)((Val16 & ~(UINT16)Op->Arg1) | (UINT16)Op->Arg2);
        Status = PciIo->Pci.Write (PciIo, EfiPciIoWidthUint16, Op->Offset, 1, &Val16);
        if (EFI_ERROR (Status)) {
          return Status;
        }

        break;

      case SdMmcRegOpPciWrite32:
        if (PciIo == NULL) {
          return EFI_UNSUPPORTED;
        }

        Status = PciIo->Pci.Read (PciIo, EfiPciIoWidthUint32, Op->Offset, 1, &Val32);
        if (EFI_ERROR (Status)) {
          return Status;
        }

        Val32  = (Val32 & ~Op->Arg1) | Op->Arg2;
        Status = PciIo->Pci.Write (PciIo, EfiPciIoWidthUint32, Op->Offset, 1, &Val32);
        if (EFI_ERROR (Status)) {
          return Status;
        }

        break;

      case SdMmcRegOpMmioWrite8:
        if (PciIo == NULL) {
          return EFI_UNSUPPORTED;
        }

        Status = PciIo->Mem.Read (PciIo, EfiPciIoWidthUint8, Op->Bar, Op->Offset, 1, &Val8);
        if (EFI_ERROR (Status)) {
          return Status;
        }

        Val8   = (UINT8)((Val8 & ~(UINT8)Op->Arg1) | (UINT8)Op->Arg2);
        Status = PciIo->Mem.Write (PciIo, EfiPciIoWidthUint8, Op->Bar, Op->Offset, 1, &Val8);
        if (EFI_ERROR (Status)) {
          return Status;
        }

        break;

      case SdMmcRegOpMmioWrite32:
        if (PciIo == NULL) {
          return EFI_UNSUPPORTED;
        }

        Status = PciIo->Mem.Read (PciIo, EfiPciIoWidthUint32, Op->Bar, Op->Offset, 1, &Val32);
        if (EFI_ERROR (Status)) {
          return Status;
        }

        Val32  = (Val32 & ~Op->Arg1) | Op->Arg2;
        Status = PciIo->Mem.Write (PciIo, EfiPciIoWidthUint32, Op->Bar, Op->Offset, 1, &Val32);
        if (EFI_ERROR (Status)) {
          return Status;
        }

        break;

      case SdMmcRegOpMmioPoll32:
        if (PciIo == NULL) {
          return EFI_UNSUPPORTED;
        }

        Elapsed = 0;
        for (;;) {
          Status = PciIo->Mem.Read (PciIo, EfiPciIoWidthUint32, Op->Bar, Op->Offset, 1, &Val32);
          if (EFI_ERROR (Status)) {
            return Status;
          }

          if ((Val32 & Op->Arg1) == Op->Arg2) {
            break;
          }

          if (Elapsed >= Op->TimeoutUs) {
            return EFI_TIMEOUT;
          }

          gBS->Stall (10);
          Elapsed += 10;
        }

        break;

      case SdMmcRegOpStallUs:
        gBS->Stall (Op->Arg1);
        break;

      default:
        break;
    }
  }

  return EFI_SUCCESS;
}

/**
  EDKII_SD_MMC_OVERRIDE_PROTOCOL.Capability implementation.
**/
EFI_STATUS
EFIAPI
SdMmcConfigCapability (
  IN      EFI_HANDLE  ControllerHandle,
  IN      UINT8       Slot,
  IN OUT  VOID        *SdMmcHcSlotCapability,
  IN OUT  UINT32      *BaseClkFreq
  )
{
  SD_MMC_CONFIG_ENTRY  Cfg;
  UINT64               CapRaw;

  if ((SdMmcHcSlotCapability == NULL) || (BaseClkFreq == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if (!ResolveConfigForHandle (ControllerHandle, NULL, &Cfg)) {
    return EFI_SUCCESS;
  }

  if (Cfg.Ignore) {
    DEBUG ((DEBUG_INFO, "SdMmcConfigOverride: Ignoring slot %u per config\n", Slot));
    return EFI_UNSUPPORTED;
  }

  CopyMem (&CapRaw, SdMmcHcSlotCapability, sizeof (UINT64));

  if ((Cfg.FieldMask & SD_MMC_CFG_HAS_CAP_CLEAR_MASK) != 0) {
    CapRaw &= ~Cfg.CapClearMask;
  }

  if ((Cfg.FieldMask & SD_MMC_CFG_HAS_CAP_SET_MASK) != 0) {
    CapRaw |= Cfg.CapSetMask;
  }

  if (Cfg.DisableAdma2) {
    CapRaw &= ~SDHCI_CAP_ADMA2;
  }

  if (Cfg.DisableHighSpeed) {
    CapRaw &= ~SDHCI_CAP_HIGH_SPEED;
  }

  if (Cfg.ForcePio) {
    CapRaw &= ~(SDHCI_CAP_ADMA2 | SDHCI_CAP_SDMA);
  }

  if (Cfg.DisableUhs) {
    CapRaw &= ~(SDHCI_CAP_SDR50 | SDHCI_CAP_SDR104 | SDHCI_CAP_DDR50 | SDHCI_CAP_UHS_II);
  }

  if (((Cfg.FieldMask & SD_MMC_CFG_HAS_BASE_CLOCK_MHZ) != 0) && (Cfg.BaseClockMHz != 0)) {
    *BaseClkFreq = Cfg.BaseClockMHz;
    if (Cfg.BaseClockMHz <= 0xFF) {
      CapRaw = (CapRaw & ~((UINT64)0xFF << 8)) | ((UINT64)Cfg.BaseClockMHz << 8);
    }
  }

  CopyMem (SdMmcHcSlotCapability, &CapRaw, sizeof (UINT64));
  return EFI_SUCCESS;
}

/**
  EDKII_SD_MMC_OVERRIDE_PROTOCOL.NotifyPhase implementation.
**/
EFI_STATUS
EFIAPI
SdMmcConfigNotifyPhase (
  IN      EFI_HANDLE               ControllerHandle,
  IN      UINT8                    Slot,
  IN      EDKII_SD_MMC_PHASE_TYPE  PhaseType,
  IN OUT  VOID                     *PhaseData
  )
{
  EFI_STATUS                         Status;
  EFI_PCI_IO_PROTOCOL                *PciIo;
  SD_MMC_CONFIG_ENTRY                Cfg;
  EDKII_SD_MMC_OPERATING_PARAMETERS  *OpParams;

  if (!ResolveConfigForHandle (ControllerHandle, &PciIo, &Cfg)) {
    return EFI_SUCCESS;
  }

  Status = EFI_SUCCESS;
  switch (PhaseType) {
    case EdkiiSdMmcGetOperatingParam:
      if (PhaseData != NULL) {
        OpParams = (EDKII_SD_MMC_OPERATING_PARAMETERS *)PhaseData;
        if (((Cfg.FieldMask & SD_MMC_CFG_HAS_MAX_CLOCK_MHZ) != 0) && (Cfg.MaxClockMHz != 0)) {
          OpParams->ClockFreq = Cfg.MaxClockMHz;
        }

        if (((Cfg.FieldMask & SD_MMC_CFG_HAS_MAX_BUS_WIDTH) != 0) && (Cfg.MaxBusWidth != 0)) {
          OpParams->BusWidth = Cfg.MaxBusWidth;
        }
      }

      break;

    case EdkiiSdMmcResetPre:
      Status = ExecuteRegOpList (PciIo, &Cfg.ResetPreOps);
      break;

    case EdkiiSdMmcResetPost:
      Status = ExecuteRegOpList (PciIo, &Cfg.ResetPostOps);
      if (!EFI_ERROR (Status) && ((Cfg.FieldMask & SD_MMC_CFG_HAS_RESET_DELAY_US) != 0) && (Cfg.ResetDelayUs > 0)) {
        gBS->Stall (Cfg.ResetDelayUs);
      }

      break;

    case EdkiiSdMmcInitHostPre:
      Status = ExecuteRegOpList (PciIo, &Cfg.InitHostPreOps);
      break;

    case EdkiiSdMmcInitHostPost:
      Status = ExecuteRegOpList (PciIo, &Cfg.InitHostPostOps);
      if (!EFI_ERROR (Status) && ((Cfg.FieldMask & SD_MMC_CFG_HAS_POWER_ON_DELAY_MS) != 0) && (Cfg.PowerOnDelayMs > 0)) {
        gBS->Stall ((UINTN)Cfg.PowerOnDelayMs * 1000);
      }

      break;

    default:
      break;
  }

  return Status;
}

STATIC EDKII_SD_MMC_OVERRIDE  mSdMmcConfigOverride = {
  EDKII_SD_MMC_OVERRIDE_PROTOCOL_VERSION,
  SdMmcConfigCapability,
  SdMmcConfigNotifyPhase
};

/**
  Driver entry point.
**/
EFI_STATUS
EFIAPI
SdMmcConfigOverrideEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;

  SdMmcConfigInitTable (&mConfigTable);
  TryLoadCompanionConfig (ImageHandle);

  Status = gBS->InstallProtocolInterface (
                  &mOverrideHandle,
                  &gEdkiiSdMmcOverrideProtocolGuid,
                  EFI_NATIVE_INTERFACE,
                  &mSdMmcConfigOverride
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "SdMmcConfigOverride: Failed to install override protocol - %r\n", Status));
    return Status;
  }

  return EFI_SUCCESS;
}

/**
  Driver unload handler.
**/
EFI_STATUS
EFIAPI
SdMmcConfigOverrideUnload (
  IN EFI_HANDLE  ImageHandle
  )
{
  if (mOverrideHandle != NULL) {
    gBS->UninstallProtocolInterface (
           mOverrideHandle,
           &gEdkiiSdMmcOverrideProtocolGuid,
           &mSdMmcConfigOverride
           );
    mOverrideHandle = NULL;
  }

  return EFI_SUCCESS;
}
