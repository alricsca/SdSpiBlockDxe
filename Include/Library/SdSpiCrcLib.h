/** @file
  SD CRC7 and CRC16 calculation library interface.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef SD_SPI_CRC_LIB_H_
#define SD_SPI_CRC_LIB_H_

#include <Base.h>

/**
  Calculates the SD command CRC7 byte (polynomial x^7 + x^3 + 1),
  shifted left by 1 bit with the stop bit (bit 0) set to 1.

  Known SD Physical Layer test vectors:
    CMD0  (40 00 00 00 00) -> 0x95
    CMD8  (48 00 00 01 AA) -> 0x87
    CMD17 (51 00 00 00 00) -> 0x55

  @param[in] Data    Pointer to the command bytes (typically 5 bytes).
  @param[in] Length  Number of bytes in Data.

  @return The 8-bit SD CRC7 + end bit byte.
**/
UINT8
EFIAPI
SdSpiCalculateCrc7 (
  IN CONST UINT8  *Data,
  IN UINTN        Length
  );

/**
  Calculates the SD data-block CRC16 (CRC-16-CCITT, polynomial x^16 + x^12 + x^5 + 1 = 0x1021).

  @param[in] Data    Pointer to the data block.
  @param[in] Length  Number of bytes in Data.

  @return The 16-bit CRC16 value.
**/
UINT16
EFIAPI
SdSpiCalculateCrc16 (
  IN CONST UINT8  *Data,
  IN UINTN        Length
  );

#endif // SD_SPI_CRC_LIB_H_
