/** @file
  SD-over-SPI command and data-block transfer declarations.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef SD_SPI_COMMANDS_H_
#define SD_SPI_COMMANDS_H_

#include "SdSpiBlockDxe.h"

EFI_STATUS
EFIAPI
SpiWaitNotBusy (
  IN SPI_BLOCK_PRIVATE_DATA  *Private,
  IN UINTN                   TimeoutMs
  );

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
  );

EFI_STATUS
EFIAPI
SpiSendCommand (
  IN  SPI_BLOCK_PRIVATE_DATA  *Private,
  IN  UINT8                   Command,
  IN  UINT32                  Argument,
  OUT UINT8                   *R1Response
  );

EFI_STATUS
EFIAPI
SpiReadDataBlock (
  IN  SPI_BLOCK_PRIVATE_DATA  *Private,
  IN  UINTN                   Length,
  OUT UINT8                   *Buffer
  );

EFI_STATUS
EFIAPI
SpiWriteDataBlock (
  IN SPI_BLOCK_PRIVATE_DATA  *Private,
  IN UINT8                   Token,
  IN UINTN                   Length,
  IN CONST UINT8             *Buffer
  );

#endif // SD_SPI_COMMANDS_H_
