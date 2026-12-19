/** @file
  PI 1.8 SPI Host Controller hardware wrapper declarations.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef SD_SPI_HW_H_
#define SD_SPI_HW_H_

#include "SdSpiBlockDxe.h"

EFI_STATUS
EFIAPI
SpiSetClockFrequency (
  IN SPI_BLOCK_PRIVATE_DATA  *Private,
  IN UINT32                  FrequencyHz
  );

EFI_STATUS
EFIAPI
SpiAssertCs (
  IN SPI_BLOCK_PRIVATE_DATA  *Private
  );

EFI_STATUS
EFIAPI
SpiDeassertCs (
  IN SPI_BLOCK_PRIVATE_DATA  *Private
  );

EFI_STATUS
EFIAPI
SpiTransfer (
  IN  SPI_BLOCK_PRIVATE_DATA  *Private,
  IN  CONST UINT8             *WriteBuffer OPTIONAL,
  OUT UINT8                   *ReadBuffer  OPTIONAL,
  IN  UINTN                   Length
  );

#endif // SD_SPI_HW_H_
