/** @file
  Pure UEFI PI 1.8 SPI Host Controller hardware wrapper implementation.

  Uses EFI_SPI_HC_PROTOCOL and EFI_SPI_PERIPHERAL callbacks directly so SD-over-SPI
  can guarantee CS-high dummy clocks, 400 kHz -> 25 MHz clock switching, and
  continuous CS assertion across variable-length polling loops.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "SdSpiHw.h"
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>

#define SPI_TRANSFER_SCRATCH_SIZE  544U

EFI_STATUS
EFIAPI
SpiSetClockFrequency (
  IN SPI_BLOCK_PRIVATE_DATA  *Private,
  IN UINT32                  FrequencyHz
  )
{
  UINT32  ClockHz;

  if ((Private == NULL) || (Private->SpiHc == NULL) || (Private->SpiPeripheral == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  ClockHz = FrequencyHz;
  if ((Private->SpiPeripheral->SpiBus != NULL) &&
      (Private->SpiPeripheral->SpiBus->Clock != NULL))
  {
    return Private->SpiPeripheral->SpiBus->Clock (Private->SpiPeripheral, &ClockHz);
  }

  return Private->SpiHc->Clock (Private->SpiHc, Private->SpiPeripheral, &ClockHz);
}

STATIC
EFI_STATUS
SpiSetChipSelectPin (
  IN SPI_BLOCK_PRIVATE_DATA  *Private,
  IN BOOLEAN                 AssertCs
  )
{
  EFI_STATUS  Status;
  BOOLEAN     PinValue;

  if ((Private == NULL) || (Private->SpiHc == NULL) ||
      (Private->SpiPeripheral == NULL) || (Private->SpiPeripheral->SpiPart == NULL))
  {
    return EFI_INVALID_PARAMETER;
  }

  PinValue = AssertCs
             ? Private->SpiPeripheral->SpiPart->ChipSelectPolarity
             : !Private->SpiPeripheral->SpiPart->ChipSelectPolarity;

  if (Private->SpiPeripheral->ChipSelect != NULL) {
    Status = Private->SpiPeripheral->ChipSelect (Private->SpiPeripheral, PinValue);
  } else {
    Status = Private->SpiHc->ChipSelect (Private->SpiHc, Private->SpiPeripheral, PinValue);
  }

  if (!EFI_ERROR (Status) && (Private->CsDelayUs > 0)) {
    gBS->Stall (Private->CsDelayUs);
  }

  return Status;
}

EFI_STATUS
EFIAPI
SpiAssertCs (
  IN SPI_BLOCK_PRIVATE_DATA  *Private
  )
{
  return SpiSetChipSelectPin (Private, TRUE);
}

EFI_STATUS
EFIAPI
SpiDeassertCs (
  IN SPI_BLOCK_PRIVATE_DATA  *Private
  )
{
  return SpiSetChipSelectPin (Private, FALSE);
}

EFI_STATUS
EFIAPI
SpiTransfer (
  IN  SPI_BLOCK_PRIVATE_DATA  *Private,
  IN  CONST UINT8             *WriteBuffer OPTIONAL,
  OUT UINT8                   *ReadBuffer  OPTIONAL,
  IN  UINTN                   Length
  )
{
  EFI_STATUS               Status;
  UINT8                    DummyTx[SPI_TRANSFER_SCRATCH_SIZE];
  UINT8                    DummyRx[SPI_TRANSFER_SCRATCH_SIZE];
  EFI_SPI_BUS_TRANSACTION  BusTx;
  UINTN                    Offset;
  UINTN                    Chunk;
  UINTN                    MaxChunk;

  if ((Private == NULL) || (Private->SpiHc == NULL) || (Private->SpiPeripheral == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if (Length == 0) {
    return EFI_SUCCESS;
  }

  MaxChunk = Private->SpiHc->MaximumTransferBytes;
  if (MaxChunk == 0) {
    MaxChunk = SPI_TRANSFER_SCRATCH_SIZE;
  }

  if ((WriteBuffer == NULL) || (ReadBuffer == NULL)) {
    if (MaxChunk > SPI_TRANSFER_SCRATCH_SIZE) {
      MaxChunk = SPI_TRANSFER_SCRATCH_SIZE;
    }

    if (WriteBuffer == NULL) {
      // SD SPI spec requires MOSI to remain high (0xFF) while clocking in read bytes.
      SetMem (DummyTx, MaxChunk, 0xFF);
    }
  }

  Offset = 0;
  while (Offset < Length) {
    Chunk = Length - Offset;
    if (Chunk > MaxChunk) {
      Chunk = MaxChunk;
    }

    ZeroMem (&BusTx, sizeof (BusTx));
    BusTx.SpiPeripheral    = Private->SpiPeripheral;
    BusTx.TransactionType  = SPI_TRANSACTION_FULL_DUPLEX;
    BusTx.DebugTransaction = FALSE;
    BusTx.BusWidth         = 1;
    BusTx.FrameSize        = 8;
    BusTx.WriteBytes       = (UINT32)Chunk;
    BusTx.WriteBuffer      = (WriteBuffer != NULL) ? (UINT8 *)(WriteBuffer + Offset) : DummyTx;
    BusTx.ReadBytes        = (UINT32)Chunk;
    BusTx.ReadBuffer       = (ReadBuffer != NULL) ? (ReadBuffer + Offset) : DummyRx;

    Status = Private->SpiHc->Transaction (Private->SpiHc, &BusTx);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    Offset += Chunk;
  }

  return EFI_SUCCESS;
}
