/** @file
  RealTek RTS5264 SD command execution and card identification implementation.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "RtsxPciPassThruDxe.h"
#include <IndustryStandard/Sd.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>

VOID
EFIAPI
RtsxUnpackR2Response (
  IN  CONST UINT8              *RawR2Bytes,
  OUT EFI_SD_MMC_STATUS_BLOCK  *StatusBlk
  )
{
  UINT8  Out[16];
  UINTN  Index;

  if ((RawR2Bytes == NULL) || (StatusBlk == NULL)) {
    return;
  }

  // RawR2Bytes[0]    = start/reserved byte (0x3F)
  // RawR2Bytes[1]    = CSD/CID bits [127:120] (MSB)
  // RawR2Bytes[15]   = CSD/CID bits [15:8]
  // EDK2 SdDxe copies ((UINT8 *)Csd) + 1 from &StatusBlk->Resp0 (15 bytes, little-endian).
  for (Index = 0; Index < 15; Index++) {
    Out[Index] = RawR2Bytes[15 - Index];
  }

  Out[15] = 0;
  CopyMem (&StatusBlk->Resp0, Out, sizeof (Out));
}

UINT32
EFIAPI
RtsxUnpackShortResponse (
  IN CONST UINT8  *RawBytes4
  )
{
  if (RawBytes4 == NULL) {
    return 0;
  }

  return (((UINT32)RawBytes4[0]) << 24) |
         (((UINT32)RawBytes4[1]) << 16) |
         (((UINT32)RawBytes4[2]) << 8) |
         (UINT32)RawBytes4[3];
}

STATIC
UINT8
MapResponseToSdCfg2 (
  IN CONST EFI_SD_MMC_COMMAND_BLOCK  *CmdBlk,
  OUT UINT8                          *RespLenBytes
  )
{
  // Broadcast / no-response commands (e.g., CMD0, CMD7 with RCA=0)
  if (CmdBlk->CommandType == SdMmcCommandTypeBc) {
    *RespLenBytes = 0;
    return RTSX_SD_CALC_CRC7 | RTSX_SD_NO_CHK_CRC7 | RTSX_SD_NO_CHK_CRC16 | RTSX_SD_RSP_TYPE_R0;
  }

  if ((CmdBlk->CommandIndex == SD_SELECT_DESELECT_CARD) && (CmdBlk->CommandArgument == 0)) {
    *RespLenBytes = 0;
    return RTSX_SD_CALC_CRC7 | RTSX_SD_NO_CHK_CRC7 | RTSX_SD_NO_CHK_CRC16 | RTSX_SD_RSP_TYPE_R0;
  }

  switch (CmdBlk->ResponseType) {
    case SdMmcResponseTypeR2:
      *RespLenBytes = 16;
      return RTSX_SD_CALC_CRC7 | RTSX_SD_NO_CHK_CRC7 | RTSX_SD_NO_CHK_CRC16 | RTSX_SD_RSP_TYPE_R2;

    case SdMmcResponseTypeR3:
      *RespLenBytes = 4;
      return RTSX_SD_CALC_CRC7 | RTSX_SD_NO_CHK_CRC7 | RTSX_SD_NO_CHK_CRC16 | RTSX_SD_RSP_TYPE_R3;

    case SdMmcResponseTypeR1b:
    case SdMmcResponseTypeR5b:
      *RespLenBytes = 4;
      return RTSX_SD_CALC_CRC7 | RTSX_SD_NO_CHK_CRC16 | RTSX_SD_RSP_TYPE_R1b;

    default:
      *RespLenBytes = 4;
      return RTSX_SD_CALC_CRC7 | RTSX_SD_NO_CHK_CRC16 | RTSX_SD_RSP_TYPE_R1;
  }
}

STATIC
EFI_STATUS
RtsxWaitSdTransferEnd (
  IN RTSX_PCR_DEV  *Pcr,
  IN UINT32        TimeoutMs
  )
{
  EFI_STATUS  Status;
  UINT8       Val;
  UINTN       Iterations;

  Iterations = (TimeoutMs == 0) ? 10 : ((UINTN)TimeoutMs * 10);
  while (Iterations > 0) {
    Status = RtsxReadReg (Pcr, RTSX_SD_TRANSFER, &Val);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    if ((Val & RTSX_SD_TRANSFER_ERR) != 0) {
      RtsxWriteReg (Pcr, RTSX_CARD_STOP, RTSX_SD_STOP | RTSX_SD_CLR_ERR, RTSX_SD_STOP | RTSX_SD_CLR_ERR);
      return EFI_DEVICE_ERROR;
    }

    if ((Val & (RTSX_SD_TRANSFER_END | RTSX_SD_STAT_IDLE)) == (RTSX_SD_TRANSFER_END | RTSX_SD_STAT_IDLE)) {
      return EFI_SUCCESS;
    }

    gBS->Stall (100);
    Iterations--;
  }

  RtsxWriteReg (Pcr, RTSX_CARD_STOP, RTSX_SD_STOP | RTSX_SD_CLR_ERR, RTSX_SD_STOP | RTSX_SD_CLR_ERR);
  return EFI_TIMEOUT;
}

STATIC
EFI_STATUS
RtsxProgramCmdRegs (
  IN RTSX_PCR_DEV                    *Pcr,
  IN CONST EFI_SD_MMC_COMMAND_BLOCK  *CmdBlk
  )
{
  RtsxWriteReg (Pcr, RTSX_SD_CMD0, 0xFF, (UINT8)(0x40U | (CmdBlk->CommandIndex & 0x3FU)));
  RtsxWriteReg (Pcr, RTSX_SD_CMD1, 0xFF, (UINT8)(CmdBlk->CommandArgument >> 24));
  RtsxWriteReg (Pcr, RTSX_SD_CMD2, 0xFF, (UINT8)(CmdBlk->CommandArgument >> 16));
  RtsxWriteReg (Pcr, RTSX_SD_CMD3, 0xFF, (UINT8)(CmdBlk->CommandArgument >> 8));
  return RtsxWriteReg (Pcr, RTSX_SD_CMD4, 0xFF, (UINT8)(CmdBlk->CommandArgument & 0xFFU));
}

STATIC
EFI_STATUS
RtsxReadResponse (
  IN  RTSX_PCR_DEV             *Pcr,
  IN  UINT8                    RespLenBytes,
  OUT EFI_SD_MMC_STATUS_BLOCK  *StatusBlk
  )
{
  EFI_STATUS  Status;
  UINT8       ShortBytes[4];
  UINT8       R2Bytes[16];

  if (StatusBlk == NULL) {
    return EFI_SUCCESS;
  }

  ZeroMem (StatusBlk, sizeof (*StatusBlk));
  if (RespLenBytes == 0) {
    return EFI_SUCCESS;
  }

  if (RespLenBytes == 16) {
    Status = RtsxReadPpbuf (Pcr, R2Bytes, sizeof (R2Bytes));
    if (EFI_ERROR (Status)) {
      return Status;
    }

    RtsxUnpackR2Response (R2Bytes, StatusBlk);
    return EFI_SUCCESS;
  }

  Status = RtsxReadReg (Pcr, RTSX_SD_CMD1, &ShortBytes[0]);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  RtsxReadReg (Pcr, RTSX_SD_CMD2, &ShortBytes[1]);
  RtsxReadReg (Pcr, RTSX_SD_CMD3, &ShortBytes[2]);
  RtsxReadReg (Pcr, RTSX_SD_CMD4, &ShortBytes[3]);
  StatusBlk->Resp0 = RtsxUnpackShortResponse (ShortBytes);
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
RtsxExecuteSdPacket (
  IN     RTSX_PCR_DEV                         *Pcr,
  IN OUT EFI_SD_MMC_PASS_THRU_COMMAND_PACKET  *Packet
  )
{
  EFI_STATUS                Status;
  EFI_SD_MMC_COMMAND_BLOCK  *CmdBlk;
  UINT8                     SdCfg2;
  UINT8                     RespLen;
  UINT32                    TimeoutMs;
  BOOLEAN                   HasReadData;
  BOOLEAN                   HasWriteData;
  UINT32                    DataLen;
  UINT16                    BlockCount;
  UINT16                    ByteCount;
  UINT8                     TransMode;
  UINT8                     DmaCtl;

  if ((Pcr == NULL) || (Packet == NULL) || (Packet->SdMmcCmdBlk == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  CmdBlk       = Packet->SdMmcCmdBlk;
  HasReadData  = (Packet->InDataBuffer != NULL) && (Packet->InTransferLength > 0);
  HasWriteData = (Packet->OutDataBuffer != NULL) && (Packet->OutTransferLength > 0);

  if (HasReadData && HasWriteData) {
    return EFI_INVALID_PARAMETER;
  }

  // Timeout in Packet is in microseconds; convert to ms with a safe minimum.
  TimeoutMs = (Packet->Timeout > 0) ? (UINT32)(Packet->Timeout / 1000ULL) : 2000U;
  if (TimeoutMs < 200U) {
    TimeoutMs = 200U;
  }

  SdCfg2 = MapResponseToSdCfg2 (CmdBlk, &RespLen);

  //
  // Path 1: Command-only (no data phase)
  //
  if (!HasReadData && !HasWriteData) {
    Status = RtsxProgramCmdRegs (Pcr, CmdBlk);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    RtsxWriteReg (Pcr, RTSX_SD_CFG2, 0xFF, SdCfg2);
    RtsxWriteReg (Pcr, RTSX_CARD_DATA_SOURCE, 0x01, RTSX_PINGPONG_BUFFER);
    RtsxWriteReg (Pcr, RTSX_SD_TRANSFER, 0xFF, RTSX_SD_TRANSFER_START | RTSX_SD_TM_CMD_RSP);

    Status = RtsxWaitSdTransferEnd (Pcr, TimeoutMs);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    return RtsxReadResponse (Pcr, RespLen, Packet->SdMmcStatusBlk);
  }

  //
  // Path 2: Short non-512B read (e.g., ACMD51 SCR 8B, CMD6 64B) via Ping-Pong Buffer
  //
  if (HasReadData && (Packet->InTransferLength < 512U)) {
    DataLen = Packet->InTransferLength;
    Status  = RtsxProgramCmdRegs (Pcr, CmdBlk);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    RtsxWriteReg (Pcr, RTSX_SD_BYTE_CNT_L, 0xFF, (UINT8)(DataLen & 0xFFU));
    RtsxWriteReg (Pcr, RTSX_SD_BYTE_CNT_H, 0xFF, (UINT8)(DataLen >> 8));
    RtsxWriteReg (Pcr, RTSX_SD_BLOCK_CNT_L, 0xFF, 1);
    RtsxWriteReg (Pcr, RTSX_SD_BLOCK_CNT_H, 0xFF, 0);
    RtsxWriteReg (Pcr, RTSX_SD_CFG2, 0xFF, RTSX_SD_CALC_CRC7 | RTSX_SD_CHECK_CRC16 | RTSX_SD_RSP_TYPE_R1);
    RtsxWriteReg (Pcr, RTSX_CARD_DATA_SOURCE, 0x01, RTSX_PINGPONG_BUFFER);
    RtsxWriteReg (Pcr, RTSX_SD_TRANSFER, 0xFF, RTSX_SD_TRANSFER_START | RTSX_SD_TM_NORMAL_RD);

    Status = RtsxWaitSdTransferEnd (Pcr, TimeoutMs);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    Status = RtsxReadResponse (Pcr, 4, Packet->SdMmcStatusBlk);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    return RtsxReadPpbuf (Pcr, (UINT8 *)Packet->InDataBuffer, DataLen);
  }

  //
  // Path 3: 512-byte block read/write via hardware ADMA Ring Buffer
  //
  DataLen = HasReadData ? Packet->InTransferLength : Packet->OutTransferLength;
  if ((DataLen % 512U) != 0) {
    return EFI_BAD_BUFFER_SIZE;
  }

  BlockCount = (UINT16)(DataLen / 512U);
  ByteCount  = 512U;

  Status = RtsxProgramCmdRegs (Pcr, CmdBlk);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  RtsxWriteReg (Pcr, RTSX_SD_BYTE_CNT_L, 0xFF, (UINT8)(ByteCount & 0xFFU));
  RtsxWriteReg (Pcr, RTSX_SD_BYTE_CNT_H, 0xFF, (UINT8)(ByteCount >> 8));
  RtsxWriteReg (Pcr, RTSX_SD_BLOCK_CNT_L, 0xFF, (UINT8)(BlockCount & 0xFFU));
  RtsxWriteReg (Pcr, RTSX_SD_BLOCK_CNT_H, 0xFF, (UINT8)(BlockCount >> 8));

  // Program DMA byte transfer counter and enable DMA engine
  RtsxWriteReg (Pcr, RTSX_DMATC3, 0xFF, (UINT8)(DataLen >> 24));
  RtsxWriteReg (Pcr, RTSX_DMATC2, 0xFF, (UINT8)(DataLen >> 16));
  RtsxWriteReg (Pcr, RTSX_DMATC1, 0xFF, (UINT8)(DataLen >> 8));
  RtsxWriteReg (Pcr, RTSX_DMATC0, 0xFF, (UINT8)(DataLen & 0xFFU));

  DmaCtl = RTSX_DMA_512 | RTSX_DMA_EN | (HasReadData ? RTSX_DMA_DIR_FR_CARD : RTSX_DMA_DIR_TO_CARD);
  RtsxWriteReg (Pcr, RTSX_DMACTL, 0xFF, DmaCtl);
  RtsxWriteReg (Pcr, RTSX_CARD_DATA_SOURCE, 0x01, RTSX_RING_BUFFER);

  if (HasReadData) {
    // Auto Read 2 sends CMD + reads blocks + auto CMD12 on multi-block
    TransMode = (BlockCount > 1) ? RTSX_SD_TM_AUTO_RD_2 : RTSX_SD_TM_AUTO_RD_2;
    RtsxWriteReg (Pcr, RTSX_SD_CFG2, 0xFF, RTSX_SD_CALC_CRC7 | RTSX_SD_CHECK_CRC16 | RTSX_SD_RSP_TYPE_R1);
  } else {
    TransMode = RTSX_SD_TM_AUTO_WR_2;
    RtsxWriteReg (Pcr, RTSX_SD_CFG2, 0xFF, RTSX_SD_CALC_CRC7 | RTSX_SD_CHECK_CRC16 | RTSX_SD_RSP_TYPE_R1);
  }

  RtsxWriteReg (Pcr, RTSX_SD_TRANSFER, 0xFF, (UINT8)(RTSX_SD_TRANSFER_START | TransMode));

  Status = RtsxDmaTransfer (
             Pcr,
             HasReadData ? Packet->InDataBuffer : Packet->OutDataBuffer,
             DataLen,
             HasReadData,
             TimeoutMs
             );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = RtsxWaitSdTransferEnd (Pcr, TimeoutMs);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  return RtsxReadResponse (Pcr, 4, Packet->SdMmcStatusBlk);
}

STATIC
EFI_STATUS
RtsxSendSimpleCmd (
  IN  RTSX_PCR_DEV              *Pcr,
  IN  UINT16                    CmdIndex,
  IN  UINT32                    Arg,
  IN  EFI_SD_MMC_COMMAND_TYPE   CmdType,
  IN  EFI_SD_MMC_RESPONSE_TYPE  RspType,
  OUT UINT32                    *Resp0 OPTIONAL
  )
{
  EFI_STATUS                           Status;
  EFI_SD_MMC_COMMAND_BLOCK             CmdBlk;
  EFI_SD_MMC_STATUS_BLOCK              StatusBlk;
  EFI_SD_MMC_PASS_THRU_COMMAND_PACKET  Packet;

  ZeroMem (&CmdBlk, sizeof (CmdBlk));
  ZeroMem (&StatusBlk, sizeof (StatusBlk));
  ZeroMem (&Packet, sizeof (Packet));

  CmdBlk.CommandIndex    = CmdIndex;
  CmdBlk.CommandArgument = Arg;
  CmdBlk.CommandType     = CmdType;
  CmdBlk.ResponseType    = RspType;

  Packet.SdMmcCmdBlk    = &CmdBlk;
  Packet.SdMmcStatusBlk = &StatusBlk;
  Packet.Timeout        = 2000000ULL; // 2 s

  Status = RtsxExecuteSdPacket (Pcr, &Packet);
  if (!EFI_ERROR (Status) && (Resp0 != NULL)) {
    *Resp0 = StatusBlk.Resp0;
  }

  return Status;
}

EFI_STATUS
EFIAPI
RtsxCardIdentifyAndInit (
  IN OUT RTSX_PCR_DEV  *Pcr
  )
{
  EFI_STATUS  Status;
  UINT32      Resp0;
  UINTN       Attempt;
  BOOLEAN     IsSdV2;
  UINT32      Ocr;
  UINT16      Rca;

  if (!RtsxIsCardPresent (Pcr)) {
    Pcr->CardReady = FALSE;
    return EFI_NO_MEDIA;
  }

  Status = Rtsx5264CardPowerOn (Pcr);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  // Initial ~234 kHz clock for card identification
  Status = Rtsx5264SwitchClock (Pcr, 400000U, TRUE);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  gBS->Stall (2000);

  // CMD0: GO_IDLE_STATE
  Status = RtsxSendSimpleCmd (Pcr, SD_GO_IDLE_STATE, 0, SdMmcCommandTypeBc, SdMmcResponseTypeR1, NULL);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  // CMD8: SEND_IF_COND (3.3V, 0xAA check pattern)
  IsSdV2 = FALSE;
  Status = RtsxSendSimpleCmd (Pcr, SD_SEND_IF_COND, 0x000001AAU, SdMmcCommandTypeBcr, SdMmcResponseTypeR7, &Resp0);
  if (!EFI_ERROR (Status) && ((Resp0 & 0xFFFU) == 0x1AAU)) {
    IsSdV2 = TRUE;
  }

  // Poll CMD55 + ACMD41 up to 1 second until card power-up busy bit (BIT31) sets
  Ocr = 0;
  for (Attempt = 0; Attempt < 100; Attempt++) {
    Status = RtsxSendSimpleCmd (Pcr, SD_APP_CMD, 0, SdMmcCommandTypeAc, SdMmcResponseTypeR1, NULL);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    Status = RtsxSendSimpleCmd (
               Pcr,
               SD_SEND_OP_COND,
               (IsSdV2 ? BIT30 : 0U) | 0x00FF8000U,
               SdMmcCommandTypeBcr,
               SdMmcResponseTypeR3,
               &Ocr
               );
    if (EFI_ERROR (Status)) {
      return Status;
    }

    if ((Ocr & BIT31) != 0) {
      break;
    }

    gBS->Stall (10000); // 10 ms
  }

  if ((Ocr & BIT31) == 0) {
    return EFI_TIMEOUT;
  }

  // CMD2: ALL_SEND_CID (enters Identification -> Standby)
  Status = RtsxSendSimpleCmd (Pcr, SD_ALL_SEND_CID, 0, SdMmcCommandTypeBcr, SdMmcResponseTypeR2, NULL);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  // CMD3: SEND_RELATIVE_ADDR
  Status = RtsxSendSimpleCmd (Pcr, SD_SET_RELATIVE_ADDR, 0, SdMmcCommandTypeBcr, SdMmcResponseTypeR6, &Resp0);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Rca = (UINT16)(Resp0 >> 16);

  // CMD7: SELECT_CARD (enters Transfer state)
  Status = RtsxSendSimpleCmd (Pcr, SD_SELECT_DESELECT_CARD, ((UINT32)Rca) << 16, SdMmcCommandTypeAc, SdMmcResponseTypeR1b, NULL);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  // Attempt 4-bit bus width via ACMD6 (fall back safely to 1-bit if card rejects)
  Status = RtsxSendSimpleCmd (Pcr, SD_APP_CMD, ((UINT32)Rca) << 16, SdMmcCommandTypeAc, SdMmcResponseTypeR1, NULL);
  if (!EFI_ERROR (Status)) {
    Status = RtsxSendSimpleCmd (Pcr, SD_SET_BUS_WIDTH, 2, SdMmcCommandTypeAc, SdMmcResponseTypeR1, NULL);
    if (!EFI_ERROR (Status)) {
      RtsxWriteReg (Pcr, RTSX_SD_CFG1, RTSX_SD_BUS_WIDTH_MSK, RTSX_SD_BUS_WIDTH_4);
    }
  }

  // Switch to Default Speed (25 MHz) operational clock — ready for EDK2 SdDxe
  Status = Rtsx5264SwitchClock (Pcr, 25000000U, FALSE);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Pcr->CardReady = TRUE;
  return EFI_SUCCESS;
}
