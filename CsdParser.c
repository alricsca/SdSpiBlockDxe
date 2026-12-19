/** @file
  SD/MMC CSD v1.0 & v2.0 register parser (capacity and write-protect bits).

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "SdSpiBlockDxe.h"
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>

EFI_STATUS
EFIAPI
ParseCsdRegister (
  IN OUT SPI_BLOCK_PRIVATE_DATA  *Private,
  IN     CONST UINT8             *Csd
  )
{
  UINT8   CsdStructure;
  UINT32  CSize;
  UINT8   ReadBlLen;
  UINT16  CSizeMult;
  UINT64  BlockCount;
  UINT64  BlockLen;
  UINT64  Capacity;

  if ((Private == NULL) || (Csd == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  CopyMem (Private->Csd, Csd, SD_CSD_REGISTER_SIZE);

  // PERM_WRITE_PROTECT (bit 13 -> Csd[14] bit 5) and TMP_WRITE_PROTECT (bit 12 -> Csd[14] bit 4)
  Private->BlockMedia.ReadOnly = ((Csd[14] & (BIT5 | BIT4)) != 0);

  CsdStructure = (UINT8)((Csd[0] & 0xC0U) >> 6);
  if (CsdStructure == 1) {
    // CSD Version 2.0 (SDHC / SDXC): C_SIZE is bits [69:48]
    CSize    = (((UINT32)(Csd[7] & 0x3FU)) << 16) | ((UINT32)Csd[8] << 8) | Csd[9];
    Capacity = ((UINT64)CSize + 1ULL) * 512ULL * 1024ULL;

    Private->CardType        = CardTypeSdV2Hc;
    Private->BlockSize       = SD_BLOCK_SIZE;
    Private->CapacityInBytes = Capacity;
    Private->LastBlock       = (Capacity / SD_BLOCK_SIZE) - 1;
    return EFI_SUCCESS;
  }

  if (CsdStructure == 0) {
    // CSD Version 1.0 (SDSC / Legacy MMC)
    ReadBlLen = Csd[5] & 0x0FU;
    if ((ReadBlLen < 9) || (ReadBlLen > 11)) {
      DEBUG ((DEBUG_ERROR, "SdSpi: Invalid CSD v1 READ_BL_LEN=%u\n", ReadBlLen));
      return EFI_DEVICE_ERROR;
    }

    CSize     = (((UINT32)(Csd[6] & 0x03U)) << 10) | ((UINT32)Csd[7] << 2) | ((Csd[8] & 0xC0U) >> 6);
    CSizeMult = (UINT16)((((UINT16)(Csd[9] & 0x03U)) << 1) | ((Csd[10] & 0x80U) >> 7));

    BlockLen   = LShiftU64 (1ULL, ReadBlLen);
    BlockCount = MultU64x64 ((UINT64)CSize + 1ULL, LShiftU64 (1ULL, (UINTN)(CSizeMult + 2)));
    Capacity   = MultU64x64 (BlockCount, BlockLen);
    if (Capacity < SD_BLOCK_SIZE) {
      return EFI_DEVICE_ERROR;
    }

    Private->BlockSize       = SD_BLOCK_SIZE;
    Private->CapacityInBytes = Capacity;
    Private->LastBlock       = (Capacity / SD_BLOCK_SIZE) - 1;
    return EFI_SUCCESS;
  }

  // CSD Structure 2 (SDUC) is explicitly unsupported in SPI mode per SD spec.
  DEBUG ((DEBUG_ERROR, "SdSpi: Unsupported CSD structure version %u in SPI mode\n", CsdStructure));
  return EFI_UNSUPPORTED;
}
