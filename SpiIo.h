#ifndef SPI_IO_H_
#define SPI_IO_H_

#include "SdCardDxe.h"
#include "SdCardCommon.h"
#include "SpiLib.h"

// SPI-Mode SD/MMC Commands - based on specs.json
#define CMD0 0    // GO_IDLE_STATE
#define CMD1 1    // SEND_OP_COND (for MMC)
#define CMD8 8    // SEND_IF_COND
#define CMD9 9    // SEND_CSD
#define CMD10 10  // SEND_CID
#define CMD12 12  // STOP_TRANSMISSION
#define CMD16 16  // SET_BLOCKLEN
#define CMD17 17  // READ_SINGLE_BLOCK
#define CMD18 18  // READ_MULTIPLE_BLOCK
#define CMD24 24  // WRITE_BLOCK
#define CMD25 25  // WRITE_MULTIPLE_BLOCK
#define CMD55 55  // APP_CMD
#define CMD58 58  // READ_OCR
#define ACMD23 23 // SET_WR_BLOCK_ERASE_COUNT (for SD)
#define ACMD41 41 // APP_SEND_OP_COND (for SD)
#define CMD59 59  // CRC_ON_OFF

// Command Arguments
#define CMD8_ARG_V2 0x000001AA    // Argument for CMD8 for v2 cards
#define CMD8_CHECK_PATTERN 0xAA   // Expected check pattern in R7 response
#define ACMD41_ARG_HCS 0x40000000 // HCS bit for ACMD41

// R1 Response Flags
#define R1_IDLE_STATE (1 << 0)
#define R1_ERASE_RESET (1 << 1)
#define R1_ILLEGAL_COMMAND (1 << 2)
#define R1_COM_CRC_ERROR (1 << 3)
#define R1_ERASE_SEQ_ERROR (1 << 4)
#define R1_ADDRESS_ERROR (1 << 5)
#define R1_PARAMETER_ERROR (1 << 6)

// OCR Register Bits
#define OCR_POWER_UP_STATUS BIT31 // Power up status

// Data Tokens
#define DATA_TOKEN_READ_START 0xFE
#define DATA_TOKEN_WRITE_SINGLE 0xFE
#define DATA_TOKEN_WRITE_MULTI 0xFC
#define DATA_TOKEN_WRITE_MULTI_STOP 0xFD

// Data Response Packet (after a write)
#define DATA_RESP_MASK 0x1F
#define DATA_RESP_ACCEPTED 0x05
#define DATA_RESP_CRC_ERROR 0x0B
#define DATA_RESP_WRITE_ERROR 0x0D

// Card Types
#define CARD_TYPE_SD_V1 0
#define CARD_TYPE_SD_V2_SC 1 // Standard Capacity
#define CARD_TYPE_SD_V2_HC 2 // High Capacity

// Misc Constants
#define SD_BLOCK_SIZE 512
#define CSD_REGISTER_SIZE 16
#define CID_REGISTER_SIZE 16

// Maximum SPI clock frequency during initialization (400 kHz)
#define SPI_INIT_CLOCK_HZ 400000
#define SPI_MAX_CLOCK_HZ 25000000

// Timeout values (in microseconds)
#define SPI_NCR_TIMEOUT_US 8000           // 8ms for NCR response
#define SPI_INIT_TOTAL_TIMEOUT_US 1000000 // 1s total initialization
#define SPI_WRITE_BUSY_TIMEOUT_US 600000  // 600ms max per block write
#define CMD_TIMEOUT_US 100000
#define READ_TIMEOUT_US 300000
#define WRITE_TIMEOUT_US 600000

// Maximum retries for waiting operations
#define MAX_WAIT_RETRIES 1000000

// Function Prototypes

// Core SPI functions
EFI_STATUS EFIAPI
SdCardSendCommandSpi(SD_CARD_PRIVATE_DATA *Private, UINT8 Command, UINT32 Argument, UINT8 *Response);
EFI_STATUS EFIAPI SdCardWaitNotBusySpi(SD_CARD_PRIVATE_DATA *Private);
EFI_STATUS EFIAPI SdCardReadDataBlockSpi(SD_CARD_PRIVATE_DATA *Private, UINTN Length, UINT8 *Buffer);
EFI_STATUS EFIAPI SdCardWriteDataBlockSpi(SD_CARD_PRIVATE_DATA *Private, UINT8 Token, UINTN Length, CONST UINT8 *Buffer);

// Initialization and control functions
EFI_STATUS EFIAPI SdCardParseCsdSpi(SD_CARD_PRIVATE_DATA *Private, UINT8 *Csd);
EFI_STATUS EFIAPI SdCardInitializeSpi(SD_CARD_PRIVATE_DATA *Private);
EFI_STATUS EFIAPI SdCardControlCrcSpi(IN SD_CARD_PRIVATE_DATA *Private, IN BOOLEAN Enable);

// CRC calculation functions (stubs - need implementation)
UINT8 EFIAPI SdCardCalculateCrc7(IN CONST UINT8 *Data, IN UINTN Length);
UINT16 EFIAPI SdCardCalculateCrc16(IN CONST UINT8 *Data, IN UINTN Length);

// Watchdog support
VOID EFIAPI SdCardStallWithWatchdog(IN UINTN Microseconds);

// Main read/write function
EFI_STATUS EFIAPI SdCardExecuteReadWriteSpi(
    IN SD_CARD_PRIVATE_DATA *Private,
    IN EFI_LBA Lba,
    IN UINTN BufferSize,
    IN OUT VOID *Buffer,
    IN BOOLEAN IsWrite);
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
    IN SD_CARD_PRIVATE_DATA *Private);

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
    OUT UINT32 *Ocr);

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
    OUT BOOLEAN *PowerGood);

/**
  Platform-specific power validation

  @param[in]  Private   Pointer to the SD card private data structure

  @retval     EFI_SUCCESS          Platform power validation passed
  @retval     EFI_DEVICE_ERROR     Platform power validation failed
**/
EFI_STATUS
EFIAPI
SdCardPlatformPowerValidation(
    IN SD_CARD_PRIVATE_DATA *Private);

/**
  Get current time in milliseconds

  @return     Current time in milliseconds
**/
UINT64
EFIAPI
GetTimeInMs(
    VOID);

/**
  Wait for power stabilization with enhanced timing
  Implements SD Physical Layer Specification v3.0 requirements

  @param[in]  Private   Pointer to the SD card private data structure
**/
EFI_STATUS
    EFIAPI
    SdCardWaitPowerStable(
        IN SD_CARD_PRIVATE_DATA *Private);

#endif // SPI_IO_H_