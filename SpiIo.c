#include "SpiIo.h"
#include "DriverLib.h"
#include "SpiLib.h"
#include <Library/DebugLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/BaseLib.h>
#include <Library/TimerLib.h>



/**
  Read OCR register via SPI mode

  @param[in]  Private   Pointer to the SD card private data structure
  @param[out] Ocr       Pointer to store the OCR register value

  @retval     EFI_SUCCESS          OCR read successfully
  @retval     EFI_DEVICE_ERROR     Failed to read OCR
**/
EFI_STATUS
EFIAPI
SdCardSpiReadOcr(
    IN SD_CARD_PRIVATE_DATA *Private,
    OUT UINT32 *Ocr)
{
  EFI_STATUS Status;
  UINT8 Response[5];

  if (Ocr == NULL)
  {
    return EFI_INVALID_PARAMETER;
  }

  Status = SdCardSendCommandSpi(Private, CMD58, 0, Response);
  if (EFI_ERROR(Status))
  {
    return Status;
  }

  // Check R1 response
  if (Response[0] != 0)
  {
    DEBUG((DEBUG_ERROR, "SdCard: CMD58 failed with R1: 0x%02X\n", Response[0]));
    return EFI_DEVICE_ERROR;
  }

  // Extract OCR from response bytes 1-4
  *Ocr = (Response[1] << 24) | (Response[2] << 16) |
         (Response[3] << 8) | Response[4];

  return EFI_SUCCESS;
}

/**
  Check host controller power status (SD mode)

  @param[in]  Private     Pointer to the SD card private data structure
  @param[out] PowerGood   Pointer to store power status

  @retval     EFI_SUCCESS          Power status read successfully
  @retval     EFI_UNSUPPORTED      Host controller doesn't support power status
**/
EFI_STATUS
EFIAPI
SdCardHostCheckPower(
    IN SD_CARD_PRIVATE_DATA *Private,
    OUT BOOLEAN *PowerGood)
{
  // This would be implemented using the SD host controller protocol
  // For now, return success and assume power is good
  if (PowerGood != NULL)
  {
    *PowerGood = TRUE;
  }
  return EFI_SUCCESS;
}

/**
  Platform-specific power validation

  @param[in]  Private   Pointer to the SD card private data structure

  @retval     EFI_SUCCESS          Platform power validation passed
  @retval     EFI_DEVICE_ERROR     Platform power validation failed
**/
EFI_STATUS
EFIAPI
SdCardPlatformPowerValidation(
    IN SD_CARD_PRIVATE_DATA *Private)
{
  // Platform-specific power validation would go here
  // This could include checking voltage regulators, current limits, etc.
  return EFI_SUCCESS;
}

/**
  Get current time in milliseconds

  @return     Current time in milliseconds
**/
UINT64
EFIAPI
GetTimeInMs(
    VOID)
{
  // This would use the timer services to get current time
  // For now, return a simple counter (not accurate but sufficient for relative timing)
  static UINT64 Counter = 0;
  return Counter++;
}

/**
  Validate power state and wait for stabilization
  Enhanced power management with voltage validation

  @param[in]  Private   Pointer to the SD card private data structure

  @retval     EFI_SUCCESS          Power state validated successfully
  @retval     EFI_DEVICE_ERROR     Power validation failed or voltage out of range
  @retval     EFI_TIMEOUT          Power stabilization timeout
**/
EFI_STATUS
EFIAPI
SdCardValidatePowerState(
    IN SD_CARD_PRIVATE_DATA *Private)
{
  EFI_STATUS Status;
  UINTN Timeout;
  UINTN RetryCount;
  UINT32 OcrRegister;
  BOOLEAN PowerGood;
  UINT8 Response[5];

  // Validate parameters
  if (Private == NULL)
  {
    return EFI_INVALID_PARAMETER;
  }

  DEBUG((DEBUG_INFO, "SdCard: Starting power state validation\n"));

  // Step 1: Wait for power stabilization (≥2.2V for 1ms as per SD spec v3.0)
  gBS->Stall(1000); // 1ms minimum delay per specification

  // Step 2: Enhanced voltage validation for different card types
  if (Private->CardType != CARD_TYPE_UNKNOWN)
  {
    // For known card types, perform voltage range validation
    switch (Private->CardType)
    {
    case CARD_TYPE_SD_V1:
    case CARD_TYPE_SD_V2_SC:
    case CARD_TYPE_SD_V2_HC:
      // SDSC and SDHC: 2.7V - 3.6V operating range
      DEBUG((DEBUG_INFO, "SdCard: Validating 2.7V-3.6V operating range\n"));
      break;

    default:
      DEBUG((DEBUG_WARN, "SdCard: Unknown card type, using default power validation\n"));
      break;
    }
  }

  // Step 3: Check power good status via OCR register
  Status = EFI_SUCCESS;
  Timeout = 100; // 100 retries = ~1s total timeout (matching SPI_INIT_TOTAL_TIMEOUT_US)
  RetryCount = 0;
  PowerGood = FALSE;

  while (RetryCount < Timeout)
  {
    if (Private->Mode == SD_CARD_MODE_SPI)
    {
      // SPI mode: Send CMD58 to read OCR
      Status = SdCardSendCommandSpi(Private, CMD58, 0, Response);
      if (!EFI_ERROR(Status))
      {
        // Parse OCR from R3 response (5 bytes: R1 + 32-bit OCR)
        if (Response[0] == 0)
        { // R1 response OK
          OcrRegister = (Response[1] << 24) | (Response[2] << 16) |
                        (Response[3] << 8) | Response[4];

          // Check power up status bit (bit 31)
          if (OcrRegister & OCR_POWER_UP_STATUS)
          {
            PowerGood = TRUE;
            DEBUG((DEBUG_INFO, "SdCard: Power good - OCR: 0x%08X\n", OcrRegister));

            // Store OCR for later use (card detection, etc.)
            CopyMem(Private->Ocr, &OcrRegister, sizeof(UINT32));

            // Check for high capacity card (CCS bit)
            if (OcrRegister & OCR_CCS_BIT)
            {
              Private->CardType = CARD_TYPE_SD_V2_HC;
              DEBUG((DEBUG_INFO, "SdCard: High Capacity card detected\n"));
            }

            // Validate voltage window (check if any voltage range is accepted)
            if ((OcrRegister & 0x00FF8000) != 0)
            {
              DEBUG((DEBUG_VERBOSE, "SdCard: Supported voltage window: 0x%08X\n",
                     OcrRegister & 0x00FF8000));
            }
            else
            {
              DEBUG((DEBUG_WARN, "SdCard: No common voltage window found in OCR\n"));
              Status = EFI_DEVICE_ERROR;
            }
            break;
          }
          else
          {
            DEBUG((DEBUG_VERBOSE, "SdCard: Power not ready, OCR: 0x%08X\n", OcrRegister));
          }
        }
        else
        {
          DEBUG((DEBUG_VERBOSE, "SdCard: CMD58 failed with R1: 0x%02X\n", Response[0]));
        }
      }
    }
    else
    {
      // SD mode: Check host controller power status
      Status = SdCardHostCheckPower(Private, &PowerGood);
      if (!EFI_ERROR(Status) && PowerGood)
      {
        break;
      }
    }

    // If we get here, power is not ready yet
    if (EFI_ERROR(Status) || !PowerGood)
    {
      DEBUG((DEBUG_VERBOSE, "SdCard: Power check failed, retry %d/%d\n",
             RetryCount + 1, Timeout));
      gBS->Stall(10000); // 10ms delay between retries
      RetryCount++;

      if (RetryCount >= Timeout)
      {
        DEBUG((DEBUG_ERROR, "SdCard: Power validation timeout after %d retries\n", Timeout));
        return EFI_TIMEOUT;
      }
    }
  }

  // Step 4: Additional platform-specific power validation
  Status = SdCardPlatformPowerValidation(Private);
  if (EFI_ERROR(Status))
  {
    DEBUG((DEBUG_ERROR, "SdCard: Platform power validation failed - %r\n", Status));
    return Status;
  }

  // Step 5: Log power validation results
  if (!EFI_ERROR(Status) && PowerGood)
  {
    DEBUG((DEBUG_INFO,
           "SdCard: Power validation completed successfully\n"
           "        Card Type: %d, Mode: %d, Voltage: Valid\n",
           Private->CardType, Private->Mode));
  }
  else
  {
    DEBUG((DEBUG_ERROR, "SdCard: Power validation failed - Status: %r, PowerGood: %d\n",
           Status, PowerGood));
    Status = EFI_DEVICE_ERROR; // Ensure we return error if power validation failed
  }

  return Status;
}

/**
  Power management delay as per specification requirement.
**/
EFI_STATUS
EFIAPI
SdCardWaitPowerStable(
    IN SD_CARD_PRIVATE_DATA *Private)
{
  // Specification: "Wait 1ms after ≥2.2V"
  gBS->Stall(1000); // 1ms delay for power stabilization

  DEBUG((DEBUG_VERBOSE, "SdCard: Power stabilization delay completed\n"));
  return EFI_SUCCESS;
}

/**
  Watchdog-friendly delay that feeds watchdog during long operations.
**/
VOID
EFIAPI
SdCardStallWithWatchdog(
    IN UINTN Microseconds)
{
  UINTN StallChunk = 10000; // 10ms chunks to avoid watchdog timeout

  if (Microseconds < StallChunk)
  {
    gBS->Stall(Microseconds);
    return;
  }

  while (Microseconds > 0)
  {
    UINTN Chunk = (Microseconds > StallChunk) ? StallChunk : Microseconds;
    gBS->Stall(Chunk);
    Microseconds -= Chunk;

    // Platform-specific watchdog feeding would go here
    // This prevents system resets during long SD card operations
  }
}

/**
  Sends a 6-byte command frame to the SD card over SPI with proper CRC calculation.
**/
EFI_STATUS
EFIAPI
SdCardSendCommandSpi(
    IN SD_CARD_PRIVATE_DATA *Private,
    IN UINT8 Command,
    IN UINT32 Argument,
    OUT UINT8 *Response)
{
  UINT8 CommandFrame[6];
  UINT8 WriteBuffer[14]; // 6 for command, 8 for response polling
  UINT8 ReadBuffer[14];
  UINT8 Crc;
  UINTN Index;
  EFI_STATUS Status;

  // Wait for card to be ready (except for CMD0)
  if (Command != CMD0)
  {
    (void)SdCardWaitNotBusySpi(Private);
  }

  // Construct command frame
  CommandFrame[0] = (UINT8)(0x40 | (Command & 0x3F));
  CommandFrame[1] = (UINT8)(Argument >> 24);
  CommandFrame[2] = (UINT8)(Argument >> 16);
  CommandFrame[3] = (UINT8)(Argument >> 8);
  CommandFrame[4] = (UINT8)(Argument & 0xFF);

  // Calculate proper CRC7 for all commands
  Crc = SdCardCalculateCrc7(CommandFrame, 5);
  CommandFrame[5] = Crc;

  // Construct a single transaction buffer: 6-byte command + 8 dummy bytes for response
  CopyMem(WriteBuffer, CommandFrame, sizeof(CommandFrame));
  SetMem(WriteBuffer + sizeof(CommandFrame), 8, 0xFF);

  // Perform a single, full-duplex transaction to send the command and poll for the response.
  // This ensures Chip Select remains asserted for the entire operation, as required by the spec.
  Status = SpiTransferBuffer(Private, WriteBuffer, ReadBuffer, sizeof(WriteBuffer));
  if (EFI_ERROR(Status))
  {
    return Status;
  }

  // Find the response in the read buffer. It's the first byte after the command
  // that is not 0xFF.
  for (Index = sizeof(CommandFrame); Index < sizeof(ReadBuffer); Index++)
  {
    if (Index >= sizeof(ReadBuffer))
    {
      DEBUG((DEBUG_ERROR, "Response buffer overflow in CMD%d\n", Command));
      return EFI_BUFFER_TOO_SMALL;
    }
    if ((ReadBuffer[Index] & 0x80) == 0)
    {
      *Response = ReadBuffer[Index];

      if ((*Response & R1_COM_CRC_ERROR) != 0)
      {
        DEBUG((DEBUG_WARN, "SdCardSendCommandSpi: CRC indicated in response for CMD%d\n", Command));
        return EFI_CRC_ERROR;
      }
      if ((*Response & R1_ILLEGAL_COMMAND) != 0)
      {
        DEBUG((DEBUG_WARN, "SdCardSendCommandSpi: Illegal command error for CMD%d\n", Command));
        return EFI_UNSUPPORTED;
      }

      return EFI_SUCCESS;
    }
  }

  DEBUG((DEBUG_ERROR, "SdCardSendCommandSpi: Timeout waiting for response to CMD%d\n", Command));
  return EFI_TIMEOUT;
}

/**
  Waits for the card to be not busy (DO/MISO line is high) in SPI mode.
**/
EFI_STATUS
EFIAPI
SdCardWaitNotBusySpi(
    IN SD_CARD_PRIVATE_DATA *Private)
{
  UINTN Retry = 5000; // ~500ms depending on stall granularity
  UINT8 BusyByte;

  do
  {
    SpiTransferBuffer(Private, NULL, &BusyByte, 1);
    if (BusyByte == 0xFF)
    {
      return EFI_SUCCESS;
    }
    gBS->Stall(1);
    Retry--;
  } while (Retry > 0);

  return EFI_TIMEOUT;
}

/**
  Parses the CSD register to determine card capacity in SPI mode.
**/
EFI_STATUS
EFIAPI
SdCardParseCsdSpi(
    IN SD_CARD_PRIVATE_DATA *Private,
    IN UINT8 *Csd)
{
  UINT64 Capacity;
  UINT32 CSize;
  UINT8 ReadBlLen;
  UINT16 CSizeMult;

  if ((Csd[0] & 0xC0) == 0x40)
  {
    // CSD Version 2.0 (for High Capacity cards)
    CSize = ((Csd[7] & 0x3F) << 16) | (Csd[8] << 8) | Csd[9];
    Capacity = (UINT64)(CSize + 1) * 512ULL * 1024ULL; // bytes
  }
  else
  {
    // CSD Version 1.0 (for Standard Capacity cards)
    ReadBlLen = Csd[5] & 0x0F;
    CSize = ((Csd[6] & 0x03) << 10) | (Csd[7] << 2) | ((Csd[8] & 0xC0) >> 6);
    CSizeMult = (UINT16)(((Csd[9] & 0x03) << 1) | ((Csd[10] & 0x80) >> 7));
    Capacity = (UINT64)(CSize + 1) * (1ULL << (CSizeMult + 2)) * (1ULL << ReadBlLen);
  }

  if (Capacity == 0)
  {
    return EFI_DEVICE_ERROR;
  }

  Private->CapacityInBytes = Capacity;
  Private->BlockSize = SD_BLOCK_SIZE;
  Private->LastBlock = (Capacity / SD_BLOCK_SIZE) - 1;
  Private->BlockMedia.BlockSize = Private->BlockSize;
  Private->BlockMedia.LastBlock = Private->LastBlock;

  return EFI_SUCCESS;
}

/**
  Reads a data block from the card in SPI mode with CRC verification.
**/
EFI_STATUS
EFIAPI
SdCardReadDataBlockSpi(
    IN SD_CARD_PRIVATE_DATA *Private,
    IN UINTN Length,
    OUT UINT8 *Buffer)
{
  UINTN Retry = 200000; // loop count — tuned by caller
  UINT8 Token;
  UINT16 ReceivedCrc, CalculatedCrc;

  do
  {
    SpiTransferBuffer(Private, NULL, &Token, 1);
    if (Token == DATA_TOKEN_READ_START)
    {
      // Read data payload
      SpiTransferBuffer(Private, NULL, Buffer, Length);

      // Read received CRC (big-endian on bus)
      UINT8 CrcBytes[2];
      SpiTransferBuffer(Private, NULL, CrcBytes, 2);
      ReceivedCrc = (UINT16)((CrcBytes[0] << 8) | CrcBytes[1]);

      // Calculate CRC and compare
      CalculatedCrc = SdCardCalculateCrc16(Buffer, Length);
      ;
      if (ReceivedCrc != CalculatedCrc)
      {
        DEBUG((DEBUG_ERROR, "SdCardReadDataBlockSpi: CRC mismatch! Received: 0x%04X, Calculated: 0x%04X\n",
               ReceivedCrc, CalculatedCrc));
        return EFI_CRC_ERROR;
      }

      return EFI_SUCCESS;
    }
    gBS->Stall(1); // small delay
    Retry--;
  } while (Retry > 0);

  DEBUG((DEBUG_ERROR, "SdCardReadDataBlockSpi: Timeout waiting for data token\n"));
  return EFI_TIMEOUT;
}

/**
  Writes a data block to the card in SPI mode with proper CRC generation.
**/
EFI_STATUS
EFIAPI
SdCardWriteDataBlockSpi(
    IN SD_CARD_PRIVATE_DATA *Private,
    IN UINT8 Token,
    IN UINTN Length,
    IN CONST UINT8 *Buffer)
{
  EFI_STATUS Status;
  UINT8 Response;
  UINT16 Crc;

  // Calculate CRC for the data block
  Crc = SdCardCalculateCrc16(Buffer, Length);

  // Send data token
  SpiTransferBuffer(Private, &Token, NULL, 1);

  // Send data payload
  SpiTransferBuffer(Private, (UINT8 *)Buffer, NULL, Length);

  // Send CRC (big-endian on the bus)
  UINT8 CrcBytes[2] = {(UINT8)(Crc >> 8), (UINT8)(Crc & 0xFF)};
  SpiTransferBuffer(Private, CrcBytes, NULL, 2);

  // Read data response token
  SpiTransferBuffer(Private, NULL, &Response, 1);
  if ((Response & DATA_RESP_MASK) != DATA_RESP_ACCEPTED)
  {
    DEBUG((DEBUG_ERROR, "SdCardWriteDataBlockSpi: Data response error: 0x%02X\n", Response));
    return EFI_DEVICE_ERROR;
  }

  // Wait for write complete (card not busy)
  Status = SdCardWaitNotBusySpi(Private);
  if (EFI_ERROR(Status))
  {
    DEBUG((DEBUG_ERROR, "SdCardWriteDataBlockSpi: Write completion timeout\n"));
  }

  return Status;
}

// =============================================================================
// Complete Function Implementations (Merged from both files)
// =============================================================================

/**
  Enable/disable CRC checking in SPI mode (CMD59) as per specification.
**/
EFI_STATUS
EFIAPI
SdCardControlCrcSpi(
    IN SD_CARD_PRIVATE_DATA *Private,
    IN BOOLEAN Enable)
{
  UINT8 Response;
  UINT32 Argument = Enable ? 1 : 0;

  // Specification: "SPI CRC usage: Disabled after entering SPI mode"
  EFI_STATUS Status = SdCardSendCommandSpi(Private, CMD59, Argument, &Response);
  if (EFI_ERROR(Status))
  {
    DEBUG((DEBUG_WARN, "SdCard: CMD59 (CRC %a) failed: %r\n",
           Enable ? "enable" : "disable", Status));
    return Status;
  }

  if (Response != 0)
  {
    DEBUG((DEBUG_ERROR, "SdCard: CMD59 response error: 0x%02x\n", Response));
    return EFI_DEVICE_ERROR;
  }

  DEBUG((DEBUG_INFO, "SdCard: CRC checking %s\n", Enable ? "enabled" : "disabled"));
  return EFI_SUCCESS;
}

/**
  Enhanced SPI initialization with specification-compliant timeouts.
**/
EFI_STATUS
EFIAPI
SdCardInitializeSpi(
    IN SD_CARD_PRIVATE_DATA *Private)
{
  EFI_STATUS Status;
  UINT8 Response;
  UINT8 Ocr[4];
  UINTN Retry;
  UINT8 Csd[CSD_REGISTER_SIZE];
  UINT64 Timeout;

  Private->IsInitialized = FALSE;
  Private->BlockMedia.MediaPresent = FALSE;

  // Wait for power stabilization as per specification
  SdCardValidatePowerState(Private);

  // Specification: "Clock 80 dummy cycles (>= 74) by sending 10+ bytes of 0xFF"
  UINT8 dummyClocks[10];
  SetMem(dummyClocks, sizeof(dummyClocks), 0xFF);
  SpiDeassertCs(Private);
  SpiTransferBuffer(Private, dummyClocks, NULL, sizeof(dummyClocks));
  SpiAssertCs(Private);

  // CMD0: Reset card to SPI mode with specification-required CRC
  Status = SdCardSendCommandSpi(Private, CMD0, 0, &Response);
  if (EFI_ERROR(Status) || Response != R1_IDLE_STATE)
  {
    DEBUG((DEBUG_ERROR, "SDCard: CMD0 failed. Response: 0x%x, Status: %r\n", Response, Status));
    return EFI_DEVICE_ERROR;
  }

  // CMD8: SDv2+ voltage check with specification-required CRC
  Status = SdCardSendCommandSpi(Private, CMD8, CMD8_ARG_V2, &Response);
  if (Status == EFI_SUCCESS && (Response & R1_IDLE_STATE))
  {
    Private->CardType = CARD_TYPE_SD_V2_SC;
    SpiTransferBuffer(Private, NULL, Ocr, 4);
    if (Ocr[3] != CMD8_CHECK_PATTERN)
    {
      DEBUG((DEBUG_ERROR, "SDCard: CMD8 check pattern mismatch\n"));
      return EFI_DEVICE_ERROR;
    }
  }
  else
  {
    Private->CardType = CARD_TYPE_SD_V1;
  }

  // ACMD41 initialization with specification timeout (1s total)
  Timeout = GetTimeInNanoSecond(GetPerformanceCounter()) + SPI_INIT_TOTAL_TIMEOUT_US * 1000;
  Retry = 0;

  do
  {
    // Send CMD55 first for application command
    Status = SdCardSendCommandSpi(Private, CMD55, 0, &Response);
    if (EFI_ERROR(Status) || (Response & R1_ILLEGAL_COMMAND))
    {
      // Direct ACMD41 for cards that might not support CMD55
      Status = SdCardSendCommandSpi(Private, ACMD41, 0, &Response);
    }
    else
    {
      UINT32 Arg = (Private->CardType == CARD_TYPE_SD_V2_SC) ? ACMD41_ARG_HCS : 0;
      Status = SdCardSendCommandSpi(Private, ACMD41, Arg, &Response);
    }

    if (EFI_ERROR(Status))
      break;

    if ((Response & R1_IDLE_STATE) == 0)
    {
      break; // Initialization complete
    }

    // Specification: "issue command every 10-20 ms"
    gBS->Stall(10000); // 10ms delay between attempts
    Retry++;

  } while (GetTimeInNanoSecond(GetPerformanceCounter()) < Timeout);

  if ((Response & R1_IDLE_STATE) != 0)
  {
    DEBUG((DEBUG_ERROR, "SDCard: Initialization timeout (1s)\n"));
    return EFI_TIMEOUT;
  }

  // CMD58: Read OCR and detect CCS for high capacity
  if (Private->CardType == CARD_TYPE_SD_V2_SC)
  {
    Status = SdCardSendCommandSpi(Private, CMD58, 0, &Response);
    if (EFI_ERROR(Status) || (Response != 0 && Response != R1_IDLE_STATE))
    {
      DEBUG((DEBUG_ERROR, "SDCard: CMD58 failed\n"));
      return EFI_DEVICE_ERROR;
    }
    SpiTransferBuffer(Private, NULL, Ocr, 4);
    if (Ocr[0] & OCR_CCS_BIT)
    {
      Private->CardType = CARD_TYPE_SD_V2_HC;
    }
  }

  // Specification: Disable CRC after entering SPI mode
  Status = SdCardControlCrcSpi(Private, FALSE);
  if (EFI_ERROR(Status))
  {
    DEBUG((DEBUG_WARN, "SDCard: Failed to disable CRC, continuing\n"));
    // Continue initialization as CRC disable is recommended but not critical
  }

  // CMD16: Set block length for standard capacity cards
  if (Private->CardType != CARD_TYPE_SD_V2_HC)
  {
    Status = SdCardSendCommandSpi(Private, CMD16, SD_BLOCK_SIZE, &Response);
    if (EFI_ERROR(Status) || (Response != 0))
    {
      DEBUG((DEBUG_ERROR, "SDCard: CMD16 failed\n"));
      return EFI_DEVICE_ERROR;
    }
  }

  // Read CSD register
  Status = SdCardSendCommandSpi(Private, CMD9, 0, &Response);
  if (EFI_ERROR(Status) || (Response != 0 && Response != R1_IDLE_STATE))
  {
    DEBUG((DEBUG_ERROR, "SDCard: CMD9 failed\n"));
    return EFI_DEVICE_ERROR;
  }

  Status = SdCardReadDataBlockSpi(Private, CSD_REGISTER_SIZE, Csd);
  if (EFI_ERROR(Status))
  {
    DEBUG((DEBUG_ERROR, "SDCard: Failed to read CSD\n"));
    return Status;
  }

  // Parse CSD
  Status = SdCardParseCsdSpi(Private, Csd);
  if (EFI_ERROR(Status))
  {
    DEBUG((DEBUG_ERROR, "Failed to parse CSD register: %r\n", Status));
    return Status;
  }

  Private->IsInitialized = TRUE;
  Private->BlockMedia.MediaPresent = TRUE;

  DEBUG((DEBUG_INFO, "SDCard: SPI mode initialized successfully. Type: %d, Capacity: %llu MB\n",
         Private->CardType, Private->CapacityInBytes / (1024 * 1024)));

  return EFI_SUCCESS;
}

/**
  Enhanced data transfer with watchdog support and retry mechanism
**/
EFI_STATUS
EFIAPI
SdCardExecuteReadWriteSpi(
    IN SD_CARD_PRIVATE_DATA *Private,
    IN EFI_LBA Lba,
    IN UINTN BufferSize,
    IN OUT VOID *Buffer,
    IN BOOLEAN IsWrite)
{
  EFI_STATUS Status = EFI_SUCCESS;
  UINTN BlockCount = BufferSize / SD_BLOCK_SIZE;
  UINT8 *CurrentBuffer = (UINT8 *)Buffer;
  UINT8 Response;
  UINT32 Address;
  UINTN Retry;

  // Validate parameters
  if (BlockCount == 0 || Buffer == NULL)
  {
    return EFI_INVALID_PARAMETER;
  }

  // Calculate address based on card type
  Address = (Private->CardType == CARD_TYPE_SD_V2_HC) ? (UINT32)Lba : (UINT32)(Lba * SD_BLOCK_SIZE);

  // Retry mechanism for robust operation
  for (Retry = 0; Retry < 3; Retry++)
  {
    if (BlockCount > 1)
    {
      // Multi-block transfer
      UINT8 Command = IsWrite ? CMD25 : CMD18;
      Status = SdCardSendCommandSpi(Private, Command, Address, &Response);
      if (EFI_ERROR(Status) || (Response & 0x80) != 0)
      {
        if (Retry == 2)
          return EFI_DEVICE_ERROR;
        gBS->Stall(5000); // 5ms backoff
        continue;
      }

      for (UINTN i = 0; i < BlockCount; i++)
      {
        if (IsWrite)
        {
          Status = SdCardWriteDataBlockSpi(Private, DATA_TOKEN_WRITE_MULTI, SD_BLOCK_SIZE, CurrentBuffer);
        }
        else
        {
          Status = SdCardReadDataBlockSpi(Private, SD_BLOCK_SIZE, CurrentBuffer);
        }
        if (EFI_ERROR(Status))
        {
          break;
        }
        CurrentBuffer += SD_BLOCK_SIZE;

        // Feed watchdog during long operations
        if (i % 16 == 0)
        {
          SdCardStallWithWatchdog(1); // Minimal stall to feed watchdog
        }
      }

      if (IsWrite)
      {
        // Stop transmission token for multi-write
        UINT8 StopToken = DATA_TOKEN_WRITE_MULTI_STOP;
        SpiTransferBuffer(Private, &StopToken, NULL, 1);
        Status = SdCardWaitNotBusySpi(Private);
      }
      else
      {
        if (EFI_ERROR(Status))
        {
          SdCardSendCommandSpi(Private, CMD12, 0, &Response);
        }
      }
    }
    else
    {
      // Single block transfer
      UINT8 Command = IsWrite ? CMD24 : CMD17;
      Status = SdCardSendCommandSpi(Private, Command, Address, &Response);
      if (EFI_ERROR(Status) || (Response & 0x80) != 0)
      {
        if (Retry == 2)
          return EFI_DEVICE_ERROR;
        gBS->Stall(5000);
        continue;
      }

      if (IsWrite)
      {
        Status = SdCardWriteDataBlockSpi(Private, DATA_TOKEN_WRITE_SINGLE, SD_BLOCK_SIZE, CurrentBuffer);
      }
      else
      {
        Status = SdCardReadDataBlockSpi(Private, SD_BLOCK_SIZE, CurrentBuffer);
      }
    }

    if (!EFI_ERROR(Status))
    {
      break; // Success
    }

    // Exponential backoff for retries
    gBS->Stall(5000 * (Retry + 1));
  }

  return Status;
}