/** @file
  Host unit test suite for SdSpiBlockDxe v3.0.0:
    - SdSpiCrcLib (CRC7 and CRC16 known-answer vectors)
    - ConfigParser (SdMmcConfig.ini parsing, precedence, bounds, resilience)
    - CsdParser (CSD v1.0, CSD v2.0, write-protect bits, SDUC rejection)

  Compile & run on host:
    gcc -Wall -Wextra -Werror -O2 \
      -Iprojects/SdSpiBlockDxe/Include \
      -Iprojects/edk2/MdePkg/Include \
      -Iprojects/edk2/MdePkg/Include/X64 \
      projects/SdSpiBlockDxe/tests/unit_tests.c \
      -o /tmp/sdspi_unit_tests && /tmp/sdspi_unit_tests

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef NULL
#include <Uefi/UefiBaseType.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>

// Provide host implementations for BaseLib / BaseMemoryLib / DebugLib symbols
VOID *
EFIAPI
ZeroMem (
  OUT VOID  *Buffer,
  IN UINTN  Length
  )
{
  return memset (Buffer, 0, Length);
}

VOID *
EFIAPI
CopyMem (
  OUT VOID        *DestinationBuffer,
  IN CONST VOID   *SourceBuffer,
  IN UINTN        Length
  )
{
  return memcpy (DestinationBuffer, SourceBuffer, Length);
}

BOOLEAN
EFIAPI
CompareGuid (
  IN CONST GUID  *Guid1,
  IN CONST GUID  *Guid2
  )
{
  return (memcmp (Guid1, Guid2, sizeof (GUID)) == 0);
}

GUID *
EFIAPI
CopyGuid (
  OUT GUID       *DestinationGuid,
  IN CONST GUID  *SourceGuid
  )
{
  return (GUID *)memcpy (DestinationGuid, SourceGuid, sizeof (GUID));
}

UINT64
EFIAPI
LShiftU64 (
  IN UINT64  Operand,
  IN UINTN   Count
  )
{
  return Operand << Count;
}

UINT64
EFIAPI
MultU64x64 (
  IN UINT64  Multiplicand,
  IN UINT64  Multiplier
  )
{
  return Multiplicand * Multiplier;
}

BOOLEAN
EFIAPI
DebugPrintEnabled (
  VOID
  )
{
  return FALSE;
}

BOOLEAN
EFIAPI
DebugPrintLevelEnabled (
  IN CONST UINTN  ErrorLevel
  )
{
  (VOID)ErrorLevel;
  return FALSE;
}

VOID
EFIAPI
DebugPrint (
  IN UINTN        ErrorLevel,
  IN CONST CHAR8  *Format,
  ...
  )
{
  (VOID)ErrorLevel;
  (VOID)Format;
}

// Include modules under test directly
#include "../Include/Library/SdSpiCrcLib.h"
#include "../Library/SdSpiCrcLib/SdSpiCrcLib.c"
#include "../ConfigOverride/ConfigParser.h"
#include "../ConfigOverride/ConfigParser.c"

// Minimal private struct matching CsdParser.c's expectations
#define SD_BLOCK_SIZE         512U
#define SD_CSD_REGISTER_SIZE  16U

typedef UINT64  EFI_LBA;

typedef enum {
  CardTypeUnknown = 0,
  CardTypeMmc,
  CardTypeSdV1,
  CardTypeSdV2Sc,
  CardTypeSdV2Hc
} SD_SPI_CARD_TYPE;

typedef struct {
  BOOLEAN  ReadOnly;
} MOCK_BLOCK_MEDIA;

typedef struct {
  SD_SPI_CARD_TYPE  CardType;
  UINT8             Csd[SD_CSD_REGISTER_SIZE];
  UINT64            CapacityInBytes;
  UINT32            BlockSize;
  EFI_LBA           LastBlock;
  MOCK_BLOCK_MEDIA  BlockMedia;
} SPI_BLOCK_PRIVATE_DATA;

#define SD_SPI_BLOCK_DXE_H_
#include "../CsdParser.c"

static int  gFailures = 0;

#define ASSERT_TRUE(Cond, Msg) do { \
  if (!(Cond)) { \
    fprintf (stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, Msg); \
    gFailures++; \
  } \
} while (0)

#define ASSERT_EQ(Actual, Expected, Msg) do { \
  if ((UINT64)(Actual) != (UINT64)(Expected)) { \
    fprintf (stderr, "FAIL [%s:%d]: %s (got 0x%llx, expected 0x%llx)\n", \
             __FILE__, __LINE__, Msg, \
             (unsigned long long)(Actual), (unsigned long long)(Expected)); \
    gFailures++; \
  } \
} while (0)

static void TestCrc (void) {
  const UINT8  Cmd0[5]   = { 0x40, 0x00, 0x00, 0x00, 0x00 };
  const UINT8  Cmd8[5]   = { 0x48, 0x00, 0x00, 0x01, 0xAA };
  const UINT8  Cmd17[5]  = { 0x51, 0x00, 0x00, 0x00, 0x00 };
  const UINT8  Check9[9] = { '1','2','3','4','5','6','7','8','9' };
  UINT8        Zeros[512];

  memset (Zeros, 0, sizeof (Zeros));

  ASSERT_EQ (SdSpiCalculateCrc7 (Cmd0, 5), 0x95, "CMD0 CRC7");
  ASSERT_EQ (SdSpiCalculateCrc7 (Cmd8, 5), 0x87, "CMD8 CRC7");
  ASSERT_EQ (SdSpiCalculateCrc7 (Cmd17, 5), 0x55, "CMD17 CRC7");
  ASSERT_EQ (SdSpiCalculateCrc16 (Zeros, sizeof (Zeros)), 0x0000, "Zero block CRC16");
  ASSERT_EQ (SdSpiCalculateCrc16 (Check9, 9), 0x31C3, "Standard CRC16-XMODEM vector");
}

static void TestConfigParser (void) {
  SD_MMC_CONFIG_TABLE  Table;
  SD_MMC_CONFIG_ENTRY  Eff;
  EFI_STATUS           Status;
  GUID                 SpiGuid = { 0x1c4c5bee, 0x60ae, 0x488a, { 0xbe, 0x73, 0x72, 0x9c, 0xed, 0xf9, 0xba, 0xe0 } };

  // 1. Built-in defaults when no config loaded
  SdMmcConfigInitTable (&Table);
  ASSERT_TRUE (!SdMmcConfigResolvePci (&Table, 0x1217, 0x8621, 0, 0, &Eff), "No match on empty table");
  ASSERT_EQ (Eff.PowerOnDelayMs, 10, "Default PowerOnDelayMs");
  ASSERT_EQ (Eff.ResetDelayUs, 100, "Default ResetDelayUs");
  ASSERT_EQ (Eff.CsDelayUs, 5, "Default CsDelayUs");
  ASSERT_EQ (Eff.ForceCrcCheck, TRUE, "Default ForceCrcCheck");

  // 2. Oversized buffer rejection
  ASSERT_EQ (
    SdMmcConfigParseBuffer ("x", SD_MMC_CONFIG_MAX_FILE_SIZE + 1, &Table),
    EFI_BAD_BUFFER_SIZE,
    "Oversized buffer rejected"
    );

  // 3. Full parse with BOM, precedence, caps, bounded reg-ops, and malformed lines
  const char  *Sample =
    "\xEF\xBB\xBF"
    "# Top comment\r\n"
    "; Semicolon comment\r\n"
    "orphan_key = 1\r\n"
    "[default]\r\n"
    "PowerOnDelayMs = 5000\r\n"
    "ResetDelayUs = 250\r\n"
    "DisableAdma2 = yes\r\n"
    "\r\n"
    "[pci:1217:8621]\r\n"
    "MaxClockMHz = 50\r\n"
    "DisableUhs = true\r\n"
    "CapClearMask = 0x0000000000080000\r\n"
    "CapSetMask = 0x1\r\n"
    "InitHostPre = pci_write8(0xD0, 0x00, 0x10); stall_us(100); pci_write16(0xD1, 0, 1); mmio_poll32(0, 0x24, 0x1, 0x1, 1000)\r\n"
    "UnknownKey = foo\r\n"
    "\r\n"
    "[pci:1217:8621:1028:0999]\r\n"
    "MaxClockMHz = 25\r\n"
    "ForcePio = 1\r\n"
    "\r\n"
    "[spi:1c4c5bee-60ae-488a-be73-729cedf9bae0]\r\n"
    "MaxClockMHz = 12\r\n"
    "CsDelayUs = 20\r\n"
    "ForceCrcCheck = false\r\n";

  Status = SdMmcConfigParseBuffer (Sample, strlen (Sample), &Table);
  ASSERT_EQ (Status, EFI_SUCCESS, "Valid INI parsed");
  ASSERT_EQ (Table.SectionCount, 3, "Three specific sections parsed");
  ASSERT_EQ (Table.WarningCount, 3, "Exactly 3 warnings counted");

  // PCI VID:DID match inherits [default]
  ASSERT_TRUE (SdMmcConfigResolvePci (&Table, 0x1217, 0x8621, 0x0000, 0x0000, &Eff), "VID:DID match");
  ASSERT_EQ (Eff.PowerOnDelayMs, 1000, "PowerOnDelayMs capped at 1000");
  ASSERT_EQ (Eff.ResetDelayUs, 250, "Inherited ResetDelayUs");
  ASSERT_EQ (Eff.DisableAdma2, TRUE, "Inherited DisableAdma2");
  ASSERT_EQ (Eff.MaxClockMHz, 50, "VID:DID MaxClockMHz");
  ASSERT_EQ (Eff.DisableUhs, TRUE, "VID:DID DisableUhs");
  ASSERT_EQ (Eff.CapClearMask, 0x80000ULL, "CapClearMask");
  ASSERT_EQ (Eff.CapSetMask, 0x1ULL, "CapSetMask");
  ASSERT_EQ (Eff.InitHostPreOps.Count, 3, "3 valid reg ops kept (1 unaligned skipped)");
  ASSERT_EQ (Eff.InitHostPreOps.Ops[0].Type, SdMmcRegOpPciWrite8, "Op 0 type");
  ASSERT_EQ (Eff.InitHostPreOps.Ops[0].Offset, 0xD0, "Op 0 offset");
  ASSERT_EQ (Eff.InitHostPreOps.Ops[1].Type, SdMmcRegOpStallUs, "Op 1 type");
  ASSERT_EQ (Eff.InitHostPreOps.Ops[1].Arg1, 100, "Op 1 stall_us");
  ASSERT_EQ (Eff.InitHostPreOps.Ops[2].Type, SdMmcRegOpMmioPoll32, "Op 2 type");

  // PCI VID:DID:SVID:SDID overrides VID:DID while inheriting VID:DID's DisableUhs
  ASSERT_TRUE (SdMmcConfigResolvePci (&Table, 0x1217, 0x8621, 0x1028, 0x0999, &Eff), "Subsys match");
  ASSERT_EQ (Eff.MaxClockMHz, 25, "Subsys overrides MaxClockMHz");
  ASSERT_EQ (Eff.ForcePio, TRUE, "Subsys ForcePio");
  ASSERT_EQ (Eff.DisableUhs, TRUE, "Subsys inherits VID:DID DisableUhs");
  ASSERT_EQ (Eff.ResetDelayUs, 250, "Subsys inherits [default] ResetDelayUs");

  // SPI GUID match
  ASSERT_TRUE (SdMmcConfigResolveSpi (&Table, &SpiGuid, &Eff), "SPI GUID match");
  ASSERT_EQ (Eff.MaxClockMHz, 12, "SPI MaxClockMHz");
  ASSERT_EQ (Eff.CsDelayUs, 20, "SPI CsDelayUs");
  ASSERT_EQ (Eff.ForceCrcCheck, FALSE, "SPI ForceCrcCheck");
  ASSERT_EQ (Eff.PowerOnDelayMs, 1000, "SPI inherits [default] PowerOnDelayMs");
}

static void TestCsdParser (void) {
  SPI_BLOCK_PRIVATE_DATA  Priv;
  UINT8                   CsdV2[16];
  UINT8                   CsdV1[16];
  UINT8                   CsdV3[16];

  // CSD v2.0: C_SIZE = 61439 -> (61440 * 512 KiB) = 30 GiB
  memset (&Priv, 0, sizeof (Priv));
  memset (CsdV2, 0, sizeof (CsdV2));
  CsdV2[0]  = 0x40;
  CsdV2[7]  = 0x00;
  CsdV2[8]  = 0xEF;
  CsdV2[9]  = 0xFF;
  CsdV2[14] = 0x10; // TMP_WRITE_PROTECT
  ASSERT_EQ (ParseCsdRegister (&Priv, CsdV2), EFI_SUCCESS, "CSD v2 parse");
  ASSERT_EQ (Priv.CapacityInBytes, 61440ULL * 512ULL * 1024ULL, "CSD v2 capacity");
  ASSERT_EQ (Priv.LastBlock, (61440ULL * 1024ULL) - 1, "CSD v2 LastBlock");
  ASSERT_EQ (Priv.BlockMedia.ReadOnly, TRUE, "CSD v2 TMP_WRITE_PROTECT");

  // CSD v1.0: READ_BL_LEN=9 (512B), C_SIZE=1023, C_SIZE_MULT=7 (mult=512) -> 256 MiB
  memset (&Priv, 0, sizeof (Priv));
  memset (CsdV1, 0, sizeof (CsdV1));
  CsdV1[0]  = 0x00;
  CsdV1[5]  = 0x09;
  CsdV1[6]  = 0x00;
  CsdV1[7]  = 0xFF;
  CsdV1[8]  = 0xC0;
  CsdV1[9]  = 0x03;
  CsdV1[10] = 0x80;
  ASSERT_EQ (ParseCsdRegister (&Priv, CsdV1), EFI_SUCCESS, "CSD v1 parse");
  ASSERT_EQ (Priv.CapacityInBytes, 1024ULL * 512ULL * 512ULL, "CSD v1 capacity");
  ASSERT_EQ (Priv.BlockMedia.ReadOnly, FALSE, "CSD v1 writable");

  // CSD v3.0 (SDUC): rejected in SPI mode
  memset (&Priv, 0, sizeof (Priv));
  memset (CsdV3, 0, sizeof (CsdV3));
  CsdV3[0] = 0x80;
  ASSERT_EQ (ParseCsdRegister (&Priv, CsdV3), EFI_UNSUPPORTED, "SDUC CSD v3 rejected in SPI mode");
}

int main (void) {
  TestCrc ();
  TestConfigParser ();
  TestCsdParser ();

  if (gFailures == 0) {
    printf ("ALL UNIT TESTS PASSED\n");
    return 0;
  }

  fprintf (stderr, "%d UNIT TEST(S) FAILED\n", gFailures);
  return 1;
}
