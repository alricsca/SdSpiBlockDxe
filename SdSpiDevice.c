/** @file
  SD-over-SPI card initialization and block I/O transfer sequences.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "SdSpiDevice.h"
#include "SdSpiCommands.h"
#include "SdSpiHw.h"
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>

STATIC
VOID
SpiFinishCardTransaction (
  IN SPI_BLOCK_PRIVATE_DATA  *Private
  )
{
  UINT8  Dummy;

  SpiDeassertCs (Private);
  Dummy = 0xFF;
  SpiTransfer (Private, &Dummy, NULL, 1);
}

EFI_STATUS
EFIAPI
SpiBlockInitialize (
  IN OUT SPI_BLOCK_PRIVATE_DATA  *Private
  )
{
  EFI_STATUS  Status;
  UINT8       DummyClocks[10];
  UINT8       Response;
  UINT8       R7Bytes[4];
  UINT8       Ocr[4];
  UINT8       Csd[SD_CSD_REGISTER_SIZE];
  UINTN       Attempt;
  UINT32      TargetClockHz;

  if (Private == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Private->IsInitialized           = FALSE;
  Private->BlockMedia.MediaPresent = FALSE;
  Private->BlockMedia.ReadOnly     = FALSE;
  Private->CardType                = CardTypeUnknown;

  // 1. Wait >= 1 ms for power stabilization.
  gBS->Stall ((Private->PowerOnDelayMs > 0) ? ((UINTN)Private->PowerOnDelayMs * 1000) : 1000);

  // 2. Set initialization clock (100-400 kHz).
  Status = SpiSetClockFrequency (Private, SD_SPI_INIT_CLOCK_HZ);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "SdSpi: Failed to set 400 kHz init clock - %r\n", Status));
    return Status;
  }

  // 3. Clock >= 74 dummy cycles (80 cycles = 10 bytes of 0xFF) with CS DEASSERTED (High).
  SetMem (DummyClocks, sizeof (DummyClocks), 0xFF);
  Status = SpiDeassertCs (Private);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = SpiTransfer (Private, DummyClocks, NULL, sizeof (DummyClocks));
  if (EFI_ERROR (Status)) {
    return Status;
  }

  // 4. CMD0: Reset card into SPI idle state (R1 == 0x01).
  Status = SpiSendCommand (Private, SD_CMD0, 0, &Response);
  if (EFI_ERROR (Status)) {
    return EFI_NO_MEDIA;
  }

  if (Response != SD_R1_IDLE_STATE) {
    DEBUG ((DEBUG_ERROR, "SdSpi: CMD0 unexpected R1=0x%02x\n", Response));
    return EFI_DEVICE_ERROR;
  }

  // 5. CMD8: SDv2+ voltage and check pattern verification.
  Status = SpiSendCommandEx (Private, SD_CMD8, SD_CMD8_ARG_V2, &Response, R7Bytes, 4, FALSE);
  if (!EFI_ERROR (Status) && (Response == SD_R1_IDLE_STATE)) {
    if (((R7Bytes[2] & 0x0FU) != 0x01U) || (R7Bytes[3] != SD_CMD8_CHECK_PATTERN)) {
      DEBUG ((DEBUG_ERROR, "SdSpi: CMD8 voltage/pattern mismatch\n"));
      return EFI_DEVICE_ERROR;
    }

    Private->CardType = CardTypeSdV2Sc;
  } else if (!EFI_ERROR (Status) && ((Response & SD_R1_ILLEGAL_COMMAND) != 0)) {
    Private->CardType = CardTypeSdV1;
  } else {
    return EFI_DEVICE_ERROR;
  }

  // 6. Poll ACMD41 (SD) or CMD1 (MMC) every 10 ms up to 1 second (100 attempts).
  Response = SD_R1_IDLE_STATE;
  for (Attempt = 0; Attempt < 100; Attempt++) {
    Status = SpiSendCommand (Private, SD_CMD55, 0, &Response);
    if (!EFI_ERROR (Status) && ((Response & SD_R1_ILLEGAL_COMMAND) == 0)) {
      UINT32  Arg = (Private->CardType == CardTypeSdV2Sc) ? SD_ACMD41_ARG_HCS : 0;
      Status = SpiSendCommand (Private, SD_ACMD41, Arg, &Response);
      if (EFI_ERROR (Status)) {
        return Status;
      }
    } else {
      // Fallback to MMC CMD1
      Private->CardType = CardTypeMmc;
      Status            = SpiSendCommand (Private, SD_CMD1, 0, &Response);
      if (EFI_ERROR (Status)) {
        return Status;
      }
    }

    if (Response == 0x00) {
      break;
    }

    if ((Response & ~SD_R1_IDLE_STATE) != 0) {
      DEBUG ((DEBUG_ERROR, "SdSpi: Init command error R1=0x%02x\n", Response));
      return EFI_DEVICE_ERROR;
    }

    gBS->Stall (10000); // 10 ms
  }

  if (Response != 0x00) {
    DEBUG ((DEBUG_ERROR, "SdSpi: Card initialization timed out\n"));
    return EFI_TIMEOUT;
  }

  // 7. CMD58: Read OCR to check CCS bit (bit 30 = BIT6 of big-endian Ocr[0]).
  if (Private->CardType == CardTypeSdV2Sc) {
    Status = SpiSendCommandEx (Private, SD_CMD58, 0, &Response, Ocr, 4, FALSE);
    if (EFI_ERROR (Status) || (Response != 0x00)) {
      return EFI_DEVICE_ERROR;
    }

    if ((Ocr[0] & SD_OCR_BYTE0_CCS) != 0) {
      Private->CardType = CardTypeSdV2Hc;
    }
  }

  // 8. CMD59: Enable or disable SPI CRC checking per configuration.
  Status = SpiSendCommand (Private, SD_CMD59, Private->ForceCrcCheck ? 1 : 0, &Response);
  if (EFI_ERROR (Status) || (Response != 0x00)) {
    if (Private->ForceCrcCheck) {
      DEBUG ((DEBUG_WARN, "SdSpi: CMD59 CRC enable rejected (R1=0x%02x); continuing\n", Response));
    }
  }

  // 9. CMD16: Set 512-byte block length for byte-addressed cards (SDSC / MMC).
  if (Private->CardType != CardTypeSdV2Hc) {
    Status = SpiSendCommand (Private, SD_CMD16, SD_BLOCK_SIZE, &Response);
    if (EFI_ERROR (Status) || (Response != 0x00)) {
      return EFI_DEVICE_ERROR;
    }
  }

  // 10. CMD9: Read CSD register while keeping CS asserted through data block.
  Status = SpiSendCommandEx (Private, SD_CMD9, 0, &Response, NULL, 0, TRUE);
  if (EFI_ERROR (Status) || (Response != 0x00)) {
    SpiFinishCardTransaction (Private);
    return EFI_DEVICE_ERROR;
  }

  Status = SpiReadDataBlock (Private, SD_CSD_REGISTER_SIZE, Csd);
  SpiFinishCardTransaction (Private);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = ParseCsdRegister (Private, Csd);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  // 11. Raise SPI clock to operational frequency (<= 25 MHz, clamped by part & config).
  TargetClockHz = Private->MaxClockHz;
  if ((TargetClockHz == 0) || (TargetClockHz > SD_SPI_MAX_CLOCK_HZ)) {
    TargetClockHz = SD_SPI_MAX_CLOCK_HZ;
  }

  if ((Private->SpiPeripheral->SpiPart != NULL) &&
      (Private->SpiPeripheral->SpiPart->MaxClockHz > 0) &&
      (Private->SpiPeripheral->SpiPart->MaxClockHz < TargetClockHz))
  {
    TargetClockHz = Private->SpiPeripheral->SpiPart->MaxClockHz;
  }

  if ((Private->SpiPeripheral->MaxClockHz > 0) &&
      (Private->SpiPeripheral->MaxClockHz < TargetClockHz))
  {
    TargetClockHz = Private->SpiPeripheral->MaxClockHz;
  }

  Status = SpiSetClockFrequency (Private, TargetClockHz);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "SdSpi: Operational clock %u Hz rejected (%r), staying at init clock\n", TargetClockHz, Status));
  }

  Private->IsInitialized           = TRUE;
  Private->BlockMedia.MediaPresent = TRUE;
  Private->BlockMedia.BlockSize    = Private->BlockSize;
  Private->BlockMedia.LastBlock    = Private->LastBlock;

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
SpiExecuteReadWrite (
  IN     SPI_BLOCK_PRIVATE_DATA  *Private,
  IN     EFI_LBA                 Lba,
  IN     UINTN                   BufferSize,
  IN OUT VOID                    *Buffer,
  IN     BOOLEAN                 IsWrite
  )
{
  EFI_STATUS  Status;
  UINTN       BlockCount;
  UINTN       BlockIndex;
  UINT32      Address;
  UINT8       Response;
  UINT8       StopToken;
  UINT8       *ByteBuf;

  if ((Private == NULL) || (Buffer == NULL) || (BufferSize == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  BlockCount = BufferSize / Private->BlockSize;
  ByteBuf    = (UINT8 *)Buffer;

  if (Private->CardType == CardTypeSdV2Hc) {
    if (Lba > MAX_UINT32) {
      return EFI_INVALID_PARAMETER;
    }

    Address = (UINT32)Lba;
  } else {
    if (Lba > (MAX_UINT32 / SD_BLOCK_SIZE)) {
      return EFI_INVALID_PARAMETER;
    }

    Address = (UINT32)(Lba * SD_BLOCK_SIZE);
  }

  if (!IsWrite) {
    if (BlockCount == 1) {
      Status = SpiSendCommandEx (Private, SD_CMD17, Address, &Response, NULL, 0, TRUE);
      if (EFI_ERROR (Status) || (Response != 0x00)) {
        SpiFinishCardTransaction (Private);
        return EFI_ERROR (Status) ? Status : EFI_DEVICE_ERROR;
      }

      Status = SpiReadDataBlock (Private, SD_BLOCK_SIZE, ByteBuf);
      SpiFinishCardTransaction (Private);
      return Status;
    }

    // Multi-block read (CMD18 + CMD12)
    Status = SpiSendCommandEx (Private, SD_CMD18, Address, &Response, NULL, 0, TRUE);
    if (EFI_ERROR (Status) || (Response != 0x00)) {
      SpiFinishCardTransaction (Private);
      return EFI_ERROR (Status) ? Status : EFI_DEVICE_ERROR;
    }

    for (BlockIndex = 0; BlockIndex < BlockCount; BlockIndex++) {
      Status = SpiReadDataBlock (Private, SD_BLOCK_SIZE, ByteBuf + (BlockIndex * SD_BLOCK_SIZE));
      if (EFI_ERROR (Status)) {
        break;
      }
    }

    // Always issue CMD12 to exit multi-block read state cleanly.
    SpiSendCommand (Private, SD_CMD12, 0, &Response);
    return Status;
  }

  // Write path
  if (BlockCount == 1) {
    Status = SpiSendCommandEx (Private, SD_CMD24, Address, &Response, NULL, 0, TRUE);
    if (EFI_ERROR (Status) || (Response != 0x00)) {
      SpiFinishCardTransaction (Private);
      return EFI_ERROR (Status) ? Status : EFI_DEVICE_ERROR;
    }

    Status = SpiWriteDataBlock (Private, SD_DATA_TOKEN_WRITE_SINGLE, SD_BLOCK_SIZE, ByteBuf);
    SpiFinishCardTransaction (Private);
    return Status;
  }

  // Multi-block write (CMD25 + 0xFC blocks + 0xFD stop token)
  Status = SpiSendCommandEx (Private, SD_CMD25, Address, &Response, NULL, 0, TRUE);
  if (EFI_ERROR (Status) || (Response != 0x00)) {
    SpiFinishCardTransaction (Private);
    return EFI_ERROR (Status) ? Status : EFI_DEVICE_ERROR;
  }

  for (BlockIndex = 0; BlockIndex < BlockCount; BlockIndex++) {
    Status = SpiWriteDataBlock (
               Private,
               SD_DATA_TOKEN_WRITE_MULTI,
               SD_BLOCK_SIZE,
               ByteBuf + (BlockIndex * SD_BLOCK_SIZE)
               );
    if (EFI_ERROR (Status)) {
      break;
    }
  }

  StopToken = SD_DATA_TOKEN_WRITE_MULTI_STOP;
  SpiTransfer (Private, &StopToken, NULL, 1);
  SpiWaitNotBusy (Private, 600);
  SpiFinishCardTransaction (Private);
  return Status;
}
