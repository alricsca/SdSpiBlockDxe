/** @file
  Pure UEFI PI 1.8 SPI-Mode SD/MMC Block DXE Driver (v3.0.0 — Zero Shims).

  Binds to EFI_SPI_HC_PROTOCOL handles whose matching EFI_SPI_BUS in
  EFI_SPI_CONFIGURATION_PROTOCOL declares an EFI_SPI_PERIPHERAL with
  SpiPeripheralDriverGuid == gSdSpiBlockPeripheralDriverGuid.

  Supports optional zero-flag tuning via a sibling SdMmcConfig.ini file.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "SdSpiBlockDxe.h"
#include "SdSpiBlockIo.h"
#include "SdSpiDevice.h"
#include <Guid/FileInfo.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcdLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>

#define SD_SPI_CONFIG_FILENAME       L"SdMmcConfig.ini"
#define SD_SPI_CONFIG_FALLBACK_PATH  L"\\EFI\\Drivers\\SdMmcConfig.ini"

STATIC SD_MMC_CONFIG_TABLE  mSpiConfigTable;

STATIC
BOOLEAN
DevicePathsMatch (
  IN CONST EFI_DEVICE_PATH_PROTOCOL  *Path1,
  IN CONST EFI_DEVICE_PATH_PROTOCOL  *Path2
  )
{
  UINTN  Size1;
  UINTN  Size2;

  if ((Path1 == NULL) || (Path2 == NULL)) {
    return FALSE;
  }

  Size1 = GetDevicePathSize (Path1);
  Size2 = GetDevicePathSize (Path2);
  if (Size1 != Size2) {
    return FALSE;
  }

  return (CompareMem (Path1, Path2, Size1) == 0);
}

/**
  Locate the first matching SD-over-SPI peripheral declared for ControllerDevicePath
  in EFI_SPI_CONFIGURATION_PROTOCOL.
**/
STATIC
EFI_STATUS
FindMatchingSpiPeripheral (
  IN  CONST EFI_DEVICE_PATH_PROTOCOL  *ControllerDevicePath,
  OUT CONST EFI_SPI_PERIPHERAL        **PeripheralOut,
  OUT UINT8                           *PeripheralIndexOut OPTIONAL
  )
{
  EFI_STATUS                      Status;
  EFI_SPI_CONFIGURATION_PROTOCOL  *SpiConfig;
  UINT32                          BusIndex;
  CONST EFI_SPI_BUS               *Bus;
  CONST EFI_SPI_PERIPHERAL        *Peripheral;
  UINT8                           Idx;

  Status = gBS->LocateProtocol (
                  &gEfiSpiConfigurationProtocolGuid,
                  NULL,
                  (VOID **)&SpiConfig
                  );
  if (EFI_ERROR (Status) || (SpiConfig == NULL) || (SpiConfig->Buslist == NULL)) {
    return EFI_UNSUPPORTED;
  }

  for (BusIndex = 0; BusIndex < SpiConfig->BusCount; BusIndex++) {
    Bus = SpiConfig->Buslist[BusIndex];
    if ((Bus == NULL) || !DevicePathsMatch (ControllerDevicePath, Bus->ControllerPath)) {
      continue;
    }

    Idx = 0;
    for (Peripheral = Bus->Peripherallist; Peripheral != NULL; Peripheral = Peripheral->NextSpiPeripheral) {
      if ((Peripheral->SpiPeripheralDriverGuid != NULL) &&
          CompareGuid (Peripheral->SpiPeripheralDriverGuid, &gSdSpiBlockPeripheralDriverGuid))
      {
        *PeripheralOut = Peripheral;
        if (PeripheralIndexOut != NULL) {
          *PeripheralIndexOut = Idx;
        }

        return EFI_SUCCESS;
      }

      Idx++;
    }
  }

  return EFI_UNSUPPORTED;
}

/**
  Optionally load sibling SdMmcConfig.ini for SPI tuning (zero-flag silent fallback).
**/
STATIC
VOID
TryLoadSpiCompanionConfig (
  IN EFI_HANDLE  ImageHandle
  )
{
  EFI_STATUS                       Status;
  EFI_LOADED_IMAGE_PROTOCOL        *LoadedImage;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *SimpleFs;
  EFI_FILE_PROTOCOL                *Root;
  EFI_FILE_PROTOCOL                *File;
  EFI_FILE_INFO                    *FileInfo;
  UINTN                            InfoSize;
  UINTN                            ReadSize;
  CHAR8                            *Buffer;
  CHAR16                           *PathText;
  CHAR16                           *LastSlash;
  CHAR16                           *SiblingPath;
  UINTN                            DirLen;
  UINTN                            NameLen;

  Status = gBS->HandleProtocol (ImageHandle, &gEfiLoadedImageProtocolGuid, (VOID **)&LoadedImage);
  if (EFI_ERROR (Status) || (LoadedImage == NULL) || (LoadedImage->DeviceHandle == NULL)) {
    return;
  }

  Status = gBS->HandleProtocol (LoadedImage->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, (VOID **)&SimpleFs);
  if (EFI_ERROR (Status) || (SimpleFs == NULL)) {
    return;
  }

  Status = SimpleFs->OpenVolume (SimpleFs, &Root);
  if (EFI_ERROR (Status) || (Root == NULL)) {
    return;
  }

  File        = NULL;
  SiblingPath = NULL;
  if (LoadedImage->FilePath != NULL) {
    PathText = ConvertDevicePathToText (LoadedImage->FilePath, TRUE, TRUE);
    if (PathText != NULL) {
      LastSlash = NULL;
      for (DirLen = 0; PathText[DirLen] != L'\0'; DirLen++) {
        if ((PathText[DirLen] == L'\\') || (PathText[DirLen] == L'/')) {
          LastSlash = &PathText[DirLen];
        }
      }

      NameLen = StrLen (SD_SPI_CONFIG_FILENAME);
      if (LastSlash != NULL) {
        DirLen      = (UINTN)(LastSlash - PathText) + 1;
        SiblingPath = AllocatePool ((DirLen + NameLen + 1) * sizeof (CHAR16));
        if (SiblingPath != NULL) {
          CopyMem (SiblingPath, PathText, DirLen * sizeof (CHAR16));
          CopyMem (SiblingPath + DirLen, SD_SPI_CONFIG_FILENAME, (NameLen + 1) * sizeof (CHAR16));
        }
      }

      FreePool (PathText);
    }
  }

  if (SiblingPath != NULL) {
    Status = Root->Open (Root, &File, SiblingPath, EFI_FILE_MODE_READ, 0);
    FreePool (SiblingPath);
  } else {
    Status = EFI_NOT_FOUND;
  }

  if (EFI_ERROR (Status)) {
    Status = Root->Open (Root, &File, (CHAR16 *)SD_SPI_CONFIG_FALLBACK_PATH, EFI_FILE_MODE_READ, 0);
  }

  Root->Close (Root);
  if (EFI_ERROR (Status) || (File == NULL)) {
    return;
  }

  InfoSize = 0;
  Status   = File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, NULL);
  if (Status != EFI_BUFFER_TOO_SMALL) {
    File->Close (File);
    return;
  }

  FileInfo = AllocatePool (InfoSize);
  if (FileInfo == NULL) {
    File->Close (File);
    return;
  }

  Status = File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, FileInfo);
  if (EFI_ERROR (Status) || (FileInfo->FileSize == 0) || (FileInfo->FileSize > SD_MMC_CONFIG_MAX_FILE_SIZE)) {
    FreePool (FileInfo);
    File->Close (File);
    return;
  }

  ReadSize = (UINTN)FileInfo->FileSize;
  FreePool (FileInfo);

  Buffer = AllocatePool (ReadSize);
  if (Buffer == NULL) {
    File->Close (File);
    return;
  }

  Status = File->Read (File, &ReadSize, Buffer);
  File->Close (File);
  if (!EFI_ERROR (Status)) {
    SdMmcConfigParseBuffer (Buffer, ReadSize, &mSpiConfigTable);
  }

  FreePool (Buffer);
}

EFI_STATUS
EFIAPI
SpiBlockGetDriverName (
  IN  EFI_COMPONENT_NAME2_PROTOCOL  *This,
  IN  CHAR8                         *Language,
  OUT CHAR16                        **DriverName
  )
{
  if (DriverName == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  *DriverName = L"Pure UEFI PI 1.8 SD SPI Block Driver";
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
SpiBlockGetControllerName (
  IN  EFI_COMPONENT_NAME2_PROTOCOL  *This,
  IN  EFI_HANDLE                    ControllerHandle,
  IN  EFI_HANDLE                    ChildHandle        OPTIONAL,
  IN  CHAR8                         *Language,
  OUT CHAR16                        **ControllerName
  )
{
  if (ControllerName == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  *ControllerName = L"SPI SD/MMC Card";
  return EFI_SUCCESS;
}

GLOBAL_REMOVE_IF_UNREFERENCED EFI_COMPONENT_NAME2_PROTOCOL  gSpiBlockComponentName2 = {
  SpiBlockGetDriverName,
  SpiBlockGetControllerName,
  "en"
};

EFI_STATUS
EFIAPI
SpiBlockDriverBindingSupported (
  IN EFI_DRIVER_BINDING_PROTOCOL  *This,
  IN EFI_HANDLE                   ControllerHandle,
  IN EFI_DEVICE_PATH_PROTOCOL     *RemainingDevicePath OPTIONAL
  )
{
  EFI_STATUS                Status;
  EFI_SPI_HC_PROTOCOL       *SpiHc;
  EFI_DEVICE_PATH_PROTOCOL  *DevicePath;
  CONST EFI_SPI_PERIPHERAL  *Peripheral;
  SD_MMC_CONFIG_ENTRY       Cfg;

  if (mSpiConfigTable.Loaded &&
      SdMmcConfigResolveSpi (&mSpiConfigTable, &gSdSpiBlockPeripheralDriverGuid, &Cfg) &&
      Cfg.Ignore)
  {
    return EFI_UNSUPPORTED;
  }

  Status = gBS->OpenProtocol (
                  ControllerHandle,
                  &gEfiDevicePathProtocolGuid,
                  (VOID **)&DevicePath,
                  This->DriverBindingHandle,
                  ControllerHandle,
                  EFI_OPEN_PROTOCOL_GET_PROTOCOL
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = FindMatchingSpiPeripheral (DevicePath, &Peripheral, NULL);
  if (EFI_ERROR (Status)) {
    return EFI_UNSUPPORTED;
  }

  Status = gBS->OpenProtocol (
                  ControllerHandle,
                  &gEfiSpiHcProtocolGuid,
                  (VOID **)&SpiHc,
                  This->DriverBindingHandle,
                  ControllerHandle,
                  EFI_OPEN_PROTOCOL_BY_DRIVER
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  gBS->CloseProtocol (
         ControllerHandle,
         &gEfiSpiHcProtocolGuid,
         This->DriverBindingHandle,
         ControllerHandle
         );

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
SpiBlockDriverBindingStart (
  IN EFI_DRIVER_BINDING_PROTOCOL  *This,
  IN EFI_HANDLE                   ControllerHandle,
  IN EFI_DEVICE_PATH_PROTOCOL     *RemainingDevicePath OPTIONAL
  )
{
  EFI_STATUS                Status;
  SPI_BLOCK_PRIVATE_DATA    *Private;
  EFI_DEVICE_PATH_PROTOCOL  *ParentDevicePath;
  SD_MMC_CONFIG_ENTRY       Cfg;

  Status = gBS->OpenProtocol (
                  ControllerHandle,
                  &gEfiDevicePathProtocolGuid,
                  (VOID **)&ParentDevicePath,
                  This->DriverBindingHandle,
                  ControllerHandle,
                  EFI_OPEN_PROTOCOL_GET_PROTOCOL
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Private = AllocateZeroPool (sizeof (SPI_BLOCK_PRIVATE_DATA));
  if (Private == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Private->Signature        = SPI_BLOCK_PRIVATE_DATA_SIGNATURE;
  Private->DriverBinding    = This;
  Private->ControllerHandle = ControllerHandle;
  Private->MaxClockHz       = FixedPcdGet32 (PcdSpiMaxClockFrequencyHz);
  Private->PowerOnDelayMs   = FixedPcdGet32 (PcdSdCardPowerOnDelayMs);
  Private->CsDelayUs        = 5;
  Private->ForceCrcCheck    = FixedPcdGetBool (PcdForceSpiCrcCheck);

  if (mSpiConfigTable.Loaded &&
      SdMmcConfigResolveSpi (&mSpiConfigTable, &gSdSpiBlockPeripheralDriverGuid, &Cfg))
  {
    if (((Cfg.FieldMask & SD_MMC_CFG_HAS_MAX_CLOCK_MHZ) != 0) && (Cfg.MaxClockMHz > 0)) {
      Private->MaxClockHz = Cfg.MaxClockMHz * 1000000U;
    }

    if ((Cfg.FieldMask & SD_MMC_CFG_HAS_POWER_ON_DELAY_MS) != 0) {
      Private->PowerOnDelayMs = Cfg.PowerOnDelayMs;
    }

    if ((Cfg.FieldMask & SD_MMC_CFG_HAS_CS_DELAY_US) != 0) {
      Private->CsDelayUs = Cfg.CsDelayUs;
    }

    if ((Cfg.FieldMask & SD_MMC_CFG_HAS_FORCE_CRC_CHECK) != 0) {
      Private->ForceCrcCheck = Cfg.ForceCrcCheck;
    }
  }

  Status = FindMatchingSpiPeripheral (ParentDevicePath, &Private->SpiPeripheral, &Private->PeripheralIndex);
  if (EFI_ERROR (Status)) {
    goto ErrorExit;
  }

  Status = gBS->OpenProtocol (
                  ControllerHandle,
                  &gEfiSpiHcProtocolGuid,
                  (VOID **)&Private->SpiHc,
                  This->DriverBindingHandle,
                  ControllerHandle,
                  EFI_OPEN_PROTOCOL_BY_DRIVER
                  );
  if (EFI_ERROR (Status)) {
    goto ErrorExit;
  }

  Private->BlockMedia.MediaId          = 1;
  Private->BlockMedia.RemovableMedia   = TRUE;
  Private->BlockMedia.LogicalPartition = FALSE;
  Private->BlockMedia.WriteCaching     = FALSE;
  Private->BlockMedia.IoAlign          = 1;

  Status = SpiBlockInitialize (Private);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_INFO, "SdSpiBlockDxe: Card initialization failed - %r\n", Status));
    goto ErrorExit;
  }

  Private->BlockIo.Revision    = EFI_BLOCK_IO_PROTOCOL_REVISION2;
  Private->BlockIo.Media       = &Private->BlockMedia;
  Private->BlockIo.Reset       = SpiBlockIoReset;
  Private->BlockIo.ReadBlocks  = SpiBlockIoReadBlocks;
  Private->BlockIo.WriteBlocks = SpiBlockIoWriteBlocks;
  Private->BlockIo.FlushBlocks = SpiBlockIoFlushBlocks;

  Private->BlockIo2.Media         = &Private->BlockMedia;
  Private->BlockIo2.Reset         = SpiBlockIo2Reset;
  Private->BlockIo2.ReadBlocksEx  = SpiBlockIo2ReadBlocksEx;
  Private->BlockIo2.WriteBlocksEx = SpiBlockIo2WriteBlocksEx;
  Private->BlockIo2.FlushBlocksEx = SpiBlockIo2FlushBlocksEx;

  Private->DevicePath = CreateSpiSdDevicePath (ParentDevicePath, Private->PeripheralIndex);
  if (Private->DevicePath == NULL) {
    Status = EFI_OUT_OF_RESOURCES;
    goto ErrorExit;
  }

  Status = gBS->InstallMultipleProtocolInterfaces (
                  &Private->Handle,
                  &gEfiBlockIoProtocolGuid,
                  &Private->BlockIo,
                  &gEfiBlockIo2ProtocolGuid,
                  &Private->BlockIo2,
                  &gEfiDevicePathProtocolGuid,
                  Private->DevicePath,
                  NULL
                  );
  if (EFI_ERROR (Status)) {
    goto ErrorExit;
  }

  Status = gBS->OpenProtocol (
                  ControllerHandle,
                  &gEfiSpiHcProtocolGuid,
                  (VOID **)&Private->SpiHc,
                  This->DriverBindingHandle,
                  Private->Handle,
                  EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER
                  );
  if (EFI_ERROR (Status)) {
    gBS->UninstallMultipleProtocolInterfaces (
           Private->Handle,
           &gEfiBlockIoProtocolGuid,
           &Private->BlockIo,
           &gEfiBlockIo2ProtocolGuid,
           &Private->BlockIo2,
           &gEfiDevicePathProtocolGuid,
           Private->DevicePath,
           NULL
           );
    goto ErrorExit;
  }

  return EFI_SUCCESS;

ErrorExit:
  if (Private != NULL) {
    if (Private->SpiHc != NULL) {
      gBS->CloseProtocol (
             ControllerHandle,
             &gEfiSpiHcProtocolGuid,
             This->DriverBindingHandle,
             ControllerHandle
             );
    }

    if (Private->DevicePath != NULL) {
      FreePool (Private->DevicePath);
    }

    FreePool (Private);
  }

  return Status;
}

EFI_STATUS
EFIAPI
SpiBlockDriverBindingStop (
  IN EFI_DRIVER_BINDING_PROTOCOL  *This,
  IN EFI_HANDLE                   ControllerHandle,
  IN UINTN                        NumberOfChildren,
  IN EFI_HANDLE                   *ChildHandleBuffer OPTIONAL
  )
{
  EFI_STATUS              Status;
  UINTN                   Index;
  EFI_BLOCK_IO_PROTOCOL   *BlockIo;
  SPI_BLOCK_PRIVATE_DATA  *Private;

  if (NumberOfChildren == 0) {
    return gBS->CloseProtocol (
                  ControllerHandle,
                  &gEfiSpiHcProtocolGuid,
                  This->DriverBindingHandle,
                  ControllerHandle
                  );
  }

  if (ChildHandleBuffer == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  for (Index = 0; Index < NumberOfChildren; Index++) {
    Status = gBS->OpenProtocol (
                    ChildHandleBuffer[Index],
                    &gEfiBlockIoProtocolGuid,
                    (VOID **)&BlockIo,
                    This->DriverBindingHandle,
                    ControllerHandle,
                    EFI_OPEN_PROTOCOL_GET_PROTOCOL
                    );
    if (EFI_ERROR (Status)) {
      return Status;
    }

    Private = SPI_BLOCK_PRIVATE_DATA_FROM_BLOCK_IO (BlockIo);

    gBS->CloseProtocol (
           ControllerHandle,
           &gEfiSpiHcProtocolGuid,
           This->DriverBindingHandle,
           ChildHandleBuffer[Index]
           );

    Status = gBS->UninstallMultipleProtocolInterfaces (
                    ChildHandleBuffer[Index],
                    &gEfiBlockIoProtocolGuid,
                    &Private->BlockIo,
                    &gEfiBlockIo2ProtocolGuid,
                    &Private->BlockIo2,
                    &gEfiDevicePathProtocolGuid,
                    Private->DevicePath,
                    NULL
                    );
    if (EFI_ERROR (Status)) {
      return Status;
    }

    if (Private->DevicePath != NULL) {
      FreePool (Private->DevicePath);
    }

    FreePool (Private);
  }

  return EFI_SUCCESS;
}

EFI_DRIVER_BINDING_PROTOCOL  gSpiBlockDriverBinding = {
  SpiBlockDriverBindingSupported,
  SpiBlockDriverBindingStart,
  SpiBlockDriverBindingStop,
  0x10,
  NULL,
  NULL
};

EFI_STATUS
EFIAPI
SdSpiBlockDxeEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  SdMmcConfigInitTable (&mSpiConfigTable);
  TryLoadSpiCompanionConfig (ImageHandle);

  return EfiLibInstallDriverBindingComponentName2 (
           ImageHandle,
           SystemTable,
           &gSpiBlockDriverBinding,
           ImageHandle,
           NULL,
           &gSpiBlockComponentName2
           );
}

EFI_STATUS
EFIAPI
SdSpiBlockDxeUnload (
  IN EFI_HANDLE  ImageHandle
  )
{
  return EfiLibUninstallDriverBindingComponentName2 (
           &gSpiBlockDriverBinding,
           NULL,
           &gSpiBlockComponentName2
           );
}
