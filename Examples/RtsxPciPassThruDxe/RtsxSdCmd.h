/** @file
  RealTek RTS5264 SD command execution and EFI_SD_MMC_PASS_THRU translation.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef RTSX_SD_CMD_H_
#define RTSX_SD_CMD_H_

#include <Uefi.h>
#include <Protocol/SdMmcPassThru.h>
#include "RtsxHw.h"

/**
  Pure helper: unpack a 16-byte wire-order R2 response (PpBuf[0]=0x3F,
  PpBuf[1..15]=CSD/CID bits [127:8]) into EDK2 EFI_SD_MMC_STATUS_BLOCK
  (SDHCI Table 2-12 layout expected by MdeModulePkg/Bus/Sd/SdDxe).
**/
VOID
EFIAPI
RtsxUnpackR2Response (
  IN  CONST UINT8              *RawR2Bytes,
  OUT EFI_SD_MMC_STATUS_BLOCK  *StatusBlk
  );

/**
  Pure helper: unpack 4 big-endian response bytes (SD_CMD1..SD_CMD4) into Resp0.
**/
UINT32
EFIAPI
RtsxUnpackShortResponse (
  IN CONST UINT8  *RawBytes4
  );

/**
  Execute a UEFI EFI_SD_MMC_PASS_THRU_COMMAND_PACKET on the RTS5264 SD engine.
**/
EFI_STATUS
EFIAPI
RtsxExecuteSdPacket (
  IN     RTSX_PCR_DEV                         *Pcr,
  IN OUT EFI_SD_MMC_PASS_THRU_COMMAND_PACKET  *Packet
  );

/**
  Power on, identify, and bring an inserted SD card into Transfer State at
  Default Speed (25 MHz) so EDK2 SdDxe can immediately mount it.
**/
EFI_STATUS
EFIAPI
RtsxCardIdentifyAndInit (
  IN OUT RTSX_PCR_DEV  *Pcr
  );

#endif // RTSX_SD_CMD_H_
