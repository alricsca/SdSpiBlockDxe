/** @file
  Host unit test suite for Examples/RtsxPciPassThruDxe pure helpers:
    - RtsxEncodeRingCmd
    - RtsxEncodeSgDesc
    - Rtsx5264ComputeClockParams (verified against projects/rts5264/rts5264.c)
    - RtsxUnpackShortResponse
    - RtsxUnpackR2Response (verified directly against EDK2 MdePkg SD_CSD2 layout)

  Compile & run on host:
    gcc -Wall -Wextra -Werror -O2 -fshort-wchar \
      -Iprojects/edk2/MdePkg/Include \
      -Iprojects/edk2/MdePkg/Include/X64 \
      projects/SdSpiBlockDxe/tests/rtsx_unit_tests.c \
      -o /tmp/rtsx_unit_tests && /tmp/rtsx_unit_tests

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef NULL
#include <Uefi.h>
#include <IndustryStandard/Sd.h>
#include <Protocol/SdMmcPassThru.h>

// Host shims for EDK2 BaseMemoryLib / BootServices symbols referenced by RtsxHw.c / RtsxSdCmd.c
EFI_BOOT_SERVICES  *gBS = NULL;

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
  OUT VOID       *DestinationBuffer,
  IN CONST VOID  *SourceBuffer,
  IN UINTN       Length
  )
{
  return memcpy (DestinationBuffer, SourceBuffer, Length);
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

#include "../Examples/RtsxPciPassThruDxe/RtsxHw.c"
#include "../Examples/RtsxPciPassThruDxe/RtsxSdCmd.c"

static int  gFailures = 0;

#define ASSERT_EQ(Actual, Expected, Msg) do { \
  if ((UINT64)(Actual) != (UINT64)(Expected)) { \
    fprintf (stderr, "FAIL [%s:%d]: %s (got 0x%llx, expected 0x%llx)\n", \
             __FILE__, __LINE__, Msg, \
             (unsigned long long)(Actual), (unsigned long long)(Expected)); \
    gFailures++; \
  } \
} while (0)

static void TestRingAndSgEncoding (void) {
  UINT32  Cmd;
  UINT64  Desc;

  // WRITE_REG_CMD (1), reg 0xFDA0 (SD_CFG1 & 0x3FFF = 0x3DA0), mask 0xC0, data 0x80
  Cmd = RtsxEncodeRingCmd (RTSX_CMD_WRITE_REG, RTSX_SD_CFG1, 0xC0, 0x80);
  ASSERT_EQ (Cmd, 0x7DA0C080U, "RTSX ring command encoding");

  // SG descriptor: addr=0x12345000, len=512 (0x200), end=TRUE
  Desc = RtsxEncodeSgDesc (0x12345000ULL, 512, TRUE);
  ASSERT_EQ (
    Desc,
    (0x12345000ULL << 32) | (512ULL << 12) | RTSX_SG_VALID | RTSX_SG_TRANS_DATA | RTSX_SG_END,
    "RTSX SG descriptor encoding (end=TRUE)"
    );

  Desc = RtsxEncodeSgDesc (0x20000000ULL, 4096, FALSE);
  ASSERT_EQ (
    Desc,
    (0x20000000ULL << 32) | (4096ULL << 12) | RTSX_SG_VALID | RTSX_SG_TRANS_DATA,
    "RTSX SG descriptor encoding (end=FALSE)"
    );
}

static void TestClockFormula (void) {
  UINT8  Div;
  UINT8  DivN;
  UINT8  McuCnt;

  // 30 MHz (initial mode): n=26 -> 56 -> 116 -> (116/2)-1=57, div=CLK_DIV_4(3), mcu_cnt=7
  ASSERT_EQ (Rtsx5264ComputeClockParams (30, &Div, &DivN, &McuCnt), EFI_SUCCESS, "30 MHz clock");
  ASSERT_EQ (Div, RTSX_CLK_DIV_4, "30 MHz Div");
  ASSERT_EQ (DivN, 57, "30 MHz DivN");
  ASSERT_EQ (McuCnt, 7, "30 MHz McuCnt");

  // 25 MHz (Default Speed): n=21 -> 46 -> 96 -> (96/2)-1=47, div=CLK_DIV_4(3), mcu_cnt=8
  ASSERT_EQ (Rtsx5264ComputeClockParams (25, &Div, &DivN, &McuCnt), EFI_SUCCESS, "25 MHz clock");
  ASSERT_EQ (Div, RTSX_CLK_DIV_4, "25 MHz Div");
  ASSERT_EQ (DivN, 47, "25 MHz DivN");
  ASSERT_EQ (McuCnt, 8, "25 MHz McuCnt");

  // 50 MHz (High Speed): n=46 -> 96 -> (96/2)-1=47, div=CLK_DIV_2(2), mcu_cnt=5
  ASSERT_EQ (Rtsx5264ComputeClockParams (50, &Div, &DivN, &McuCnt), EFI_SUCCESS, "50 MHz clock");
  ASSERT_EQ (Div, RTSX_CLK_DIV_2, "50 MHz Div");
  ASSERT_EQ (DivN, 47, "50 MHz DivN");
  ASSERT_EQ (McuCnt, 5, "50 MHz McuCnt");

  // Out-of-range clocks rejected
  ASSERT_EQ (Rtsx5264ComputeClockParams (4, &Div, &DivN, &McuCnt), EFI_INVALID_PARAMETER, "4 MHz rejected");
  ASSERT_EQ (Rtsx5264ComputeClockParams (250, &Div, &DivN, &McuCnt), EFI_INVALID_PARAMETER, "250 MHz rejected");
}

static void TestResponseUnpacking (void) {
  const UINT8              ShortBytes[4] = { 0x00, 0x00, 0x01, 0xAA };
  UINT8                    RawR2[16];
  EFI_SD_MMC_STATUS_BLOCK  StatusBlk;
  SD_CSD2                  Csd2;
  UINT32                   CSize;

  ASSERT_EQ (RtsxUnpackShortResponse (ShortBytes), 0x000001AAU, "Short R7 response unpack");

  // Build wire-order R2 response for CSD v2.0:
  //   RawR2[0]  = 0x3F (start/reserved byte)
  //   RawR2[1]  = CSD[127:120] = 0x40 (CSD_STRUCTURE = 1)
  //   RawR2[8]  = CSD[71:64]   = 0x00 (C_SIZE[21:16] = 0x00)
  //   RawR2[9]  = CSD[63:56]   = 0xEF (C_SIZE[15:8]  = 0xEF)
  //   RawR2[10] = CSD[55:48]   = 0xFF (C_SIZE[7:0]   = 0xFF) -> C_SIZE = 0x00EFFF = 61439
  //   RawR2[15] = CSD[15:8]    = 0x10 (TMP_WRITE_PROTECT = 1)
  memset (RawR2, 0, sizeof (RawR2));
  RawR2[0]  = 0x3F;
  RawR2[1]  = 0x40;
  RawR2[8]  = 0x00;
  RawR2[9]  = 0xEF;
  RawR2[10] = 0xFF;
  RawR2[15] = 0x10;

  memset (&StatusBlk, 0, sizeof (StatusBlk));
  RtsxUnpackR2Response (RawR2, &StatusBlk);

  // Reproduce EDK2 MdeModulePkg/Bus/Sd/SdDxe/SdBlockIo.c SdGetCsd() exact copy!
  memset (&Csd2, 0, sizeof (Csd2));
  memcpy (((UINT8 *)&Csd2) + 1, &StatusBlk.Resp0, sizeof (SD_CSD2) - 1);

  CSize = ((UINT32)Csd2.CSizeHigh << 16) | Csd2.CSizeLow;
  ASSERT_EQ (Csd2.CsdStructure, 1, "EDK2 SD_CSD2 CsdStructure == 1");
  ASSERT_EQ (CSize, 0x00EFFFU, "EDK2 SD_CSD2 CSize matches wire bytes");
  ASSERT_EQ (Csd2.TmpWriteProtect, 1, "EDK2 SD_CSD2 TmpWriteProtect == 1");
  ASSERT_EQ (Csd2.PermWriteProtect, 0, "EDK2 SD_CSD2 PermWriteProtect == 0");
}

int main (void) {
  TestRingAndSgEncoding ();
  TestClockFormula ();
  TestResponseUnpacking ();

  if (gFailures == 0) {
    printf ("ALL RTSX UNIT TESTS PASSED\n");
    return 0;
  }

  fprintf (stderr, "%d RTSX UNIT TEST(S) FAILED\n", gFailures);
  return 1;
}
