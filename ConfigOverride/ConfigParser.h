/** @file
  Declarative INI configuration parser for SdMmcConfig.ini (v1.0.0).

  Provides bounded, freestanding parsing of optional controller quirks,
  capability overrides, timing adjustments, and declarative register ops.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef SD_MMC_CONFIG_PARSER_H_
#define SD_MMC_CONFIG_PARSER_H_

#include <Uefi/UefiBaseType.h>

#define SD_MMC_CONFIG_MAX_FILE_SIZE   65536U
#define SD_MMC_CONFIG_MAX_SECTIONS    32U
#define SD_MMC_CONFIG_MAX_REG_OPS     16U

#define SD_MMC_CONFIG_MAX_POWER_MS    1000U
#define SD_MMC_CONFIG_MAX_RESET_US    100000U
#define SD_MMC_CONFIG_MAX_CS_US       1000U
#define SD_MMC_CONFIG_MAX_STALL_US    100000U
#define SD_MMC_CONFIG_MAX_POLL_US     500000U

//
// Field presence bitmask so specific sections cleanly inherit unset keys from [default].
//
#define SD_MMC_CFG_HAS_IGNORE              BIT0
#define SD_MMC_CFG_HAS_BASE_CLOCK_MHZ      BIT1
#define SD_MMC_CFG_HAS_MAX_CLOCK_MHZ       BIT2
#define SD_MMC_CFG_HAS_MAX_BUS_WIDTH       BIT3
#define SD_MMC_CFG_HAS_DISABLE_UHS         BIT4
#define SD_MMC_CFG_HAS_DISABLE_HIGH_SPEED  BIT5
#define SD_MMC_CFG_HAS_DISABLE_ADMA2       BIT6
#define SD_MMC_CFG_HAS_FORCE_PIO           BIT7
#define SD_MMC_CFG_HAS_CAP_CLEAR_MASK      BIT8
#define SD_MMC_CFG_HAS_CAP_SET_MASK        BIT9
#define SD_MMC_CFG_HAS_POWER_ON_DELAY_MS   BIT10
#define SD_MMC_CFG_HAS_RESET_DELAY_US      BIT11
#define SD_MMC_CFG_HAS_CS_DELAY_US         BIT12
#define SD_MMC_CFG_HAS_FORCE_CRC_CHECK     BIT13
#define SD_MMC_CFG_HAS_FORCE_CARD_PRESENT  BIT14
#define SD_MMC_CFG_HAS_RESET_PRE_OPS       BIT15
#define SD_MMC_CFG_HAS_RESET_POST_OPS      BIT16
#define SD_MMC_CFG_HAS_INIT_HOST_PRE_OPS   BIT17
#define SD_MMC_CFG_HAS_INIT_HOST_POST_OPS  BIT18

typedef enum {
  SdMmcSectionNone = 0,
  SdMmcSectionDefault,
  SdMmcSectionPciDev,
  SdMmcSectionPciSubsys,
  SdMmcSectionSpiGuid
} SD_MMC_CONFIG_SECTION_TYPE;

typedef enum {
  SdMmcRegOpNone = 0,
  SdMmcRegOpPciWrite8,
  SdMmcRegOpPciWrite16,
  SdMmcRegOpPciWrite32,
  SdMmcRegOpMmioWrite8,
  SdMmcRegOpMmioWrite32,
  SdMmcRegOpMmioPoll32,
  SdMmcRegOpStallUs
} SD_MMC_REG_OP_TYPE;

typedef struct {
  SD_MMC_REG_OP_TYPE  Type;
  UINT8               Bar;
  UINT32              Offset;
  UINT32              Arg1;      // clear_mask, poll mask, or stall_us
  UINT32              Arg2;      // set_bits or poll expected
  UINT32              TimeoutUs; // poll timeout_us
} SD_MMC_REG_OP;

typedef struct {
  UINTN          Count;
  SD_MMC_REG_OP  Ops[SD_MMC_CONFIG_MAX_REG_OPS];
} SD_MMC_REG_OP_LIST;

typedef struct {
  SD_MMC_CONFIG_SECTION_TYPE  Type;
  UINT16                      VendorId;
  UINT16                      DeviceId;
  UINT16                      SubsysVendorId;
  UINT16                      SubsysDeviceId;
  GUID                        SpiDriverGuid;

  UINT32                      FieldMask;

  BOOLEAN                     Ignore;
  UINT32                      BaseClockMHz;
  UINT32                      MaxClockMHz;
  UINT8                       MaxBusWidth;
  BOOLEAN                     DisableUhs;
  BOOLEAN                     DisableHighSpeed;
  BOOLEAN                     DisableAdma2;
  BOOLEAN                     ForcePio;
  UINT64                      CapClearMask;
  UINT64                      CapSetMask;
  UINT32                      PowerOnDelayMs;
  UINT32                      ResetDelayUs;
  UINT32                      CsDelayUs;
  BOOLEAN                     ForceCrcCheck;
  BOOLEAN                     ForceCardPresent;

  SD_MMC_REG_OP_LIST          ResetPreOps;
  SD_MMC_REG_OP_LIST          ResetPostOps;
  SD_MMC_REG_OP_LIST          InitHostPreOps;
  SD_MMC_REG_OP_LIST          InitHostPostOps;
} SD_MMC_CONFIG_ENTRY;

typedef struct {
  BOOLEAN              Loaded;
  BOOLEAN              HasDefault;
  SD_MMC_CONFIG_ENTRY  DefaultEntry;
  UINTN                SectionCount;
  SD_MMC_CONFIG_ENTRY  Sections[SD_MMC_CONFIG_MAX_SECTIONS];
  UINTN                WarningCount;
} SD_MMC_CONFIG_TABLE;

/**
  Initialize an SD_MMC_CONFIG_TABLE with safe built-in defaults.

  @param[out] Table  Config table to initialize.
**/
VOID
EFIAPI
SdMmcConfigInitTable (
  OUT SD_MMC_CONFIG_TABLE  *Table
  );

/**
  Parse a plain-text SdMmcConfig.ini buffer into Table.

  Malformed lines or out-of-range directives are skipped and counted in
  Table->WarningCount without failing the parse.

  @param[in]     Buffer      Pointer to ASCII/UTF-8 INI bytes.
  @param[in]     BufferSize  Size of Buffer in bytes (must be <= SD_MMC_CONFIG_MAX_FILE_SIZE).
  @param[in,out] Table       Initialized config table to populate.

  @retval EFI_SUCCESS            Buffer parsed successfully.
  @retval EFI_INVALID_PARAMETER  Table is NULL, or Buffer is NULL with BufferSize > 0.
  @retval EFI_BAD_BUFFER_SIZE    BufferSize exceeds SD_MMC_CONFIG_MAX_FILE_SIZE.
**/
EFI_STATUS
EFIAPI
SdMmcConfigParseBuffer (
  IN     CONST CHAR8          *Buffer,
  IN     UINTN                BufferSize,
  IN OUT SD_MMC_CONFIG_TABLE  *Table
  );

/**
  Resolve the effective merged configuration for a PCI SD/MMC controller.

  Precedence: [pci:V:D:SV:SD] > [pci:V:D] > [default] > built-in defaults.

  @param[in]  Table           Parsed config table.
  @param[in]  VendorId        PCI Vendor ID.
  @param[in]  DeviceId        PCI Device ID.
  @param[in]  SubsysVendorId  PCI Subsystem Vendor ID.
  @param[in]  SubsysDeviceId  PCI Subsystem Device ID.
  @param[out] Effective       Merged configuration output.

  @retval TRUE   At least one matching section (specific or [default]) applied.
  @retval FALSE  No matching section; Effective holds built-in defaults.
**/
BOOLEAN
EFIAPI
SdMmcConfigResolvePci (
  IN  CONST SD_MMC_CONFIG_TABLE  *Table,
  IN  UINT16                     VendorId,
  IN  UINT16                     DeviceId,
  IN  UINT16                     SubsysVendorId,
  IN  UINT16                     SubsysDeviceId,
  OUT SD_MMC_CONFIG_ENTRY        *Effective
  );

/**
  Resolve the effective merged configuration for an SPI peripheral driver GUID.

  Precedence: [spi:<GUID>] > [default] > built-in defaults.

  @param[in]  Table          Parsed config table.
  @param[in]  SpiDriverGuid  SPI peripheral driver GUID.
  @param[out] Effective      Merged configuration output.

  @retval TRUE   At least one matching section (specific or [default]) applied.
  @retval FALSE  No matching section; Effective holds built-in defaults.
**/
BOOLEAN
EFIAPI
SdMmcConfigResolveSpi (
  IN  CONST SD_MMC_CONFIG_TABLE  *Table,
  IN  CONST GUID                 *SpiDriverGuid,
  OUT SD_MMC_CONFIG_ENTRY        *Effective
  );

#endif // SD_MMC_CONFIG_PARSER_H_
