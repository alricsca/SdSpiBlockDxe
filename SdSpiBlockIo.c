/** @file
  UEFI 2.8+ compliant EFI_BLOCK_IO_PROTOCOL and EFI_BLOCK_IO2_PROTOCOL
  implementation for SdSpiBlockDxe.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "SdSpiBlockIo.h"
#include "SdSpiDevice.h"
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>

STATIC
EFI_STATUS
ValidateBlockRequest (
  IN CONST EFI_BLOCK_IO_MEDIA  *Media,
  IN UINT32                    MediaId,
  IN EFI_LBA                   Lba,
  IN UINTN                     BufferSize,
  IN CONST VOID                *Buffer,
  IN BOOLEAN                   IsWrite
  )
{
  UINTN  BlockCount;

  if (!Media->MediaPresent) {
    return EFI_NO_MEDIA;
  }

  if (MediaId != Media->MediaId) {
    return EFI_MEDIA_CHANGED;
  }

  if (IsWrite && Media->ReadOnly) {
    return EFI_WRITE_PROTECTED;
  }

  if (BufferSize == 0) {
    return EFI_SUCCESS;
  }

  if (Buffer == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if ((Media->IoAlign > 1) && (((UINTN)Buffer & (Media->IoAlign - 1)) != 0)) {
    return EFI_INVALID_PARAMETER;
  }

  if ((BufferSize % Media->BlockSize) != 0) {
    return EFI_BAD_BUFFER_SIZE;
  }

  BlockCount = BufferSize / Media->BlockSize;
  if ((Lba > Media->LastBlock) || ((EFI_LBA)BlockCount > (Media->LastBlock - Lba + 1))) {
    return EFI_INVALID_PARAMETER;
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
CompleteBlockIo2Token (
  IN OUT EFI_BLOCK_IO2_TOKEN  *Token OPTIONAL,
  IN     EFI_STATUS           Status
  )
{
  if ((Token != NULL) && (Token->Event != NULL)) {
    Token->TransactionStatus = Status;
    gBS->SignalEvent (Token->Event);
    return EFI_SUCCESS;
  }

  return Status;
}

EFI_STATUS
EFIAPI
SpiBlockIoReset (
  IN EFI_BLOCK_IO_PROTOCOL  *This,
  IN BOOLEAN                ExtendedVerification
  )
{
  SPI_BLOCK_PRIVATE_DATA  *Private;

  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Private = SPI_BLOCK_PRIVATE_DATA_FROM_BLOCK_IO (This);
  return SpiBlockInitialize (Private);
}

EFI_STATUS
EFIAPI
SpiBlockIoReadBlocks (
  IN  EFI_BLOCK_IO_PROTOCOL  *This,
  IN  UINT32                 MediaId,
  IN  EFI_LBA                Lba,
  IN  UINTN                  BufferSize,
  OUT VOID                   *Buffer
  )
{
  SPI_BLOCK_PRIVATE_DATA  *Private;
  EFI_STATUS              Status;

  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Private = SPI_BLOCK_PRIVATE_DATA_FROM_BLOCK_IO (This);
  Status  = ValidateBlockRequest (&Private->BlockMedia, MediaId, Lba, BufferSize, Buffer, FALSE);
  if (EFI_ERROR (Status) || (BufferSize == 0)) {
    return Status;
  }

  return SpiExecuteReadWrite (Private, Lba, BufferSize, Buffer, FALSE);
}

EFI_STATUS
EFIAPI
SpiBlockIoWriteBlocks (
  IN EFI_BLOCK_IO_PROTOCOL  *This,
  IN UINT32                 MediaId,
  IN EFI_LBA                Lba,
  IN UINTN                  BufferSize,
  IN VOID                   *Buffer
  )
{
  SPI_BLOCK_PRIVATE_DATA  *Private;
  EFI_STATUS              Status;

  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Private = SPI_BLOCK_PRIVATE_DATA_FROM_BLOCK_IO (This);
  Status  = ValidateBlockRequest (&Private->BlockMedia, MediaId, Lba, BufferSize, Buffer, TRUE);
  if (EFI_ERROR (Status) || (BufferSize == 0)) {
    return Status;
  }

  return SpiExecuteReadWrite (Private, Lba, BufferSize, Buffer, TRUE);
}

EFI_STATUS
EFIAPI
SpiBlockIoFlushBlocks (
  IN EFI_BLOCK_IO_PROTOCOL  *This
  )
{
  SPI_BLOCK_PRIVATE_DATA  *Private;

  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Private = SPI_BLOCK_PRIVATE_DATA_FROM_BLOCK_IO (This);
  if (!Private->BlockMedia.MediaPresent) {
    return EFI_NO_MEDIA;
  }

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
SpiBlockIo2Reset (
  IN EFI_BLOCK_IO2_PROTOCOL  *This,
  IN BOOLEAN                 ExtendedVerification
  )
{
  SPI_BLOCK_PRIVATE_DATA  *Private;

  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Private = SPI_BLOCK_PRIVATE_DATA_FROM_BLOCK_IO2 (This);
  return SpiBlockIoReset (&Private->BlockIo, ExtendedVerification);
}

EFI_STATUS
EFIAPI
SpiBlockIo2ReadBlocksEx (
  IN     EFI_BLOCK_IO2_PROTOCOL  *This,
  IN     UINT32                  MediaId,
  IN     EFI_LBA                 Lba,
  IN OUT EFI_BLOCK_IO2_TOKEN     *Token,
  IN     UINTN                   BufferSize,
  OUT    VOID                    *Buffer
  )
{
  SPI_BLOCK_PRIVATE_DATA  *Private;
  EFI_STATUS              Status;

  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Private = SPI_BLOCK_PRIVATE_DATA_FROM_BLOCK_IO2 (This);
  Status  = SpiBlockIoReadBlocks (&Private->BlockIo, MediaId, Lba, BufferSize, Buffer);
  return CompleteBlockIo2Token (Token, Status);
}

EFI_STATUS
EFIAPI
SpiBlockIo2WriteBlocksEx (
  IN     EFI_BLOCK_IO2_PROTOCOL  *This,
  IN     UINT32                  MediaId,
  IN     EFI_LBA                 Lba,
  IN OUT EFI_BLOCK_IO2_TOKEN     *Token,
  IN     UINTN                   BufferSize,
  IN     VOID                    *Buffer
  )
{
  SPI_BLOCK_PRIVATE_DATA  *Private;
  EFI_STATUS              Status;

  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Private = SPI_BLOCK_PRIVATE_DATA_FROM_BLOCK_IO2 (This);
  Status  = SpiBlockIoWriteBlocks (&Private->BlockIo, MediaId, Lba, BufferSize, Buffer);
  return CompleteBlockIo2Token (Token, Status);
}

EFI_STATUS
EFIAPI
SpiBlockIo2FlushBlocksEx (
  IN     EFI_BLOCK_IO2_PROTOCOL  *This,
  IN OUT EFI_BLOCK_IO2_TOKEN     *Token
  )
{
  SPI_BLOCK_PRIVATE_DATA  *Private;
  EFI_STATUS              Status;

  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Private = SPI_BLOCK_PRIVATE_DATA_FROM_BLOCK_IO2 (This);
  Status  = SpiBlockIoFlushBlocks (&Private->BlockIo);
  return CompleteBlockIo2Token (Token, Status);
}
