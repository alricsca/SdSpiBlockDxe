/** @file
  SD CRC7 and CRC16 calculation library implementation.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Library/SdSpiCrcLib.h>

/**
  Calculates the SD command CRC7 byte (polynomial x^7 + x^3 + 1),
  shifted left by 1 bit with the stop bit (bit 0) set to 1.

  @param[in] Data    Pointer to the command bytes.
  @param[in] Length  Number of bytes in Data.

  @return The 8-bit SD CRC7 + end bit byte.
**/
UINT8
EFIAPI
SdSpiCalculateCrc7 (
  IN CONST UINT8  *Data,
  IN UINTN        Length
  )
{
  UINT8  Crc;
  UINT8  Byte;
  UINTN  Index;
  UINTN  Bit;

  if (Data == NULL) {
    return 0x01;
  }

  Crc = 0;
  for (Index = 0; Index < Length; Index++) {
    Byte = Data[Index];
    for (Bit = 0; Bit < 8; Bit++) {
      Crc <<= 1;
      if (((Byte ^ Crc) & 0x80) != 0) {
        Crc ^= 0x09;
      }
      Byte <<= 1;
    }
    Crc &= 0x7F;
  }

  return (UINT8)((Crc << 1) | 0x01);
}

/**
  Calculates the SD data-block CRC16 (CRC-16-CCITT, polynomial 0x1021).

  @param[in] Data    Pointer to the data block.
  @param[in] Length  Number of bytes in Data.

  @return The 16-bit CRC16 value.
**/
UINT16
EFIAPI
SdSpiCalculateCrc16 (
  IN CONST UINT8  *Data,
  IN UINTN        Length
  )
{
  UINT16  Crc;
  UINTN   Index;
  UINTN   Bit;

  if (Data == NULL) {
    return 0;
  }

  Crc = 0;
  for (Index = 0; Index < Length; Index++) {
    Crc ^= (UINT16)Data[Index] << 8;
    for (Bit = 0; Bit < 8; Bit++) {
      if ((Crc & 0x8000) != 0) {
        Crc = (UINT16)((Crc << 1) ^ 0x1021);
      } else {
        Crc = (UINT16)(Crc << 1);
      }
    }
  }

  return Crc;
}
