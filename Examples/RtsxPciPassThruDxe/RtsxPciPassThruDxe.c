/** @file
  Standalone Reference Example: RealTek RTS5264 PCIe EFI_SD_MMC_PASS_THRU_PROTOCOL
  UEFI DXE Driver.

  Demonstrates Extension API 2 from SdSpiBlockDxe v3.0.0:
    - Consumes standard EFI_PCI_IO_PROTOCOL (Vendor 0x10EC, Device 0x5264)
    - Produces standard EFI_SD_MMC_PASS_THRU_PROTOCOL
    - Plugs directly into unmodified EDK2 SdDxe.efi -> PartitionDxe -> FatDxe -> Boot
    - Completely decoupled from core SdSpiBlockDxe / SdMmcConfigOverrideDxe drivers

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "RtsxPciPassThruDxe.h"
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>

//
// EFI_SD_MMC_PASS_THRU_PROTOCOL Implementation
//

EFI_STATUS
EFIAPI
RtsxPassThru (
  IN     EFI_SD_MMC_PASS_THRU_PROTOCOL        *This,
  IN     UINT8                                Slot,
  IN OUT EFI_SD_MMC_PASS_THRU_COMMAND_PACKET  *Packet,
  IN     EFI_EVENT                            Event    OPTIONAL
  )
{
  RTSX_PCR_DEV  *Pcr;
  EFI_STATUS    Status;

  if ((This == NULL) || (Packet == NULL) || (Packet->SdMmcCmdBlk == NULL) || (Slot != 0)) {
    return EFI_INVALID_PARAMETER;
  }

  Pcr = RTSX_PCR_DEV_FROM_PASSTHRU (This);
  if (!RtsxIsCardPresent (Pcr)) {
    Pcr->CardReady            = FALSE;
    Packet->TransactionStatus = EFI_NO_MEDIA;
    return EFI_NO_MEDIA;
  }

  Status                    = RtsxExecuteSdPacket (Pcr, Packet);
  Packet->TransactionStatus = Status;

  if (Event != NULL) {
    gBS->SignalEvent (Event);
    return EFI_SUCCESS;
  }

  return Status;
}

EFI_STATUS
EFIAPI
RtsxGetNextSlot (
  IN     EFI_SD_MMC_PASS_THRU_PROTOCOL  *This,
  IN OUT UINT8                          *Slot
  )
{
  if ((This == NULL) || (Slot == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if (*Slot == 0xFF) {
    *Slot = 0;
    return EFI_SUCCESS;
  }

  if (*Slot == 0) {
    return EFI_NOT_FOUND;
  }

  return EFI_INVALID_PARAMETER;
}

EFI_STATUS
EFIAPI
RtsxBuildDevicePath (
  IN  EFI_SD_MMC_PASS_THRU_PROTOCOL  *This,
  IN  UINT8                          Slot,
  OUT EFI_DEVICE_PATH_PROTOCOL       **DevicePath
  )
{
  RTSX_PCR_DEV    *Pcr;
  SD_DEVICE_PATH  *SdNode;

  if ((This == NULL) || (DevicePath == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if (Slot != 0) {
    return EFI_NOT_FOUND;
  }

  Pcr = RTSX_PCR_DEV_FROM_PASSTHRU (This);
  if (!Pcr->CardReady || !RtsxIsCardPresent (Pcr)) {
    return EFI_NOT_FOUND;
  }

  SdNode = AllocateZeroPool (sizeof (SD_DEVICE_PATH));
  if (SdNode == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  SdNode->Header.Type    = MESSAGING_DEVICE_PATH;
  SdNode->Header.SubType = MSG_SD_DP;
  SetDevicePathNodeLength (&SdNode->Header, sizeof (SD_DEVICE_PATH));
  SdNode->SlotNumber = Slot;

  *DevicePath = &SdNode->Header;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
RtsxGetSlotNumber (
  IN  EFI_SD_MMC_PASS_THRU_PROTOCOL  *This,
  IN  EFI_DEVICE_PATH_PROTOCOL       *DevicePath,
  OUT UINT8                          *Slot
  )
{
  SD_DEVICE_PATH  *SdNode;

  if ((This == NULL) || (DevicePath == NULL) || (Slot == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if ((DevicePath->Type != MESSAGING_DEVICE_PATH) ||
      (DevicePath->SubType != MSG_SD_DP) ||
      (DevicePathNodeLength (DevicePath) != sizeof (SD_DEVICE_PATH)))
  {
    return EFI_UNSUPPORTED;
  }

  SdNode = (SD_DEVICE_PATH *)DevicePath;
  if (SdNode->SlotNumber != 0) {
    return EFI_NOT_FOUND;
  }

  *Slot = SdNode->SlotNumber;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
RtsxResetDevice (
  IN EFI_SD_MMC_PASS_THRU_PROTOCOL  *This,
  IN UINT8                          Slot
  )
{
  RTSX_PCR_DEV  *Pcr;

  if ((This == NULL) || (Slot != 0)) {
    return EFI_INVALID_PARAMETER;
  }

  Pcr = RTSX_PCR_DEV_FROM_PASSTHRU (This);
  Rtsx5264CardPowerOff (Pcr);
  gBS->Stall (10000);
  return RtsxCardIdentifyAndInit (Pcr);
}

//
// EFI_COMPONENT_NAME2_PROTOCOL Implementation
//

EFI_STATUS
EFIAPI
RtsxGetDriverName (
  IN  EFI_COMPONENT_NAME2_PROTOCOL  *This,
  IN  CHAR8                         *Language,
  OUT CHAR16                        **DriverName
  )
{
  if (DriverName == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  *DriverName = L"RealTek RTS5264 PCIe SD PassThru Example Driver";
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
RtsxGetControllerName (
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

  *ControllerName = L"RealTek RTS5264 PCIe SD Card Reader";
  return EFI_SUCCESS;
}

GLOBAL_REMOVE_IF_UNREFERENCED EFI_COMPONENT_NAME2_PROTOCOL  gRtsxComponentName2 = {
  RtsxGetDriverName,
  RtsxGetControllerName,
  "en"
};

//
// EFI_DRIVER_BINDING_PROTOCOL Implementation
//

EFI_STATUS
EFIAPI
RtsxDriverBindingSupported (
  IN EFI_DRIVER_BINDING_PROTOCOL  *This,
  IN EFI_HANDLE                   ControllerHandle,
  IN EFI_DEVICE_PATH_PROTOCOL     *RemainingDevicePath OPTIONAL
  )
{
  EFI_STATUS           Status;
  EFI_PCI_IO_PROTOCOL  *PciIo;
  UINT16               VendorId;
  UINT16               DeviceId;
  UINT8                BaseClass;

  Status = gBS->OpenProtocol (
                  ControllerHandle,
                  &gEfiPciIoProtocolGuid,
                  (VOID **)&PciIo,
                  This->DriverBindingHandle,
                  ControllerHandle,
                  EFI_OPEN_PROTOCOL_BY_DRIVER
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  VendorId  = 0;
  DeviceId  = 0;
  BaseClass = 0;

  Status = PciIo->Pci.Read (PciIo, EfiPciIoWidthUint16, PCI_VENDOR_ID_OFFSET, 1, &VendorId);
  if (!EFI_ERROR (Status)) {
    Status = PciIo->Pci.Read (PciIo, EfiPciIoWidthUint16, PCI_DEVICE_ID_OFFSET, 1, &DeviceId);
  }

  if (!EFI_ERROR (Status)) {
    Status = PciIo->Pci.Read (PciIo, EfiPciIoWidthUint8, PCI_CLASSCODE_OFFSET + 2, 1, &BaseClass);
  }

  gBS->CloseProtocol (
         ControllerHandle,
         &gEfiPciIoProtocolGuid,
         This->DriverBindingHandle,
         ControllerHandle
         );

  if (EFI_ERROR (Status)) {
    return EFI_UNSUPPORTED;
  }

  if ((VendorId == RTSX_PCI_VENDOR_ID) &&
      (DeviceId == RTSX_PCI_DEVICE_5264) &&
      (BaseClass == RTSX_PCI_CLASS_OTHERS))
  {
    return EFI_SUCCESS;
  }

  return EFI_UNSUPPORTED;
}

EFI_STATUS
EFIAPI
RtsxDriverBindingStart (
  IN EFI_DRIVER_BINDING_PROTOCOL  *This,
  IN EFI_HANDLE                   ControllerHandle,
  IN EFI_DEVICE_PATH_PROTOCOL     *RemainingDevicePath OPTIONAL
  )
{
  EFI_STATUS           Status;
  EFI_PCI_IO_PROTOCOL  *PciIo;
  RTSX_PCR_DEV         *Pcr;
  UINT64               Supports;
  UINTN                MapBytes;

  Status = gBS->OpenProtocol (
                  ControllerHandle,
                  &gEfiPciIoProtocolGuid,
                  (VOID **)&PciIo,
                  This->DriverBindingHandle,
                  ControllerHandle,
                  EFI_OPEN_PROTOCOL_BY_DRIVER
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Pcr = AllocateZeroPool (sizeof (RTSX_PCR_DEV));
  if (Pcr == NULL) {
    Status = EFI_OUT_OF_RESOURCES;
    goto ClosePci;
  }

  Pcr->Signature        = RTSX_PCR_DEV_SIGNATURE;
  Pcr->ControllerHandle = ControllerHandle;
  Pcr->PciIo            = PciIo;
  Pcr->DeviceId         = RTSX_PCI_DEVICE_5264;
  // Per projects/rts5264/rtsx_pcr.c: RTS5264 maps PCR MMIO registers in BAR1.
  Pcr->MmioBar          = 1;

  Status = PciIo->Attributes (PciIo, EfiPciIoAttributeOperationGet, 0, &Pcr->OriginalPciAttributes);
  if (EFI_ERROR (Status)) {
    goto FreePcr;
  }

  Status = PciIo->Attributes (PciIo, EfiPciIoAttributeOperationSupported, 0, &Supports);
  if (EFI_ERROR (Status)) {
    goto FreePcr;
  }

  Supports &= (EFI_PCI_IO_ATTRIBUTE_MEMORY | EFI_PCI_IO_ATTRIBUTE_BUS_MASTER);
  Status    = PciIo->Attributes (PciIo, EfiPciIoAttributeOperationEnable, Supports, NULL);
  if (EFI_ERROR (Status)) {
    goto FreePcr;
  }

  // Allocate 4 KiB DMA-coherent common buffer (command ring + SG table) below 4 GiB
  Status = PciIo->AllocateBuffer (
                    PciIo,
                    AllocateAnyPages,
                    EfiBootServicesData,
                    EFI_SIZE_TO_PAGES (RTSX_RESV_BUF_LEN),
                    &Pcr->ResvBufHost,
                    0
                    );
  if (EFI_ERROR (Status)) {
    goto RestorePci;
  }

  ZeroMem (Pcr->ResvBufHost, RTSX_RESV_BUF_LEN);
  MapBytes = RTSX_RESV_BUF_LEN;
  Status   = PciIo->Map (
                      PciIo,
                      EfiPciIoOperationBusMasterCommonBuffer,
                      Pcr->ResvBufHost,
                      &MapBytes,
                      &Pcr->ResvBufDma,
                      &Pcr->ResvBufMapping
                      );
  if (EFI_ERROR (Status) || (MapBytes < RTSX_RESV_BUF_LEN) || (Pcr->ResvBufDma > MAX_UINT32)) {
    Status = EFI_ERROR (Status) ? Status : EFI_UNSUPPORTED;
    goto FreeBuf;
  }

  Pcr->HostCmdsPtr   = Pcr->ResvBufHost;
  Pcr->HostCmdsAddr  = Pcr->ResvBufDma;
  Pcr->HostSgTblPtr  = (UINT8 *)Pcr->ResvBufHost + RTSX_HOST_CMDS_BUF_LEN;
  Pcr->HostSgTblAddr = Pcr->ResvBufDma + RTSX_HOST_CMDS_BUF_LEN;

  Status = Rtsx5264InitChip (Pcr);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "RtsxPciPassThru: RTS5264 chip init failed - %r\n", Status));
    goto UnmapBuf;
  }

  // Attempt card identification if an SD card is currently inserted
  if (RtsxIsCardPresent (Pcr)) {
    Status = RtsxCardIdentifyAndInit (Pcr);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_WARN, "RtsxPciPassThru: Card init failed (%r); slot stays empty\n", Status));
    }
  }

  Pcr->PassThru.IoAlign         = 4;
  Pcr->PassThru.PassThru        = RtsxPassThru;
  Pcr->PassThru.GetNextSlot     = RtsxGetNextSlot;
  Pcr->PassThru.BuildDevicePath = RtsxBuildDevicePath;
  Pcr->PassThru.GetSlotNumber   = RtsxGetSlotNumber;
  Pcr->PassThru.ResetDevice     = RtsxResetDevice;

  Status = gBS->InstallProtocolInterface (
                  &ControllerHandle,
                  &gEfiSdMmcPassThruProtocolGuid,
                  EFI_NATIVE_INTERFACE,
                  &Pcr->PassThru
                  );
  if (EFI_ERROR (Status)) {
    goto PowerOff;
  }

  DEBUG ((DEBUG_INFO, "RtsxPciPassThru: Started on RTS5264 (CardReady=%d)\n", Pcr->CardReady));
  return EFI_SUCCESS;

PowerOff:
  Rtsx5264CardPowerOff (Pcr);
UnmapBuf:
  if (Pcr->ResvBufMapping != NULL) {
    PciIo->Unmap (PciIo, Pcr->ResvBufMapping);
  }

FreeBuf:
  if (Pcr->ResvBufHost != NULL) {
    PciIo->FreeBuffer (PciIo, EFI_SIZE_TO_PAGES (RTSX_RESV_BUF_LEN), Pcr->ResvBufHost);
  }

RestorePci:
  PciIo->Attributes (PciIo, EfiPciIoAttributeOperationSet, Pcr->OriginalPciAttributes, NULL);
FreePcr:
  FreePool (Pcr);
ClosePci:
  gBS->CloseProtocol (
         ControllerHandle,
         &gEfiPciIoProtocolGuid,
         This->DriverBindingHandle,
         ControllerHandle
         );
  return Status;
}

EFI_STATUS
EFIAPI
RtsxDriverBindingStop (
  IN EFI_DRIVER_BINDING_PROTOCOL  *This,
  IN EFI_HANDLE                   ControllerHandle,
  IN UINTN                        NumberOfChildren,
  IN EFI_HANDLE                   *ChildHandleBuffer OPTIONAL
  )
{
  EFI_STATUS                     Status;
  EFI_SD_MMC_PASS_THRU_PROTOCOL  *PassThru;
  RTSX_PCR_DEV                   *Pcr;

  Status = gBS->OpenProtocol (
                  ControllerHandle,
                  &gEfiSdMmcPassThruProtocolGuid,
                  (VOID **)&PassThru,
                  This->DriverBindingHandle,
                  ControllerHandle,
                  EFI_OPEN_PROTOCOL_GET_PROTOCOL
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Pcr = RTSX_PCR_DEV_FROM_PASSTHRU (PassThru);

  Status = gBS->UninstallProtocolInterface (
                  ControllerHandle,
                  &gEfiSdMmcPassThruProtocolGuid,
                  &Pcr->PassThru
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Rtsx5264CardPowerOff (Pcr);
  RtsxMmioWrite32 (Pcr, RTSX_BIER, 0);

  if (Pcr->ResvBufMapping != NULL) {
    Pcr->PciIo->Unmap (Pcr->PciIo, Pcr->ResvBufMapping);
  }

  if (Pcr->ResvBufHost != NULL) {
    Pcr->PciIo->FreeBuffer (Pcr->PciIo, EFI_SIZE_TO_PAGES (RTSX_RESV_BUF_LEN), Pcr->ResvBufHost);
  }

  Pcr->PciIo->Attributes (
                Pcr->PciIo,
                EfiPciIoAttributeOperationSet,
                Pcr->OriginalPciAttributes,
                NULL
                );

  gBS->CloseProtocol (
         ControllerHandle,
         &gEfiPciIoProtocolGuid,
         This->DriverBindingHandle,
         ControllerHandle
         );

  FreePool (Pcr);
  return EFI_SUCCESS;
}

EFI_DRIVER_BINDING_PROTOCOL  gRtsxDriverBinding = {
  RtsxDriverBindingSupported,
  RtsxDriverBindingStart,
  RtsxDriverBindingStop,
  0x10,
  NULL,
  NULL
};

EFI_STATUS
EFIAPI
RtsxPciPassThruEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  return EfiLibInstallDriverBindingComponentName2 (
           ImageHandle,
           SystemTable,
           &gRtsxDriverBinding,
           ImageHandle,
           NULL,
           &gRtsxComponentName2
           );
}

EFI_STATUS
EFIAPI
RtsxPciPassThruUnload (
  IN EFI_HANDLE  ImageHandle
  )
{
  return EfiLibUninstallDriverBindingComponentName2 (
           &gRtsxDriverBinding,
           NULL,
           &gRtsxComponentName2
           );
}
