/** @file
  RealTek RTS5264 PCIe MMIO, command ring, DMA, power, and clock implementation.

  Polled UEFI DXE implementation using EFI_PCI_IO_PROTOCOL (no IRQs required).

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "RtsxPciPassThruDxe.h"
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>

#define RTSX_HAIMR_MAX_POLL  2000U

UINT32
EFIAPI
RtsxEncodeRingCmd (
  IN UINT8   CmdType,
  IN UINT16  RegAddr,
  IN UINT8   Mask,
  IN UINT8   Data
  )
{
  return (((UINT32)(CmdType & 0x03U)) << 30) |
         (((UINT32)(RegAddr & 0x3FFFU)) << 16) |
         (((UINT32)Mask) << 8) |
         (UINT32)Data;
}

UINT64
EFIAPI
RtsxEncodeSgDesc (
  IN UINT64   DmaAddr,
  IN UINT32   Length,
  IN BOOLEAN  IsEnd
  )
{
  UINT8  Option;

  Option = RTSX_SG_VALID | RTSX_SG_TRANS_DATA;
  if (IsEnd) {
    Option |= RTSX_SG_END;
  }

  return (DmaAddr << 32) | (((UINT64)Length) << 12) | Option;
}

EFI_STATUS
EFIAPI
Rtsx5264ComputeClockParams (
  IN  UINT32  ClockMHz,
  OUT UINT8   *DivOut,
  OUT UINT8   *DivNOut,
  OUT UINT8   *McuCntOut
  )
{
  UINT32  N;
  UINT8   Div;
  UINT32  McuCnt;

  if ((DivOut == NULL) || (DivNOut == NULL) || (McuCntOut == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if ((ClockMHz <= 4) || (ClockMHz > 208)) {
    return EFI_INVALID_PARAMETER;
  }

  N = ClockMHz - 4;
  if (N > 396) {
    return EFI_INVALID_PARAMETER;
  }

  McuCnt = (125 / ClockMHz) + 3;
  if (McuCnt > 15) {
    McuCnt = 15;
  }

  Div = RTSX_CLK_DIV_1;
  while ((N < (RTSX_MIN_DIV_N_PCR - 4)) && (Div < RTSX_CLK_DIV_8)) {
    N = ((N + 4) * 2) - 4;
    Div++;
  }

  N = (N / 2) - 1;
  if (N > 0xFF) {
    return EFI_INVALID_PARAMETER;
  }

  *DivOut    = Div;
  *DivNOut   = (UINT8)N;
  *McuCntOut = (UINT8)McuCnt;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
RtsxMmioRead32 (
  IN  RTSX_PCR_DEV  *Pcr,
  IN  UINT32        Offset,
  OUT UINT32        *Value
  )
{
  return Pcr->PciIo->Mem.Read (
                           Pcr->PciIo,
                           EfiPciIoWidthUint32,
                           Pcr->MmioBar,
                           Offset,
                           1,
                           Value
                           );
}

EFI_STATUS
EFIAPI
RtsxMmioWrite32 (
  IN RTSX_PCR_DEV  *Pcr,
  IN UINT32        Offset,
  IN UINT32        Value
  )
{
  return Pcr->PciIo->Mem.Write (
                           Pcr->PciIo,
                           EfiPciIoWidthUint32,
                           Pcr->MmioBar,
                           Offset,
                           1,
                           &Value
                           );
}

EFI_STATUS
EFIAPI
RtsxWriteReg (
  IN RTSX_PCR_DEV  *Pcr,
  IN UINT16        Addr,
  IN UINT8         Mask,
  IN UINT8         Data
  )
{
  EFI_STATUS  Status;
  UINT32      Val;
  UINTN       Index;

  Val = RTSX_HAIMR_WRITE_START |
        (((UINT32)(Addr & 0x3FFFU)) << 16) |
        (((UINT32)Mask) << 8) |
        (UINT32)Data;

  Status = RtsxMmioWrite32 (Pcr, RTSX_HAIMR, Val);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  for (Index = 0; Index < RTSX_HAIMR_MAX_POLL; Index++) {
    Status = RtsxMmioRead32 (Pcr, RTSX_HAIMR, &Val);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    if ((Val & RTSX_HAIMR_TRANS_END) == 0) {
      return EFI_SUCCESS;
    }

    gBS->Stall (1);
  }

  return EFI_TIMEOUT;
}

EFI_STATUS
EFIAPI
RtsxReadReg (
  IN  RTSX_PCR_DEV  *Pcr,
  IN  UINT16        Addr,
  OUT UINT8         *Data
  )
{
  EFI_STATUS  Status;
  UINT32      Val;
  UINTN       Index;

  Val = RTSX_HAIMR_READ_START | (((UINT32)(Addr & 0x3FFFU)) << 16);

  Status = RtsxMmioWrite32 (Pcr, RTSX_HAIMR, Val);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  for (Index = 0; Index < RTSX_HAIMR_MAX_POLL; Index++) {
    Status = RtsxMmioRead32 (Pcr, RTSX_HAIMR, &Val);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    if ((Val & RTSX_HAIMR_TRANS_END) == 0) {
      if (Data != NULL) {
        *Data = (UINT8)(Val & 0xFFU);
      }

      return EFI_SUCCESS;
    }

    gBS->Stall (1);
  }

  return EFI_TIMEOUT;
}

VOID
EFIAPI
RtsxInitCmd (
  IN OUT RTSX_PCR_DEV  *Pcr
  )
{
  Pcr->CmdIndex = 0;
}

VOID
EFIAPI
RtsxAddCmd (
  IN OUT RTSX_PCR_DEV  *Pcr,
  IN     UINT8         CmdType,
  IN     UINT16        RegAddr,
  IN     UINT8         Mask,
  IN     UINT8         Data
  )
{
  UINT32  *Ring;

  if (Pcr->CmdIndex >= RTSX_MAX_CMD_COUNT) {
    return;
  }

  Ring                  = (UINT32 *)Pcr->HostCmdsPtr;
  Ring[Pcr->CmdIndex++] = RtsxEncodeRingCmd (CmdType, RegAddr, Mask, Data);
}

VOID
EFIAPI
RtsxStopCmd (
  IN RTSX_PCR_DEV  *Pcr
  )
{
  RtsxMmioWrite32 (Pcr, RTSX_HCBCTLR, RTSX_STOP_CMD);
  RtsxMmioWrite32 (Pcr, RTSX_HDBCTLR, RTSX_STOP_DMA);
  RtsxWriteReg (Pcr, RTSX_DMACTL, RTSX_DMA_RST, RTSX_DMA_RST);
  RtsxWriteReg (Pcr, RTSX_RBCTL, RTSX_RB_FLUSH, RTSX_RB_FLUSH);
}

STATIC
EFI_STATUS
RtsxWaitTransferDone (
  IN RTSX_PCR_DEV  *Pcr,
  IN UINT32        TimeoutMs
  )
{
  EFI_STATUS  Status;
  UINT32      Bipr;
  UINTN       Iterations;

  // Poll BIPR every 100 us (10 iterations per ms)
  Iterations = (TimeoutMs == 0) ? 10 : ((UINTN)TimeoutMs * 10);
  while (Iterations > 0) {
    Status = RtsxMmioRead32 (Pcr, RTSX_BIPR, &Bipr);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    if (Bipr == 0xFFFFFFFFU) {
      return EFI_DEVICE_ERROR;
    }

    if ((Bipr & (RTSX_TRANS_OK_INT | RTSX_TRANS_FAIL_INT | RTSX_DELINK_INT)) != 0) {
      // Write-clear pending status bits
      RtsxMmioWrite32 (Pcr, RTSX_BIPR, Bipr & (RTSX_TRANS_OK_INT | RTSX_TRANS_FAIL_INT | RTSX_CMD_DONE_INT | RTSX_DATA_DONE_INT));
      if ((Bipr & (RTSX_TRANS_FAIL_INT | RTSX_DELINK_INT)) != 0) {
        return EFI_DEVICE_ERROR;
      }

      return EFI_SUCCESS;
    }

    gBS->Stall (100);
    Iterations--;
  }

  return EFI_TIMEOUT;
}

EFI_STATUS
EFIAPI
RtsxSendCmd (
  IN OUT RTSX_PCR_DEV  *Pcr,
  IN     UINT32        TimeoutMs
  )
{
  EFI_STATUS  Status;
  UINT32      Bipr;
  UINT32      Ctrl;

  if (Pcr->CmdIndex == 0) {
    return EFI_SUCCESS;
  }

  // Clear stale transfer status bits
  if (!EFI_ERROR (RtsxMmioRead32 (Pcr, RTSX_BIPR, &Bipr))) {
    RtsxMmioWrite32 (
      Pcr,
      RTSX_BIPR,
      Bipr & (RTSX_TRANS_OK_INT | RTSX_TRANS_FAIL_INT | RTSX_CMD_DONE_INT | RTSX_DATA_DONE_INT)
      );
  }

  Status = RtsxMmioWrite32 (Pcr, RTSX_HCBAR, (UINT32)Pcr->HostCmdsAddr);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Ctrl   = RTSX_START_CMD | RTSX_AUTO_RSP | ((UINT32)(Pcr->CmdIndex * 4U) & 0x00FFFFFFU);
  Status = RtsxMmioWrite32 (Pcr, RTSX_HCBCTLR, Ctrl);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = RtsxWaitTransferDone (Pcr, TimeoutMs);
  if (EFI_ERROR (Status)) {
    RtsxStopCmd (Pcr);
  }

  return Status;
}

EFI_STATUS
EFIAPI
RtsxReadPpbuf (
  IN  RTSX_PCR_DEV  *Pcr,
  OUT UINT8         *Buffer,
  IN  UINTN         Length
  )
{
  EFI_STATUS  Status;
  UINTN       Index;

  if ((Buffer == NULL) || (Length > RTSX_PPBUF_LEN)) {
    return EFI_INVALID_PARAMETER;
  }

  for (Index = 0; Index < Length; Index++) {
    Status = RtsxReadReg (Pcr, (UINT16)(RTSX_PPBUF_BASE2 + Index), &Buffer[Index]);
    if (EFI_ERROR (Status)) {
      return Status;
    }
  }

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
RtsxWritePpbuf (
  IN RTSX_PCR_DEV  *Pcr,
  IN CONST UINT8   *Buffer,
  IN UINTN         Length
  )
{
  EFI_STATUS  Status;
  UINTN       Index;

  if ((Buffer == NULL) || (Length > RTSX_PPBUF_LEN)) {
    return EFI_INVALID_PARAMETER;
  }

  for (Index = 0; Index < Length; Index++) {
    Status = RtsxWriteReg (Pcr, (UINT16)(RTSX_PPBUF_BASE2 + Index), 0xFF, Buffer[Index]);
    if (EFI_ERROR (Status)) {
      return Status;
    }
  }

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
RtsxDmaTransfer (
  IN     RTSX_PCR_DEV  *Pcr,
  IN OUT VOID          *Buffer,
  IN     UINTN         Length,
  IN     BOOLEAN       IsRead,
  IN     UINT32        TimeoutMs
  )
{
  EFI_STATUS            Status;
  EFI_PHYSICAL_ADDRESS  DmaAddr;
  VOID                  *Mapping;
  UINTN                 MappedBytes;
  UINT64                *SgTable;
  UINT32                Ctrl;
  UINT32                Bipr;

  if ((Buffer == NULL) || (Length == 0) || (Length > 0x100000U)) {
    return EFI_INVALID_PARAMETER;
  }

  MappedBytes = Length;
  Mapping     = NULL;
  Status      = Pcr->PciIo->Map (
                              Pcr->PciIo,
                              IsRead ? EfiPciIoOperationBusMasterWrite : EfiPciIoOperationBusMasterRead,
                              Buffer,
                              &MappedBytes,
                              &DmaAddr,
                              &Mapping
                              );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  if ((MappedBytes < Length) || (DmaAddr > MAX_UINT32)) {
    Pcr->PciIo->Unmap (Pcr->PciIo, Mapping);
    return EFI_UNSUPPORTED;
  }

  SgTable    = (UINT64 *)Pcr->HostSgTblPtr;
  SgTable[0] = RtsxEncodeSgDesc (DmaAddr, (UINT32)Length, TRUE);

  if (!EFI_ERROR (RtsxMmioRead32 (Pcr, RTSX_BIPR, &Bipr))) {
    RtsxMmioWrite32 (
      Pcr,
      RTSX_BIPR,
      Bipr & (RTSX_TRANS_OK_INT | RTSX_TRANS_FAIL_INT | RTSX_CMD_DONE_INT | RTSX_DATA_DONE_INT)
      );
  }

  Status = RtsxMmioWrite32 (Pcr, RTSX_HDBAR, (UINT32)Pcr->HostSgTblAddr);
  if (EFI_ERROR (Status)) {
    Pcr->PciIo->Unmap (Pcr->PciIo, Mapping);
    return Status;
  }

  Ctrl = RTSX_TRIG_DMA | RTSX_ADMA_MODE;
  if (IsRead) {
    Ctrl |= RTSX_DMA_DIR_FROM_CARD;
  }

  Status = RtsxMmioWrite32 (Pcr, RTSX_HDBCTLR, Ctrl);
  if (!EFI_ERROR (Status)) {
    Status = RtsxWaitTransferDone (Pcr, TimeoutMs);
    if (EFI_ERROR (Status)) {
      RtsxStopCmd (Pcr);
    }
  }

  Pcr->PciIo->Unmap (Pcr->PciIo, Mapping);
  return Status;
}

BOOLEAN
EFIAPI
RtsxIsCardPresent (
  IN RTSX_PCR_DEV  *Pcr
  )
{
  UINT32  Bipr;

  if (EFI_ERROR (RtsxMmioRead32 (Pcr, RTSX_BIPR, &Bipr)) || (Bipr == 0xFFFFFFFFU)) {
    return FALSE;
  }

  return ((Bipr & RTSX_SD_EXIST) != 0);
}

EFI_STATUS
EFIAPI
Rtsx5264InitChip (
  IN OUT RTSX_PCR_DEV  *Pcr
  )
{
  EFI_STATUS  Status;
  UINT8       IcVer;

  // Read IC version (RTS5264 Ver A = 0, Ver B = 2, Ver C = 3)
  IcVer = 0;
  RtsxReadReg (Pcr, RTSX_DUMMY_REG_RESET_0, &IcVer);
  Pcr->IcVersion = IcVer & 0x0FU;

  // Program command buffer base and disable host interrupts (UEFI polls BIPR)
  Status = RtsxMmioWrite32 (Pcr, RTSX_HCBAR, (UINT32)Pcr->HostCmdsAddr);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  RtsxMmioWrite32 (Pcr, RTSX_BIER, 0);

  // Power on SSC and ungate MCU clock (per rtsx_pcr.c rtsx_pci_init_hw)
  Status = RtsxWriteReg (Pcr, RTSX_5264_FW_CFG1, RTSX_5264_MCU_CLK_GATING, 0);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = RtsxWriteReg (Pcr, RTSX_5264_FPDCTL, RTSX_SSC_POWER_DOWN, 0);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  gBS->Stall (200);

  // Disable ASPM in register mode for clean UEFI polling
  RtsxWriteReg (
    Pcr,
    RTSX_ASPM_FORCE_CTL,
    RTSX_FORCE_ASPM_CTL0 | RTSX_FORCE_ASPM_CTL1,
    RTSX_FORCE_ASPM_CTL0 | RTSX_FORCE_ASPM_CTL1
    );

  RtsxWriteReg (Pcr, RTSX_CLK_DIV, 0x07, 0x07);
  RtsxWriteReg (Pcr, RTSX_HOST_SLEEP_STATE, 0x03, 0x00);
  RtsxWriteReg (Pcr, RTSX_CARD_CLK_EN, 0x1E, 0x00);
  RtsxWriteReg (Pcr, RTSX_CHANGE_LINK_STATE, 0x16, 0x10);
  RtsxWriteReg (Pcr, RTSX_CARD_DRIVE_SEL, 0xFF, RTSX_CARD_DRIVE_DEF);
  RtsxWriteReg (Pcr, RTSX_SSC_CTL1, 0xFF, RTSX_SSC_8X_EN | RTSX_SSC_SEL_4M);
  RtsxWriteReg (Pcr, RTSX_SSC_CTL2, 0xFF, RTSX_5264_SSC_2M);
  RtsxWriteReg (Pcr, RTSX_IRQSTAT0, RTSX_LINK_RDY_INT, RTSX_LINK_RDY_INT);
  RtsxWriteReg (Pcr, RTSX_PERST_GLITCH_W, 0xFF, 0x80);
  RtsxWriteReg (Pcr, RTSX_RCCTL, 0x01, 0x00);
  RtsxWriteReg (Pcr, RTSX_NFTS_TX_CTRL, 0x02, 0x00);
  RtsxWriteReg (Pcr, RTSX_PM_CLK_FORCE_CTL, 0x01, 0x01);

  // RTS5264 extra_init_hw essentials (from projects/rts5264/rts5264.c)
  RtsxWriteReg (Pcr, RTSX_5264_CKMUX_MBIAS_PWR, RTSX_5264_POW_CKMUX, RTSX_5264_POW_CKMUX);
  RtsxWriteReg (Pcr, RTSX_SSC_DIV_N_0, 0xFF, 0x5D);
  RtsxWriteReg (Pcr, RTSX_5264_AUTOLOAD_CFG4, RTSX_5264_FORCE_PRSNT_LOW, 0);
  RtsxWriteReg (Pcr, RTSX_PCLK_CTL, RTSX_PCLK_MODE_SEL, RTSX_PCLK_MODE_SEL);
  RtsxWriteReg (Pcr, RTSX_RBCTL, RTSX_U_AUTO_DMA_EN, 0);
  RtsxWriteReg (Pcr, RTSX_5264_FW_CTL, RTSX_5264_RTD3_COLD, 0);

  // Configure 3.3V pad driving strength (default index 0: 0x88)
  RtsxWriteReg (Pcr, RTSX_SD30_CLK_DRIVE_SEL, 0xFF, 0x88);
  RtsxWriteReg (Pcr, RTSX_SD30_CMD_DRIVE_SEL, 0xFF, 0x88);
  RtsxWriteReg (Pcr, RTSX_SD30_DAT_DRIVE_SEL, 0xFF, 0x88);

  Pcr->CurClockMHz = 0;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Rtsx5264CardPowerOn (
  IN OUT RTSX_PCR_DEV  *Pcr
  )
{
  EFI_STATUS  Status;

  // Enable SD pull-up/down resistors (rts5264_sd_pull_ctl_enable_tbl)
  RtsxWriteReg (Pcr, RTSX_CARD_PULL_CTL2, 0xFF, 0xAA);
  RtsxWriteReg (Pcr, RTSX_CARD_PULL_CTL3, 0xFF, 0xE9);

  // Select 3.3V signaling
  RtsxWriteReg (Pcr, RTSX_CARD_PWR_CTL_5264, RTSX_5264_PUPDC, RTSX_5264_PUPDC);
  RtsxWriteReg (Pcr, RTSX_5264_LDO_POW_CTL, RTSX_5264_TUNE_REF_3318, RTSX_5264_TUNE_REF_3318);
  RtsxWriteReg (Pcr, RTSX_5264_DV3318_CFG, RTSX_5264_DV3318_MASK, RTSX_5264_DV3318_33);
  RtsxWriteReg (Pcr, RTSX_SD_PAD_CTL, RTSX_SD_IO_USING_1V8, 0);

  // Power on LDO1 (3.3V) and LDO3318
  RtsxWriteReg (Pcr, RTSX_CRC_DUMMY_0, RTSX_CFG_SD_AUTO_PD, RTSX_CFG_SD_AUTO_PD);
  RtsxWriteReg (Pcr, RTSX_5264_LDO1_CFG1, RTSX_5264_LDO1_TUNE_MASK, RTSX_5264_LDO1_33);
  Status = RtsxWriteReg (Pcr, RTSX_5264_LDO_POW_CTL, RTSX_5264_LDO1_PWRON, RTSX_5264_LDO1_PWRON);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = RtsxWriteReg (Pcr, RTSX_5264_LDO_POW_CTL, RTSX_5264_LDO3318_PWRON, RTSX_5264_LDO3318_PWRON);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  gBS->Stall (20000); // 20 ms power ramp stabilization

  // Route card clock & outputs to SD module
  RtsxWriteReg (Pcr, RTSX_CARD_SHARE_MODE, 0xFF, RTSX_CARD_SHARE_48_SD);
  RtsxWriteReg (Pcr, RTSX_CARD_SELECT, 0x07, RTSX_SD_MOD_SEL);
  RtsxWriteReg (Pcr, RTSX_CARD_CLK_EN, RTSX_SD_CLK_EN, RTSX_SD_CLK_EN);
  RtsxWriteReg (Pcr, RTSX_CARD_OE, RTSX_SD_OUTPUT_EN, RTSX_SD_OUTPUT_EN);

  // Configure SD 2.0 1-bit initial mode (divide by 128)
  RtsxWriteReg (
    Pcr,
    RTSX_SD_CFG1,
    0xFF,
    RTSX_SD_CLK_DIV_128 | RTSX_SD_20_MODE | RTSX_SD_BUS_WIDTH_1
    );
  RtsxWriteReg (Pcr, RTSX_SD_SAMPLE_PT_CTL, 0xFF, RTSX_SD20_RX_POS_EDGE);
  RtsxWriteReg (Pcr, RTSX_SD_PUSH_PT_CTL, 0xFF, 0x00);
  RtsxWriteReg (Pcr, RTSX_CARD_STOP, RTSX_SD_STOP | RTSX_SD_CLR_ERR, RTSX_SD_STOP | RTSX_SD_CLR_ERR);
  RtsxWriteReg (Pcr, RTSX_SD_CFG3, RTSX_SD30_CLK_END_EN, 0);
  RtsxWriteReg (Pcr, RTSX_SD_STOP_CLK_CFG, 0xFF, 0);

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Rtsx5264CardPowerOff (
  IN OUT RTSX_PCR_DEV  *Pcr
  )
{
  RtsxStopCmd (Pcr);
  RtsxWriteReg (Pcr, RTSX_CARD_OE, RTSX_SD_OUTPUT_EN, 0);
  RtsxWriteReg (Pcr, RTSX_CARD_CLK_EN, RTSX_SD_CLK_EN, 0);
  RtsxWriteReg (Pcr, RTSX_5264_LDO_POW_CTL, RTSX_5264_LDO_PWRON_MASK, 0);
  RtsxWriteReg (Pcr, RTSX_CRC_DUMMY_0, RTSX_CFG_SD_AUTO_PD, 0);

  // Disable pull-ups (rts5264_sd_pull_ctl_disable_tbl)
  RtsxWriteReg (Pcr, RTSX_CARD_PULL_CTL2, 0xFF, 0x55);
  RtsxWriteReg (Pcr, RTSX_CARD_PULL_CTL3, 0xFF, 0xD5);
  Pcr->CurClockMHz = 0;

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
Rtsx5264SwitchClock (
  IN OUT RTSX_PCR_DEV  *Pcr,
  IN     UINT32        CardClockHz,
  IN     BOOLEAN       InitialMode
  )
{
  EFI_STATUS  Status;
  UINT8       ClkDivider;
  UINT32      ClockMHz;
  UINT8       Div;
  UINT8       DivN;
  UINT8       McuCnt;

  if (InitialMode) {
    // ~234 kHz initial clock: 30 MHz SSC / 128
    ClkDivider = RTSX_SD_CLK_DIV_128;
    ClockMHz   = 30;
  } else {
    ClkDivider = RTSX_SD_CLK_DIV_0;
    ClockMHz   = CardClockHz / 1000000U;
    if (ClockMHz < 5) {
      ClockMHz = 5;
    }
  }

  Status = RtsxWriteReg (Pcr, RTSX_SD_CFG1, RTSX_SD_CLK_DIV_MASK, ClkDivider);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  if (ClockMHz == Pcr->CurClockMHz) {
    return EFI_SUCCESS;
  }

  Status = Rtsx5264ComputeClockParams (ClockMHz, &Div, &DivN, &McuCnt);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  RtsxWriteReg (Pcr, RTSX_CLK_CTL, RTSX_CHANGE_CLK, RTSX_CHANGE_CLK);
  RtsxWriteReg (Pcr, RTSX_CLK_DIV, 0xFF, (UINT8)((Div << 4) | McuCnt));
  RtsxWriteReg (Pcr, RTSX_SSC_CTL1, RTSX_SSC_RSTB, 0);
  RtsxWriteReg (Pcr, RTSX_SSC_CTL2, RTSX_SSC_DEPTH_MASK, RTSX_5264_SSC_2M);
  RtsxWriteReg (Pcr, RTSX_SSC_DIV_N_0, 0xFF, DivN);

  if (Pcr->IcVersion == 0) {
    RtsxWriteReg (Pcr, RTSX_SSC_CTL1, RTSX_SSC_RSTB, 0);
    RtsxWriteReg (Pcr, RTSX_CARD_CLK_SRC2_5264, RTSX_5264_BIG_KVCO_A, 0);
  } else {
    RtsxWriteReg (Pcr, RTSX_SSC_CTL1, RTSX_SSC_RSTB, RTSX_SSC_RSTB);
    RtsxWriteReg (Pcr, RTSX_SYS_DUMMY_1_5264, RTSX_5264_BIG_KVCO, 0);
  }

  gBS->Stall (RTSX_SSC_STABLE_WAIT_US);
  Status = RtsxWriteReg (Pcr, RTSX_CLK_CTL, RTSX_CHANGE_CLK, 0);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Pcr->CurClockMHz = ClockMHz;
  return EFI_SUCCESS;
}
