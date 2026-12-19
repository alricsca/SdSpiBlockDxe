/** @file
  RealTek RTS5264 low-level PCIe MMIO, command-ring, DMA, and clock/power helpers.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef RTSX_HW_H_
#define RTSX_HW_H_

#include <Uefi.h>
#include <Protocol/PciIo.h>
#include "RtsxRegs.h"

typedef struct _RTSX_PCR_DEV RTSX_PCR_DEV;

/**
  Pure helper: encode a 32-bit RTSX host command ring entry.
**/
UINT32
EFIAPI
RtsxEncodeRingCmd (
  IN UINT8   CmdType,
  IN UINT16  RegAddr,
  IN UINT8   Mask,
  IN UINT8   Data
  );

/**
  Pure helper: encode a 64-bit RTSX ADMA scatter-gather descriptor entry.
**/
UINT64
EFIAPI
RtsxEncodeSgDesc (
  IN UINT64   DmaAddr,
  IN UINT32   Length,
  IN BOOLEAN  IsEnd
  );

/**
  Pure helper: compute RTS5264 SSC clock divider parameters (Div, DivN, McuCnt)
  from a target clock in MHz (matching projects/rts5264/rts5264.c).
**/
EFI_STATUS
EFIAPI
Rtsx5264ComputeClockParams (
  IN  UINT32  ClockMHz,
  OUT UINT8   *DivOut,
  OUT UINT8   *DivNOut,
  OUT UINT8   *McuCntOut
  );

EFI_STATUS
EFIAPI
RtsxMmioRead32 (
  IN  RTSX_PCR_DEV  *Pcr,
  IN  UINT32        Offset,
  OUT UINT32        *Value
  );

EFI_STATUS
EFIAPI
RtsxMmioWrite32 (
  IN RTSX_PCR_DEV  *Pcr,
  IN UINT32        Offset,
  IN UINT32        Value
  );

EFI_STATUS
EFIAPI
RtsxReadReg (
  IN  RTSX_PCR_DEV  *Pcr,
  IN  UINT16        Addr,
  OUT UINT8         *Data
  );

EFI_STATUS
EFIAPI
RtsxWriteReg (
  IN RTSX_PCR_DEV  *Pcr,
  IN UINT16        Addr,
  IN UINT8         Mask,
  IN UINT8         Data
  );

VOID
EFIAPI
RtsxInitCmd (
  IN OUT RTSX_PCR_DEV  *Pcr
  );

VOID
EFIAPI
RtsxAddCmd (
  IN OUT RTSX_PCR_DEV  *Pcr,
  IN     UINT8         CmdType,
  IN     UINT16        RegAddr,
  IN     UINT8         Mask,
  IN     UINT8         Data
  );

EFI_STATUS
EFIAPI
RtsxSendCmd (
  IN OUT RTSX_PCR_DEV  *Pcr,
  IN     UINT32        TimeoutMs
  );

VOID
EFIAPI
RtsxStopCmd (
  IN RTSX_PCR_DEV  *Pcr
  );

EFI_STATUS
EFIAPI
RtsxReadPpbuf (
  IN  RTSX_PCR_DEV  *Pcr,
  OUT UINT8         *Buffer,
  IN  UINTN         Length
  );

EFI_STATUS
EFIAPI
RtsxWritePpbuf (
  IN RTSX_PCR_DEV  *Pcr,
  IN CONST UINT8   *Buffer,
  IN UINTN         Length
  );

EFI_STATUS
EFIAPI
RtsxDmaTransfer (
  IN     RTSX_PCR_DEV  *Pcr,
  IN OUT VOID          *Buffer,
  IN     UINTN         Length,
  IN     BOOLEAN       IsRead,
  IN     UINT32        TimeoutMs
  );

BOOLEAN
EFIAPI
RtsxIsCardPresent (
  IN RTSX_PCR_DEV  *Pcr
  );

EFI_STATUS
EFIAPI
Rtsx5264InitChip (
  IN OUT RTSX_PCR_DEV  *Pcr
  );

EFI_STATUS
EFIAPI
Rtsx5264CardPowerOn (
  IN OUT RTSX_PCR_DEV  *Pcr
  );

EFI_STATUS
EFIAPI
Rtsx5264CardPowerOff (
  IN OUT RTSX_PCR_DEV  *Pcr
  );

EFI_STATUS
EFIAPI
Rtsx5264SwitchClock (
  IN OUT RTSX_PCR_DEV  *Pcr,
  IN     UINT32        CardClockHz,
  IN     BOOLEAN       InitialMode
  );

#endif // RTSX_HW_H_
