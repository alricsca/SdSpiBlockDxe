/** @file
  Standalone Reference Example: RealTek RTS5264 PCIe EFI_SD_MMC_PASS_THRU_PROTOCOL
  UEFI DXE Driver (Extension API 2 demonstration).

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef RTSX_PCI_PASS_THRU_DXE_H_
#define RTSX_PCI_PASS_THRU_DXE_H_

#include <Uefi.h>
#include <IndustryStandard/Pci.h>
#include <Protocol/ComponentName2.h>
#include <Protocol/DevicePath.h>
#include <Protocol/DriverBinding.h>
#include <Protocol/PciIo.h>
#include <Protocol/SdMmcPassThru.h>
#include "RtsxRegs.h"
#include "RtsxHw.h"
#include "RtsxSdCmd.h"

#define RTSX_PCR_DEV_SIGNATURE  SIGNATURE_32 ('r', 't', 's', 'x')

#define RTSX_PCR_DEV_FROM_PASSTHRU(a) \
  CR (a, RTSX_PCR_DEV, PassThru, RTSX_PCR_DEV_SIGNATURE)

struct _RTSX_PCR_DEV {
  UINT32                         Signature;
  EFI_HANDLE                     ControllerHandle;
  EFI_PCI_IO_PROTOCOL            *PciIo;
  UINT64                         OriginalPciAttributes;
  UINT16                         DeviceId;
  UINT8                          MmioBar;
  UINT8                          IcVersion;

  // DMA Common Buffer (4 KiB: 1 KiB Command Ring + 3 KiB SG Table)
  VOID                           *ResvBufHost;
  EFI_PHYSICAL_ADDRESS           ResvBufDma;
  VOID                           *ResvBufMapping;
  VOID                           *HostCmdsPtr;
  EFI_PHYSICAL_ADDRESS           HostCmdsAddr;
  VOID                           *HostSgTblPtr;
  EFI_PHYSICAL_ADDRESS           HostSgTblAddr;
  UINT32                         CmdIndex;

  // Card & Clock State
  UINT32                         CurClockMHz;
  BOOLEAN                        CardReady;

  // Produced standard UEFI protocol (consumed by unmodified EDK2 SdDxe.efi)
  EFI_SD_MMC_PASS_THRU_PROTOCOL  PassThru;
};

#endif // RTSX_PCI_PASS_THRU_DXE_H_
