/** @file
  SD-over-SPI card initialization and block read/write execution declarations.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef SD_SPI_DEVICE_H_
#define SD_SPI_DEVICE_H_

#include "SdSpiBlockDxe.h"

EFI_STATUS
EFIAPI
SpiBlockInitialize (
  IN OUT SPI_BLOCK_PRIVATE_DATA  *Private
  );

EFI_STATUS
EFIAPI
SpiExecuteReadWrite (
  IN     SPI_BLOCK_PRIVATE_DATA  *Private,
  IN     EFI_LBA                 Lba,
  IN     UINTN                   BufferSize,
  IN OUT VOID                    *Buffer,
  IN     BOOLEAN                 IsWrite
  );

#endif // SD_SPI_DEVICE_H_
