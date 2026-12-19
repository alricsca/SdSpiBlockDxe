/** @file
  RealTek PCIe Card Reader (RTS5264) register and bit definitions.

  Derived from Linux rtsx_pci / rts5264 reference sources in projects/rts5264.
  Used solely by the optional standalone Examples/RtsxPciPassThruDxe driver.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef RTSX_REGS_H_
#define RTSX_REGS_H_

#include <Base.h>

//
// PCI Identification
//
#define RTSX_PCI_VENDOR_ID      0x10ECU
#define RTSX_PCI_DEVICE_5264    0x5264U
#define RTSX_PCI_CLASS_OTHERS   0xFFU

//
// Direct MMIO Registers (BAR1 on RTS5264 / RTS525A; BAR0 on older 52xx)
//
#define RTSX_HCBAR              0x00U  // Host Command Buffer Address Register
#define RTSX_HCBCTLR            0x04U  // Host Command Buffer Control Register
#define RTSX_HDBAR              0x08U  // Host Data Buffer (SG Table) Address Register
#define RTSX_HDBCTLR            0x0CU  // Host Data Buffer Control Register
#define RTSX_HAIMR              0x10U  // Host Access Internal Memory Register
#define RTSX_BIPR               0x14U  // Bus Interrupt Pending Register
#define RTSX_BIER               0x18U  // Bus Interrupt Enable Register

// HCBCTLR bits
#define RTSX_START_CMD          BIT31
#define RTSX_AUTO_RSP           BIT30
#define RTSX_STOP_CMD           BIT28

// HDBCTLR bits
#define RTSX_TRIG_DMA           BIT31
#define RTSX_DMA_DIR_FROM_CARD  BIT29
#define RTSX_STOP_DMA           BIT28
#define RTSX_ADMA_MODE          BIT26

// HAIMR bits
#define RTSX_HAIMR_TRANS_START  BIT31
#define RTSX_HAIMR_WRITE        BIT30
#define RTSX_HAIMR_TRANS_END    BIT31
#define RTSX_HAIMR_READ_START   RTSX_HAIMR_TRANS_START
#define RTSX_HAIMR_WRITE_START  (RTSX_HAIMR_TRANS_START | RTSX_HAIMR_WRITE)

// BIPR / BIER bits
#define RTSX_CMD_DONE_INT       BIT31
#define RTSX_DATA_DONE_INT      BIT30
#define RTSX_TRANS_OK_INT       BIT29
#define RTSX_TRANS_FAIL_INT     BIT28
#define RTSX_SD_INT             BIT25
#define RTSX_SD_EXIST           BIT16
#define RTSX_SD_WRITE_PROTECT   BIT19
#define RTSX_DELINK_INT         BIT18
#define RTSX_SD_OC_INT          BIT23
#define RTSX_SD_OVP_INT         BIT22

// Command Ring Operations (bits 31:30 of 32-bit ring entry)
#define RTSX_CMD_READ_REG       0U
#define RTSX_CMD_WRITE_REG      1U
#define RTSX_CMD_CHECK_REG      2U

// SG Descriptor Options
#define RTSX_SG_VALID           0x01U
#define RTSX_SG_END             0x02U
#define RTSX_SG_TRANS_DATA      0x08U

// Common Buffer Layout (4 KiB total: 1 KiB Cmd Ring + 3 KiB SG Table)
#define RTSX_HOST_CMDS_BUF_LEN  1024U
#define RTSX_HOST_SG_TBL_LEN    3072U
#define RTSX_RESV_BUF_LEN       (RTSX_HOST_CMDS_BUF_LEN + RTSX_HOST_SG_TBL_LEN)
#define RTSX_MAX_CMD_COUNT      (RTSX_HOST_CMDS_BUF_LEN / 4U)
#define RTSX_MAX_SG_COUNT       (RTSX_HOST_SG_TBL_LEN / 8U)

//
// Indirect PCR Registers (accessed via HAIMR or Host Command Ring)
//
#define RTSX_PPBUF_BASE2        0xFA00U
#define RTSX_PPBUF_LEN          512U

#define RTSX_CLK_CTL            0xFC02U
#define   RTSX_CHANGE_CLK       0x01U
#define   RTSX_CLK_LOW_FREQ     0x01U
#define RTSX_CLK_DIV            0xFC03U
#define   RTSX_CLK_DIV_1        0x01U
#define   RTSX_CLK_DIV_2        0x02U
#define   RTSX_CLK_DIV_4        0x03U
#define   RTSX_CLK_DIV_8        0x04U
#define RTSX_CARD_CLK_SOURCE    0xFC06U
#define RTSX_SSC_CTL1           0xFC11U
#define   RTSX_SSC_RSTB         0x80U
#define   RTSX_SSC_8X_EN        0x40U
#define   RTSX_SSC_SEL_4M       0x00U
#define RTSX_SSC_CTL2           0xFC12U
#define   RTSX_SSC_DEPTH_MASK   0x07U
#define   RTSX_5264_SSC_2M      0x03U
#define RTSX_SSC_DIV_N_0        0xFC0FU
#define RTSX_CARD_CLK_SRC2_5264 0xFC2FU
#define   RTSX_5264_BIG_KVCO_A  0x20U
#define RTSX_SYS_DUMMY_1_5264   0xFC35U
#define   RTSX_5264_BIG_KVCO    0x04U
#define RTSX_OCP_CTL            0xFC1DU
#define RTSX_OCP_GLITCH         0xFC1FU

#define RTSX_CARD_PWR_CTL_5264  0xFD50U
#define   RTSX_5264_PUPDC       0x20U
#define RTSX_CARD_SHARE_MODE    0xFD51U
#define   RTSX_CARD_SHARE_48_SD 0x04U
#define RTSX_CARD_DRIVE_SEL     0xFD53U
#define   RTSX_CARD_DRIVE_DEF   0x55U
#define RTSX_CARD_STOP          0xFD54U
#define   RTSX_SD_STOP          0x04U
#define   RTSX_SD_CLR_ERR       0x40U
#define RTSX_CARD_OE            0xFD55U
#define   RTSX_SD_OUTPUT_EN     0x04U
#define RTSX_CARD_AUTO_BLINK    0xFD56U
#define RTSX_CARD_GPIO_DIR      0xFD57U
#define RTSX_CARD_GPIO          0xFD58U
#define RTSX_CARD_DATA_SOURCE   0xFD5BU
#define   RTSX_RING_BUFFER      0x00U
#define   RTSX_PINGPONG_BUFFER  0x01U
#define RTSX_CARD_SELECT        0xFD5CU
#define   RTSX_SD_MOD_SEL       0x02U
#define RTSX_SD30_CLK_DRIVE_SEL 0xFD5AU
#define RTSX_SD30_CMD_DRIVE_SEL 0xFD5EU
#define RTSX_SD30_DAT_DRIVE_SEL 0xFD5FU
#define RTSX_CARD_CLK_EN        0xFD69U
#define   RTSX_SD_CLK_EN        0x04U
#define RTSX_SDIO_CTRL          0xFD6BU
#define RTSX_CARD_PAD_CTL       0xFD73U
#define   RTSX_SD_IO_USING_1V8  0x80U
#define RTSX_CARD_PULL_CTL2     0xFD61U
#define RTSX_CARD_PULL_CTL3     0xFD62U

// SD Engine Registers
#define RTSX_SD_CFG1            0xFDA0U
#define   RTSX_SD_CLK_DIV_0     0x00U
#define   RTSX_SD_CLK_DIV_128   0x80U
#define   RTSX_SD_CLK_DIV_MASK  0xC0U
#define   RTSX_SD_20_MODE       0x00U
#define   RTSX_SD_30_MODE       0x08U
#define   RTSX_SD_MODE_MASK     0x0CU
#define   RTSX_SD_ASYNC_NO_RST  0x10U
#define   RTSX_SD_BUS_WIDTH_1   0x00U
#define   RTSX_SD_BUS_WIDTH_4   0x01U
#define   RTSX_SD_BUS_WIDTH_MSK 0x03U

#define RTSX_SD_CFG2            0xFDA1U
#define   RTSX_SD_CALC_CRC7     0x00U
#define   RTSX_SD_NO_CALC_CRC7  0x80U
#define   RTSX_SD_CHECK_CRC16   0x00U
#define   RTSX_SD_NO_CHK_CRC16  0x40U
#define   RTSX_SD_NO_CHK_BUSY   0x08U
#define   RTSX_SD_NO_WAIT_BUSY  0x00U
#define   RTSX_SD_WAIT_BUSY_END 0x08U
#define   RTSX_SD_NO_CHK_CRC7   0x20U
#define   RTSX_SD_RSP_LEN_0     0x00U
#define   RTSX_SD_RSP_LEN_6     0x01U
#define   RTSX_SD_RSP_LEN_17    0x02U
#define   RTSX_SD_RSP_TYPE_R0   0x04U
#define   RTSX_SD_RSP_TYPE_R1   0x01U
#define   RTSX_SD_RSP_TYPE_R1b  0x09U
#define   RTSX_SD_RSP_TYPE_R2   0x02U
#define   RTSX_SD_RSP_TYPE_R3   0x05U
#define   RTSX_SD_RSP_TYPE_R6   0x01U
#define   RTSX_SD_RSP_TYPE_R7   0x01U

#define RTSX_SD_CFG3            0xFDA2U
#define   RTSX_SD30_CLK_END_EN  0x10U
#define RTSX_SD_STAT1           0xFDA3U
#define RTSX_SD_STAT2           0xFDA4U
#define   RTSX_SD_RSP_80CLK_TO  0x01U
#define RTSX_SD_BUS_STAT        0xFDA5U
#define   RTSX_SD_CLK_TOGGLE_EN 0x80U
#define   RTSX_SD_CLK_STOP      0x40U
#define RTSX_SD_PAD_CTL         0xFDA6U
#define RTSX_SD_SAMPLE_PT_CTL   0xFDA7U
#define   RTSX_SD20_RX_POS_EDGE 0x00U
#define RTSX_SD_PUSH_PT_CTL     0xFDA8U
#define RTSX_SD_CMD0            0xFDA9U
#define RTSX_SD_CMD1            0xFDAAU
#define RTSX_SD_CMD2            0xFDABU
#define RTSX_SD_CMD3            0xFDACU
#define RTSX_SD_CMD4            0xFDADU
#define RTSX_SD_CMD5            0xFDAEU
#define RTSX_SD_BYTE_CNT_L      0xFDAFU
#define RTSX_SD_BYTE_CNT_H      0xFDB0U
#define RTSX_SD_BLOCK_CNT_L     0xFDB1U
#define RTSX_SD_BLOCK_CNT_H     0xFDB2U
#define RTSX_SD_TRANSFER        0xFDB3U
#define   RTSX_SD_TRANSFER_START 0x80U
#define   RTSX_SD_TRANSFER_END   0x40U
#define   RTSX_SD_STAT_IDLE      0x20U
#define   RTSX_SD_TRANSFER_ERR   0x10U
#define   RTSX_SD_TM_NORMAL_WR   0x00U
#define   RTSX_SD_TM_AUTO_WR_3   0x01U
#define   RTSX_SD_TM_AUTO_WR_4   0x02U
#define   RTSX_SD_TM_AUTO_RD_3   0x05U
#define   RTSX_SD_TM_AUTO_RD_4   0x06U
#define   RTSX_SD_TM_CMD_RSP     0x08U
#define   RTSX_SD_TM_AUTO_WR_1   0x09U
#define   RTSX_SD_TM_AUTO_WR_2   0x0AU
#define   RTSX_SD_TM_NORMAL_RD   0x0CU
#define   RTSX_SD_TM_AUTO_RD_1   0x0DU
#define   RTSX_SD_TM_AUTO_RD_2   0x0EU
#define RTSX_SD_STOP_CLK_CFG    0xFDB8U
#define RTSX_SD_CMD_STATE       0xFDB5U
#define RTSX_SD_DATA_STATE      0xFDB6U

// DMA & Ring Buffer Control
#define RTSX_IRQSTAT0           0xFE00U
#define   RTSX_LINK_RDY_INT     0x80U
#define RTSX_DMATC3             0xFE28U
#define RTSX_DMATC2             0xFE29U
#define RTSX_DMATC1             0xFE2AU
#define RTSX_DMATC0             0xFE2BU
#define RTSX_DMACTL             0xFE2CU
#define   RTSX_DMA_RST          0x80U
#define   RTSX_DMA_512          0x20U
#define   RTSX_DMA_DIR_TO_CARD  0x00U
#define   RTSX_DMA_DIR_FR_CARD  0x02U
#define   RTSX_DMA_EN           0x01U
#define RTSX_RBCTL              0xFE34U
#define   RTSX_RB_FLUSH         0x80U
#define   RTSX_U_AUTO_DMA_EN    0x02U
#define RTSX_HOST_SLEEP_STATE   0xFE60U
#define RTSX_NFTS_TX_CTRL       0xFE72U
#define RTSX_ASPM_FORCE_CTL     0xFE77U
#define   RTSX_FORCE_ASPM_CTL0  0x10U
#define   RTSX_FORCE_ASPM_CTL1  0x20U
#define RTSX_PM_CLK_FORCE_CTL   0xFE58U
#define RTSX_PERST_GLITCH_W     0xFEBDU
#define RTSX_CHANGE_LINK_STATE  0xFEBFU
#define RTSX_DUMMY_REG_RESET_0  0xFE90U
#define RTSX_RCCTL              0xFE46U
#define RTSX_PETXCFG            0xFE49U
#define RTSX_CRC_DUMMY_0        0xFE57U
#define   RTSX_CFG_SD_AUTO_PD   0x01U
#define RTSX_PCLK_CTL           0xFE55U
#define   RTSX_PCLK_MODE_SEL    0x20U

// RTS5264-Specific Power & Firmware Registers (from projects/rts5264/rts5264.h)
#define RTSX_5264_FW_CFG1           0xFF55U
#define   RTSX_5264_MCU_CLK_GATING  0x20U
#define RTSX_5264_FW_CTL            0xFF5FU
#define   RTSX_5264_RTD3_COLD       0x20U
#define RTSX_5264_FPDCTL            0xFF60U
#define   RTSX_SSC_POWER_DOWN       0x01U
#define RTSX_5264_LDO12_CFG         0xFF6EU
#define RTSX_5264_LDO_POW_CTL       0xFF70U
#define   RTSX_5264_TUNE_REF_3318   0xC0U
#define   RTSX_5264_LDO3318_PWRON   0x08U
#define   RTSX_5264_LDO1_PWRON      0x01U
#define   RTSX_5264_LDO_PWRON_MASK  0x0FU
#define RTSX_5264_DV3318_CFG        0xFF71U
#define   RTSX_5264_DV3318_MASK     0x70U
#define   RTSX_5264_DV3318_33       0x70U
#define RTSX_5264_LDO1_CFG1         0xFF73U
#define   RTSX_5264_LDO1_TUNE_MASK  0x0EU
#define   RTSX_5264_LDO1_33         0x0EU
#define RTSX_5264_AUTOLOAD_CFG1     0xFF7CU
#define RTSX_5264_AUTOLOAD_CFG4     0xFF7FU
#define   RTSX_5264_FORCE_PRSNT_LOW 0x40U
#define RTSX_5264_CKMUX_MBIAS_PWR   0xFF8BU
#define   RTSX_5264_POW_CKMUX       0x40U

#define RTSX_MIN_DIV_N_PCR          80U
#define RTSX_SSC_STABLE_WAIT_US     130U

#endif // RTSX_REGS_H_
