/** @file
  Child UEFI Device Path construction for SPI-attached SD cards.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "SdSpiBlockDxe.h"
#include <Library/BaseMemoryLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>

#pragma pack(1)
typedef struct {
  VENDOR_DEVICE_PATH  Vendor;
  UINT8               PeripheralIndex;
} SPI_SD_CARD_DEVICE_PATH_NODE;
#pragma pack()

EFI_DEVICE_PATH_PROTOCOL *
EFIAPI
CreateSpiSdDevicePath (
  IN EFI_DEVICE_PATH_PROTOCOL  *ParentDevicePath,
  IN UINT8                     PeripheralIndex
  )
{
  SPI_SD_CARD_DEVICE_PATH_NODE  Node;

  if (ParentDevicePath == NULL) {
    return NULL;
  }

  Node.Vendor.Header.Type    = HARDWARE_DEVICE_PATH;
  Node.Vendor.Header.SubType = HW_VENDOR_DP;
  SetDevicePathNodeLength (&Node.Vendor.Header, sizeof (Node));
  CopyGuid (&Node.Vendor.Guid, &gSdSpiDevicePathGuid);
  Node.PeripheralIndex = PeripheralIndex;

  return AppendDevicePathNode (ParentDevicePath, &Node.Vendor.Header);
}
