/** @file
  SD-over-SPI command framing and data block transfer implementation.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "SdSpiCommands.h"
#include "SdSpiHw.h"
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/SdSpiCrcLib.h>
#include <Library/UefiBootServicesTableLib.h>

STATIC
VOID
SpiEndTransaction (
  IN SPI_BLOCK_PRIVATE_DATA  *Private
  )
{
  UINT8  Dummy;

  SpiDeassertCs (Private);
  // Provide 8 trailing clock cycles with CS high so card releases MISO.
  Dummy = 0xFF;
  SpiTransfer (Private, &Dummy, NULL, 1);
}

EFI_STATUS
EFIAPI
SpiWaitNotBusy (
  IN SPI_BLOCK_PRIVATE_DATA  *Private,
  IN UINTN                   TimeoutMs
  )
{
  EFI_STATUS  Status;
  UINT8       Byte;
  UINTN       Iterations;

  // Poll in 100 us steps (10 iterations per ms)
  Iterations = (TimeoutMs == 0) ? 1 : (TimeoutMs * 10);
  while (Iterations > 0) {
    Status = SpiTransfer (Private, NULL, &Byte, 1);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    if (Byte == 0xFF) {
      return EFI_SUCCESS;
    }

    gBS->Stall (100);
    Iterations--;
  }

  return EFI_TIMEOUT;
}

EFI_STATUS
EFIAPI
SpiSendCommandEx (
  IN  SPI_BLOCK_PRIVATE_DATA  *Private,
  IN  UINT8                   Command,
  IN  UINT32                  Argument,
  OUT UINT8                   *R1Response,
  OUT UINT8                   *ExtraBytes     OPTIONAL,
  IN  UINTN                   ExtraByteCount,
  IN  BOOLEAN                 KeepCsAsserted
  )
{
  EFI_STATUS  Status;
  UINT8       Frame[6];
  UINT8       Resp;
  UINTN       Retry;

  if ((Private == NULL) || (R1Response == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if ((ExtraByteCount > 0) && (ExtraBytes == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  Frame[0] = (UINT8)(0x40U | (Command & 0x3FU));
  Frame[1] = (UINT8)(Argument >> 24);
  Frame[2] = (UINT8)(Argument >> 16);
  Frame[3] = (UINT8)(Argument >> 8);
  Frame[4] = (UINT8)(Argument & 0xFFU);
  Frame[5] = SdSpiCalculateCrc7 (Frame, 5);

  Status = SpiAssertCs (Private);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  if ((Command != SD_CMD0) && (Command != SD_CMD12)) {
    Status = SpiWaitNotBusy (Private, 500);
    if (EFI_ERROR (Status)) {
      SpiEndTransaction (Private);
      return Status;
    }
  }

  Status = SpiTransfer (Private, Frame, NULL, sizeof (Frame));
  if (EFI_ERROR (Status)) {
    SpiEndTransaction (Private);
    return Status;
  }

  // CMD12 requires discarding 1 stuff byte before polling R1.
  if (Command == SD_CMD12) {
    SpiTransfer (Private, NULL, &Resp, 1);
  }

  // Poll up to 16 bytes for R1 (MSB == 0) per SD Physical Layer Ncr spec (0..8 bytes).
  Resp = 0xFF;
  for (Retry = 0; Retry < 16; Retry++) {
    Status = SpiTransfer (Private, NULL, &Resp, 1);
    if (EFI_ERROR (Status)) {
      SpiEndTransaction (Private);
      return Status;
    }

    if ((Resp & 0x80U) == 0) {
      break;
    }
  }

  if ((Resp & 0x80U) != 0) {
    SpiEndTransaction (Private);
    return EFI_TIMEOUT;
  }

  *R1Response = Resp;

  if (ExtraByteCount > 0) {
    Status = SpiTransfer (Private, NULL, ExtraBytes, ExtraByteCount);
    if (EFI_ERROR (Status)) {
      SpiEndTransaction (Private);
      return Status;
    }
  }

  if (!KeepCsAsserted) {
    SpiEndTransaction (Private);
  }

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
SpiSendCommand (
  IN  SPI_BLOCK_PRIVATE_DATA  *Private,
  IN  UINT8                   Command,
  IN  UINT32                  Argument,
  OUT UINT8                   *R1Response
  )
{
  return SpiSendCommandEx (Private, Command, Argument, R1Response, NULL, 0, FALSE);
}

EFI_STATUS
EFIAPI
SpiReadDataBlock (
  IN  SPI_BLOCK_PRIVATE_DATA  *Private,
  IN  UINTN                   Length,
  OUT UINT8                   *Buffer
  )
{
  EFI_STATUS  Status;
  UINT8       Token;
  UINT8       CrcBytes[2];
  UINT16      ExpectedCrc;
  UINT16      ActualCrc;
  UINTN       Iterations;

  if ((Private == NULL) || (Buffer == NULL) || (Length == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  // Wait up to 300 ms for 0xFE start block token (100 us poll steps).
  Token      = 0xFF;
  Iterations = 3000;
  while (Iterations > 0) {
    Status = SpiTransfer (Private, NULL, &Token, 1);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    if (Token != 0xFF) {
      break;
    }

    gBS->Stall (100);
    Iterations--;
  }

  if (Token != SD_DATA_TOKEN_READ_START) {
    DEBUG ((DEBUG_ERROR, "SdSpi: Read block token error: 0x%02x\n", Token));
    return (Token == 0xFF) ? EFI_TIMEOUT : EFI_DEVICE_ERROR;
  }

  Status = SpiTransfer (Private, NULL, Buffer, Length);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = SpiTransfer (Private, NULL, CrcBytes, 2);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  if (Private->ForceCrcCheck) {
    ExpectedCrc = (UINT16)(((UINT16)CrcBytes[0] << 8) | CrcBytes[1]);
    ActualCrc   = SdSpiCalculateCrc16 (Buffer, Length);
    if (ExpectedCrc != ActualCrc) {
      DEBUG ((
        DEBUG_ERROR,
        "SdSpi: Read block CRC16 mismatch (expected 0x%04x, got 0x%04x)\n",
        ExpectedCrc,
        ActualCrc
        ));
      return EFI_CRC_ERROR;
    }
  }

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
SpiWriteDataBlock (
  IN SPI_BLOCK_PRIVATE_DATA  *Private,
  IN UINT8                   Token,
  IN UINTN                   Length,
  IN CONST UINT8             *Buffer
  )
{
  EFI_STATUS  Status;
  UINT16      Crc16;
  UINT8       CrcBytes[2];
  UINT8       DataResp;

  if ((Private == NULL) || (Buffer == NULL) || (Length == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  Status = SpiWaitNotBusy (Private, 600);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = SpiTransfer (Private, &Token, NULL, 1);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = SpiTransfer (Private, Buffer, NULL, Length);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Crc16       = SdSpiCalculateCrc16 (Buffer, Length);
  CrcBytes[0] = (UINT8)(Crc16 >> 8);
  CrcBytes[1] = (UINT8)(Crc16 & 0xFFU);
  Status      = SpiTransfer (Private, CrcBytes, NULL, 2);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = SpiTransfer (Private, NULL, &DataResp, 1);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  if ((DataResp & SD_DATA_RESP_MASK) != SD_DATA_RESP_ACCEPTED) {
    DEBUG ((DEBUG_ERROR, "SdSpi: Write block rejected (resp=0x%02x)\n", DataResp));
    return ((DataResp & SD_DATA_RESP_MASK) == SD_DATA_RESP_CRC_ERROR)
           ? EFI_CRC_ERROR
           : EFI_DEVICE_ERROR;
  }

  return SpiWaitNotBusy (Private, 600);
}
