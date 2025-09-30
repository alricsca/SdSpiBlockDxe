#include "HostIo.h"
#include "SpiIo.h"

#include "DriverLib.h"
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>

EFI_STATUS
EFIAPI
SdCardBlockIoReadBlocks (
  IN EFI_BLOCK_IO_PROTOCOL  *This,
  IN UINT32                 MediaId,
  IN EFI_LBA                Lba,
  IN UINTN                  BufferSize,
  OUT VOID                  *Buffer
  )
{
  SD_CARD_PRIVATE_DATA *Private = SD_CARD_PRIVATE_DATA_FROM_BLOCK_IO(This);
  EFI_STATUS Status;
  VOID *BounceBuffer = NULL;

  // Parameter validation
  if (Buffer == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (!Private->BlockMedia.MediaPresent) {
    return EFI_NO_MEDIA;
  }

  if (MediaId != Private->BlockMedia.MediaId) {
    return EFI_MEDIA_CHANGED;
  }

  if (Lba > Private->BlockMedia.LastBlock) {
    return EFI_INVALID_PARAMETER;
  }

  if ((BufferSize % Private->BlockMedia.BlockSize) != 0) {
    return EFI_BAD_BUFFER_SIZE;
  }

  if (BufferSize == 0) {
    return EFI_SUCCESS;
  }

  DEBUG((DEBUG_VERBOSE, "SdCardBlockIo: Reading %u blocks from LBA %lu\n",
         BufferSize / Private->BlockMedia.BlockSize, Lba));

  // Handle unaligned buffers
  if (!SdCardIsBufferAligned(Buffer, Private->BlockMedia.IoAlign))
  {
    Status = SdCardCreateBounceBuffer(Buffer, BufferSize, Private->BlockMedia.IoAlign, &BounceBuffer);
    if (EFI_ERROR(Status))
    {
      return Status;
    }
  }

  // Route to mode-specific implementation
  if (Private->Mode == SD_CARD_MODE_HOST) {
    Status = SdCardExecuteReadWriteHost(Private, Lba, BufferSize, BounceBuffer ? BounceBuffer : Buffer, FALSE);
  } else if (Private->Mode == SD_CARD_MODE_SPI) {
    Status = SdCardExecuteReadWriteSpi(Private, Lba, BufferSize, BounceBuffer ? BounceBuffer : Buffer, FALSE);
  } else {
    Status = EFI_UNSUPPORTED;
  }

  if (BounceBuffer)
  {
    if (!EFI_ERROR(Status))
    {
      SdCardHandleBounceBuffer(FALSE, Buffer, BounceBuffer, BufferSize);
    }
    SdCardFreeBounceBuffer(BounceBuffer);
  }

  if (EFI_ERROR(Status))
  {
    DEBUG((DEBUG_ERROR, "SdCardBlockIo: Read failed: %r\n", Status));

    // Check if card was removed during operation
    if (!SdCardDetectPresence(Private))
    {
      Private->BlockMedia.MediaPresent = FALSE;
      Private->BlockMedia.MediaId++;
      return EFI_NO_MEDIA;
    }
  }

  return Status;
}

/**
  Implementation of EFI_BLOCK_IO_PROTOCOL.WriteBlocks()
**/
EFI_STATUS
EFIAPI
SdCardBlockIoWriteBlocks (
  IN EFI_BLOCK_IO_PROTOCOL  *This,
  IN UINT32                 MediaId,
  IN EFI_LBA                Lba,
  IN UINTN                  BufferSize,
  IN VOID                  *Buffer
  )
{
  SD_CARD_PRIVATE_DATA *Private = SD_CARD_PRIVATE_DATA_FROM_BLOCK_IO(This);
  EFI_STATUS Status;
  VOID *BounceBuffer = NULL;

  // Parameter validation
  if (Buffer == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (!Private->BlockMedia.MediaPresent) {
    return EFI_NO_MEDIA;
  }

  if (Private->BlockMedia.ReadOnly) {
    return EFI_WRITE_PROTECTED;
  }

  if (MediaId != Private->BlockMedia.MediaId) {
    return EFI_MEDIA_CHANGED;
  }

  if (Lba > Private->BlockMedia.LastBlock) {
    return EFI_INVALID_PARAMETER;
  }

  if ((BufferSize % Private->BlockMedia.BlockSize) != 0) {
    return EFI_BAD_BUFFER_SIZE;
  }

  if (BufferSize == 0) {
    return EFI_SUCCESS;
  }

  DEBUG((DEBUG_VERBOSE, "SdCardBlockIo: Writing %u blocks to LBA %lu\n",
         BufferSize / Private->BlockMedia.BlockSize, Lba));

  // Handle unaligned buffers
  if (!SdCardIsBufferAligned(Buffer, Private->BlockMedia.IoAlign))
  {
    Status = SdCardCreateBounceBuffer(Buffer, BufferSize, Private->BlockMedia.IoAlign, &BounceBuffer);
    if (EFI_ERROR(Status))
    {
      return Status;
    }
    SdCardHandleBounceBuffer(TRUE, Buffer, BounceBuffer, BufferSize);
  }

  // Route to mode-specific implementation
  if (Private->Mode == SD_CARD_MODE_HOST) {
    Status = SdCardExecuteReadWriteHost(Private, Lba, BufferSize, BounceBuffer ? BounceBuffer : Buffer, TRUE);
  } else if (Private->Mode == SD_CARD_MODE_SPI) {
    Status = SdCardExecuteReadWriteSpi(Private, Lba, BufferSize, BounceBuffer ? BounceBuffer : Buffer, TRUE);
  } else {
    Status = EFI_UNSUPPORTED;
  }

  if (BounceBuffer)
  {
    SdCardFreeBounceBuffer(BounceBuffer);
  }

  if (EFI_ERROR(Status))
  {
    DEBUG((DEBUG_ERROR, "SdCardBlockIo: Write failed: %r\n", Status));

    // Check if card was removed during operation
    if (!SdCardDetectPresence(Private))
    {
      Private->BlockMedia.MediaPresent = FALSE;
      Private->BlockMedia.MediaId++;
      return EFI_NO_MEDIA;
    }
  }

  return Status;
}

/**
  Implementation of EFI_BLOCK_IO_PROTOCOL.FlushBlocks()
**/
EFI_STATUS
EFIAPI
SdCardBlockIoFlushBlocks (
 IN EFI_BLOCK_IO_PROTOCOL  *This
  )
{
  SD_CARD_PRIVATE_DATA *Private = SD_CARD_PRIVATE_DATA_FROM_BLOCK_IO(This);

  // For SD cards, there's no controller cache to flush. The card itself
  // handles write completion internally. We just need to ensure any
  // pending write operations are complete.

  if (!Private->BlockMedia.MediaPresent)
  {
    return EFI_NO_MEDIA;
  }

  DEBUG((DEBUG_VERBOSE, "SdCardBlockIo: Flush completed\n"));
  return EFI_SUCCESS;
}
