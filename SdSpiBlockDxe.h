/** @file
  Pure UEFI PI 1.8 SPI-Mode SD/MMC Block Driver internal header (v3.0.0).

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef SD_SPI_BLOCK_DXE_H_
#define SD_SPI_BLOCK_DXE_H_

#include <Uefi.h>
#include <Protocol/BlockIo.h>
#include <Protocol/BlockIo2.h>
#include <Protocol/ComponentName2.h>
#include <Protocol/DevicePath.h>
#include <Protocol/DriverBinding.h>
#include <Protocol/SpiConfiguration.h>
#include <Protocol/SpiHc.h>
#include <Library/BaseLib.h>
#include "ConfigOverride/ConfigParser.h"

//
// SD/MMC SPI Commands
//
#define SD_CMD0    0   // GO_IDLE_STATE
#define SD_CMD1    1   // SEND_OP_COND (MMC)
#define SD_CMD8    8   // SEND_IF_COND
#define SD_CMD9    9   // SEND_CSD
#define SD_CMD12   12  // STOP_TRANSMISSION
#define SD_CMD13   13  // SEND_STATUS
#define SD_CMD16   16  // SET_BLOCKLEN
#define SD_CMD17   17  // READ_SINGLE_BLOCK
#define SD_CMD18   18  // READ_MULTIPLE_BLOCK
#define SD_CMD24   24  // WRITE_BLOCK
#define SD_CMD25   25  // WRITE_MULTIPLE_BLOCK
#define SD_CMD55   55  // APP_CMD
#define SD_CMD58   58  // READ_OCR
#define SD_CMD59   59  // CRC_ON_OFF
#define SD_ACMD41  41  // SD_SEND_OP_COND

//
// SD Command Arguments & OCR Bits
//
#define SD_CMD8_ARG_V2         0x000001AAU
#define SD_CMD8_CHECK_PATTERN  0xAAU
#define SD_ACMD41_ARG_HCS      0x40000000U
#define SD_OCR_BYTE0_CCS       BIT6  // Bit 30 of big-endian 32-bit OCR

//
// R1 Response Flags
//
#define SD_R1_IDLE_STATE       BIT0
#define SD_R1_ERASE_RESET      BIT1
#define SD_R1_ILLEGAL_COMMAND  BIT2
#define SD_R1_COM_CRC_ERROR    BIT3
#define SD_R1_ERASE_SEQ_ERROR  BIT4
#define SD_R1_ADDRESS_ERROR    BIT5
#define SD_R1_PARAMETER_ERROR  BIT6

//
// Data Tokens & Responses
//
#define SD_DATA_TOKEN_READ_START       0xFEU
#define SD_DATA_TOKEN_WRITE_SINGLE     0xFEU
#define SD_DATA_TOKEN_WRITE_MULTI      0xFCU
#define SD_DATA_TOKEN_WRITE_MULTI_STOP 0xFDU

#define SD_DATA_RESP_MASK              0x1FU
#define SD_DATA_RESP_ACCEPTED          0x05U
#define SD_DATA_RESP_CRC_ERROR         0x0BU
#define SD_DATA_RESP_WRITE_ERROR       0x0DU

//
// Geometry & Clock Constants
//
#define SD_BLOCK_SIZE         512U
#define SD_CSD_REGISTER_SIZE  16U
#define SD_SPI_INIT_CLOCK_HZ  400000U
#define SD_SPI_MAX_CLOCK_HZ   25000000U

typedef enum {
  CardTypeUnknown = 0,
  CardTypeMmc,
  CardTypeSdV1,
  CardTypeSdV2Sc,
  CardTypeSdV2Hc
} SD_SPI_CARD_TYPE;

#define SPI_BLOCK_PRIVATE_DATA_SIGNATURE  SIGNATURE_32 ('s', 'p', 'b', 'd')

#define SPI_BLOCK_PRIVATE_DATA_FROM_BLOCK_IO(a) \
  CR (a, SPI_BLOCK_PRIVATE_DATA, BlockIo, SPI_BLOCK_PRIVATE_DATA_SIGNATURE)

#define SPI_BLOCK_PRIVATE_DATA_FROM_BLOCK_IO2(a) \
  CR (a, SPI_BLOCK_PRIVATE_DATA, BlockIo2, SPI_BLOCK_PRIVATE_DATA_SIGNATURE)

typedef struct _SPI_BLOCK_PRIVATE_DATA {
  UINT32                       Signature;
  EFI_DRIVER_BINDING_PROTOCOL  *DriverBinding;
  EFI_HANDLE                   Handle;
  EFI_HANDLE                   ControllerHandle;
  EFI_DEVICE_PATH_PROTOCOL     *DevicePath;

  // PI 1.8 SPI Host Controller & Peripheral Descriptor
  EFI_SPI_HC_PROTOCOL          *SpiHc;
  CONST EFI_SPI_PERIPHERAL     *SpiPeripheral;
  UINT8                        PeripheralIndex;

  // Effective tuning (defaults or optional SdMmcConfig.ini)
  UINT32                       MaxClockHz;
  UINT32                       PowerOnDelayMs;
  UINT32                       CsDelayUs;
  BOOLEAN                      ForceCrcCheck;

  // Card state & geometry
  SD_SPI_CARD_TYPE             CardType;
  BOOLEAN                      IsInitialized;
  UINT8                        Csd[SD_CSD_REGISTER_SIZE];
  UINT64                       CapacityInBytes;
  UINT32                       BlockSize;
  EFI_LBA                      LastBlock;

  // Produced UEFI Block I/O protocols
  EFI_BLOCK_IO_PROTOCOL        BlockIo;
  EFI_BLOCK_IO2_PROTOCOL       BlockIo2;
  EFI_BLOCK_IO_MEDIA           BlockMedia;
} SPI_BLOCK_PRIVATE_DATA;

extern EFI_COMPONENT_NAME2_PROTOCOL  gSpiBlockComponentName2;
extern EFI_DRIVER_BINDING_PROTOCOL   gSpiBlockDriverBinding;

EFI_DEVICE_PATH_PROTOCOL *
EFIAPI
CreateSpiSdDevicePath (
  IN EFI_DEVICE_PATH_PROTOCOL  *ParentDevicePath,
  IN UINT8                     PeripheralIndex
  );

EFI_STATUS
EFIAPI
ParseCsdRegister (
  IN OUT SPI_BLOCK_PRIVATE_DATA  *Private,
  IN     CONST UINT8             *Csd
  );

#endif // SD_SPI_BLOCK_DXE_H_
