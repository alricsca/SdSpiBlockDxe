/** @file
  Declarative INI configuration parser implementation for SdMmcConfig.ini.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include "ConfigParser.h"

STATIC
BOOLEAN
IsWhitespace (
  IN CHAR8  Ch
  )
{
  return (Ch == ' ' || Ch == '\t' || Ch == '\r' || Ch == '\n');
}

STATIC
CHAR8
ToLowerAscii (
  IN CHAR8  Ch
  )
{
  if ((Ch >= 'A') && (Ch <= 'Z')) {
    return (CHAR8)(Ch - 'A' + 'a');
  }

  return Ch;
}

STATIC
BOOLEAN
EqualsIgnoreCaseN (
  IN CONST CHAR8  *Str,
  IN UINTN        Len,
  IN CONST CHAR8  *Literal
  )
{
  UINTN  Index;

  for (Index = 0; Index < Len; Index++) {
    if (Literal[Index] == '\0') {
      return FALSE;
    }

    if (ToLowerAscii (Str[Index]) != ToLowerAscii (Literal[Index])) {
      return FALSE;
    }
  }

  return (Literal[Len] == '\0');
}

STATIC
VOID
TrimSpan (
  IN OUT CONST CHAR8  **Start,
  IN OUT UINTN        *Len
  )
{
  CONST CHAR8  *Ptr;
  UINTN        Length;

  Ptr    = *Start;
  Length = *Len;

  while ((Length > 0) && IsWhitespace (*Ptr)) {
    Ptr++;
    Length--;
  }

  while ((Length > 0) && IsWhitespace (Ptr[Length - 1])) {
    Length--;
  }

  *Start = Ptr;
  *Len   = Length;
}

STATIC
BOOLEAN
ParseHexDigit (
  IN  CHAR8  Ch,
  OUT UINT8  *Digit
  )
{
  if ((Ch >= '0') && (Ch <= '9')) {
    *Digit = (UINT8)(Ch - '0');
    return TRUE;
  }

  if ((Ch >= 'a') && (Ch <= 'f')) {
    *Digit = (UINT8)(Ch - 'a' + 10);
    return TRUE;
  }

  if ((Ch >= 'A') && (Ch <= 'F')) {
    *Digit = (UINT8)(Ch - 'A' + 10);
    return TRUE;
  }

  return FALSE;
}

STATIC
BOOLEAN
ParseHexFixed (
  IN  CONST CHAR8  *Str,
  IN  UINTN        Count,
  OUT UINT64       *Value
  )
{
  UINTN   Index;
  UINT64  Acc;
  UINT8   Digit;

  Acc = 0;
  for (Index = 0; Index < Count; Index++) {
    if (!ParseHexDigit (Str[Index], &Digit)) {
      return FALSE;
    }

    Acc = (Acc << 4) | Digit;
  }

  *Value = Acc;
  return TRUE;
}

STATIC
BOOLEAN
ParseUint64 (
  IN  CONST CHAR8  *Str,
  IN  UINTN        Len,
  OUT UINT64       *Value
  )
{
  UINTN   Index;
  UINT64  Acc;
  UINT8   Digit;
  UINT64  Next;

  TrimSpan (&Str, &Len);
  if (Len == 0) {
    return FALSE;
  }

  Acc = 0;
  if ((Len > 2) && (Str[0] == '0') && ((Str[1] == 'x') || (Str[1] == 'X'))) {
    if ((Len - 2) > 16) {
      return FALSE;
    }

    for (Index = 2; Index < Len; Index++) {
      if (!ParseHexDigit (Str[Index], &Digit)) {
        return FALSE;
      }

      Acc = (Acc << 4) | Digit;
    }

    *Value = Acc;
    return TRUE;
  }

  for (Index = 0; Index < Len; Index++) {
    if ((Str[Index] < '0') || (Str[Index] > '9')) {
      return FALSE;
    }

    Digit = (UINT8)(Str[Index] - '0');
    if (Acc > ((MAX_UINT64 - Digit) / 10)) {
      return FALSE;
    }

    Next = (Acc * 10) + Digit;
    Acc  = Next;
  }

  *Value = Acc;
  return TRUE;
}

STATIC
BOOLEAN
ParseBoolean (
  IN  CONST CHAR8  *Str,
  IN  UINTN        Len,
  OUT BOOLEAN      *Value
  )
{
  TrimSpan (&Str, &Len);
  if (EqualsIgnoreCaseN (Str, Len, "true") ||
      EqualsIgnoreCaseN (Str, Len, "1") ||
      EqualsIgnoreCaseN (Str, Len, "yes"))
  {
    *Value = TRUE;
    return TRUE;
  }

  if (EqualsIgnoreCaseN (Str, Len, "false") ||
      EqualsIgnoreCaseN (Str, Len, "0") ||
      EqualsIgnoreCaseN (Str, Len, "no"))
  {
    *Value = FALSE;
    return TRUE;
  }

  return FALSE;
}

STATIC
BOOLEAN
ParseGuidString (
  IN  CONST CHAR8  *Str,
  IN  UINTN        Len,
  OUT GUID         *Guid
  )
{
  UINT64  Part;
  UINTN   ByteIdx;

  // Format: XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX (36 chars)
  if (Len != 36) {
    return FALSE;
  }

  if ((Str[8] != '-') || (Str[13] != '-') || (Str[18] != '-') || (Str[23] != '-')) {
    return FALSE;
  }

  if (!ParseHexFixed (Str + 0, 8, &Part)) {
    return FALSE;
  }

  Guid->Data1 = (UINT32)Part;

  if (!ParseHexFixed (Str + 9, 4, &Part)) {
    return FALSE;
  }

  Guid->Data2 = (UINT16)Part;

  if (!ParseHexFixed (Str + 14, 4, &Part)) {
    return FALSE;
  }

  Guid->Data3 = (UINT16)Part;

  if (!ParseHexFixed (Str + 19, 2, &Part)) {
    return FALSE;
  }

  Guid->Data4[0] = (UINT8)Part;

  if (!ParseHexFixed (Str + 21, 2, &Part)) {
    return FALSE;
  }

  Guid->Data4[1] = (UINT8)Part;

  for (ByteIdx = 0; ByteIdx < 6; ByteIdx++) {
    if (!ParseHexFixed (Str + 24 + (ByteIdx * 2), 2, &Part)) {
      return FALSE;
    }

    Guid->Data4[2 + ByteIdx] = (UINT8)Part;
  }

  return TRUE;
}

STATIC
BOOLEAN
ParseSingleRegOp (
  IN  CONST CHAR8    *Str,
  IN  UINTN          Len,
  OUT SD_MMC_REG_OP  *Op
  )
{
  UINTN        OpenParen;
  UINTN        CloseParen;
  CONST CHAR8  *Name;
  UINTN        NameLen;
  CONST CHAR8  *Args;
  UINTN        ArgsLen;
  UINT64       ParsedArgs[5];
  UINTN        ArgCount;
  UINTN        ExpectedArgs;
  UINTN        Pos;
  UINTN        TokenStart;

  ZeroMem (Op, sizeof (*Op));
  TrimSpan (&Str, &Len);
  if (Len == 0) {
    return FALSE;
  }

  OpenParen = Len;
  for (Pos = 0; Pos < Len; Pos++) {
    if (Str[Pos] == '(') {
      OpenParen = Pos;
      break;
    }
  }

  if ((OpenParen == Len) || (Str[Len - 1] != ')')) {
    return FALSE;
  }

  CloseParen = Len - 1;
  Name       = Str;
  NameLen    = OpenParen;
  TrimSpan (&Name, &NameLen);

  if (EqualsIgnoreCaseN (Name, NameLen, "pci_write8")) {
    Op->Type     = SdMmcRegOpPciWrite8;
    ExpectedArgs = 3;
  } else if (EqualsIgnoreCaseN (Name, NameLen, "pci_write16")) {
    Op->Type     = SdMmcRegOpPciWrite16;
    ExpectedArgs = 3;
  } else if (EqualsIgnoreCaseN (Name, NameLen, "pci_write32")) {
    Op->Type     = SdMmcRegOpPciWrite32;
    ExpectedArgs = 3;
  } else if (EqualsIgnoreCaseN (Name, NameLen, "mmio_write8")) {
    Op->Type     = SdMmcRegOpMmioWrite8;
    ExpectedArgs = 4;
  } else if (EqualsIgnoreCaseN (Name, NameLen, "mmio_write32")) {
    Op->Type     = SdMmcRegOpMmioWrite32;
    ExpectedArgs = 4;
  } else if (EqualsIgnoreCaseN (Name, NameLen, "mmio_poll32")) {
    Op->Type     = SdMmcRegOpMmioPoll32;
    ExpectedArgs = 5;
  } else if (EqualsIgnoreCaseN (Name, NameLen, "stall_us")) {
    Op->Type     = SdMmcRegOpStallUs;
    ExpectedArgs = 1;
  } else {
    return FALSE;
  }

  Args       = Str + OpenParen + 1;
  ArgsLen    = CloseParen - (OpenParen + 1);
  ArgCount   = 0;
  TokenStart = 0;

  for (Pos = 0; Pos <= ArgsLen; Pos++) {
    if ((Pos == ArgsLen) || (Args[Pos] == ',')) {
      if (ArgCount >= ExpectedArgs) {
        return FALSE;
      }

      if (!ParseUint64 (Args + TokenStart, Pos - TokenStart, &ParsedArgs[ArgCount])) {
        return FALSE;
      }

      ArgCount++;
      TokenStart = Pos + 1;
    }
  }

  if (ArgCount != ExpectedArgs) {
    return FALSE;
  }

  switch (Op->Type) {
    case SdMmcRegOpPciWrite8:
      if ((ParsedArgs[0] >= 0x1000) || (ParsedArgs[1] > 0xFF) || (ParsedArgs[2] > 0xFF)) {
        return FALSE;
      }

      Op->Offset = (UINT32)ParsedArgs[0];
      Op->Arg1   = (UINT32)ParsedArgs[1];
      Op->Arg2   = (UINT32)ParsedArgs[2];
      break;

    case SdMmcRegOpPciWrite16:
      if ((ParsedArgs[0] >= 0x1000) || ((ParsedArgs[0] & 1) != 0) ||
          (ParsedArgs[1] > 0xFFFF) || (ParsedArgs[2] > 0xFFFF))
      {
        return FALSE;
      }

      Op->Offset = (UINT32)ParsedArgs[0];
      Op->Arg1   = (UINT32)ParsedArgs[1];
      Op->Arg2   = (UINT32)ParsedArgs[2];
      break;

    case SdMmcRegOpPciWrite32:
      if ((ParsedArgs[0] >= 0x1000) || ((ParsedArgs[0] & 3) != 0) ||
          (ParsedArgs[1] > MAX_UINT32) || (ParsedArgs[2] > MAX_UINT32))
      {
        return FALSE;
      }

      Op->Offset = (UINT32)ParsedArgs[0];
      Op->Arg1   = (UINT32)ParsedArgs[1];
      Op->Arg2   = (UINT32)ParsedArgs[2];
      break;

    case SdMmcRegOpMmioWrite8:
      if ((ParsedArgs[0] > 5) || (ParsedArgs[1] > MAX_UINT32) ||
          (ParsedArgs[2] > 0xFF) || (ParsedArgs[3] > 0xFF))
      {
        return FALSE;
      }

      Op->Bar    = (UINT8)ParsedArgs[0];
      Op->Offset = (UINT32)ParsedArgs[1];
      Op->Arg1   = (UINT32)ParsedArgs[2];
      Op->Arg2   = (UINT32)ParsedArgs[3];
      break;

    case SdMmcRegOpMmioWrite32:
      if ((ParsedArgs[0] > 5) || (ParsedArgs[1] > MAX_UINT32) || ((ParsedArgs[1] & 3) != 0) ||
          (ParsedArgs[2] > MAX_UINT32) || (ParsedArgs[3] > MAX_UINT32))
      {
        return FALSE;
      }

      Op->Bar    = (UINT8)ParsedArgs[0];
      Op->Offset = (UINT32)ParsedArgs[1];
      Op->Arg1   = (UINT32)ParsedArgs[2];
      Op->Arg2   = (UINT32)ParsedArgs[3];
      break;

    case SdMmcRegOpMmioPoll32:
      if ((ParsedArgs[0] > 5) || (ParsedArgs[1] > MAX_UINT32) || ((ParsedArgs[1] & 3) != 0) ||
          (ParsedArgs[2] > MAX_UINT32) || (ParsedArgs[3] > MAX_UINT32) ||
          (ParsedArgs[4] > SD_MMC_CONFIG_MAX_POLL_US))
      {
        return FALSE;
      }

      Op->Bar       = (UINT8)ParsedArgs[0];
      Op->Offset    = (UINT32)ParsedArgs[1];
      Op->Arg1      = (UINT32)ParsedArgs[2];
      Op->Arg2      = (UINT32)ParsedArgs[3];
      Op->TimeoutUs = (UINT32)ParsedArgs[4];
      break;

    case SdMmcRegOpStallUs:
      if (ParsedArgs[0] > SD_MMC_CONFIG_MAX_STALL_US) {
        return FALSE;
      }

      Op->Arg1 = (UINT32)ParsedArgs[0];
      break;

    default:
      return FALSE;
  }

  return TRUE;
}

STATIC
BOOLEAN
ParseRegOpList (
  IN  CONST CHAR8         *Str,
  IN  UINTN               Len,
  OUT SD_MMC_REG_OP_LIST  *OpList,
  IN OUT UINTN            *WarningCount
  )
{
  UINTN          Pos;
  UINTN          TokenStart;
  CONST CHAR8    *Token;
  UINTN          TokenLen;
  SD_MMC_REG_OP  Op;

  ZeroMem (OpList, sizeof (*OpList));
  TokenStart = 0;

  for (Pos = 0; Pos <= Len; Pos++) {
    if ((Pos == Len) || (Str[Pos] == ';')) {
      Token    = Str + TokenStart;
      TokenLen = Pos - TokenStart;
      TrimSpan (&Token, &TokenLen);
      if (TokenLen > 0) {
        if (OpList->Count >= SD_MMC_CONFIG_MAX_REG_OPS) {
          (*WarningCount)++;
          break;
        }

        if (ParseSingleRegOp (Token, TokenLen, &Op)) {
          OpList->Ops[OpList->Count++] = Op;
        } else {
          (*WarningCount)++;
        }
      }

      TokenStart = Pos + 1;
    }
  }

  return (OpList->Count > 0);
}

STATIC
SD_MMC_CONFIG_ENTRY *
SelectSection (
  IN OUT SD_MMC_CONFIG_TABLE  *Table,
  IN     CONST CHAR8          *Header,
  IN     UINTN                Len
  )
{
  UINT64               V;
  UINT64               D;
  UINT64               Sv;
  UINT64               Sd;
  GUID                 SpiGuid;
  SD_MMC_CONFIG_ENTRY  *Entry;
  UINTN                Index;

  TrimSpan (&Header, &Len);

  if (EqualsIgnoreCaseN (Header, Len, "default")) {
    Table->HasDefault          = TRUE;
    Table->DefaultEntry.Type   = SdMmcSectionDefault;
    return &Table->DefaultEntry;
  }

  // [pci:VVVV:DDDD] (13 chars)
  if ((Len == 13) && EqualsIgnoreCaseN (Header, 4, "pci:") && (Header[8] == ':')) {
    if (!ParseHexFixed (Header + 4, 4, &V) || !ParseHexFixed (Header + 9, 4, &D)) {
      return NULL;
    }

    for (Index = 0; Index < Table->SectionCount; Index++) {
      Entry = &Table->Sections[Index];
      if ((Entry->Type == SdMmcSectionPciDev) &&
          (Entry->VendorId == (UINT16)V) &&
          (Entry->DeviceId == (UINT16)D))
      {
        return Entry;
      }
    }

    if (Table->SectionCount >= SD_MMC_CONFIG_MAX_SECTIONS) {
      return NULL;
    }

    Entry           = &Table->Sections[Table->SectionCount++];
    ZeroMem (Entry, sizeof (*Entry));
    Entry->Type     = SdMmcSectionPciDev;
    Entry->VendorId = (UINT16)V;
    Entry->DeviceId = (UINT16)D;
    return Entry;
  }

  // [pci:VVVV:DDDD:SSSS:PPPP] (23 chars)
  if ((Len == 23) && EqualsIgnoreCaseN (Header, 4, "pci:") &&
      (Header[8] == ':') && (Header[13] == ':') && (Header[18] == ':'))
  {
    if (!ParseHexFixed (Header + 4, 4, &V) ||
        !ParseHexFixed (Header + 9, 4, &D) ||
        !ParseHexFixed (Header + 14, 4, &Sv) ||
        !ParseHexFixed (Header + 19, 4, &Sd))
    {
      return NULL;
    }

    for (Index = 0; Index < Table->SectionCount; Index++) {
      Entry = &Table->Sections[Index];
      if ((Entry->Type == SdMmcSectionPciSubsys) &&
          (Entry->VendorId == (UINT16)V) &&
          (Entry->DeviceId == (UINT16)D) &&
          (Entry->SubsysVendorId == (UINT16)Sv) &&
          (Entry->SubsysDeviceId == (UINT16)Sd))
      {
        return Entry;
      }
    }

    if (Table->SectionCount >= SD_MMC_CONFIG_MAX_SECTIONS) {
      return NULL;
    }

    Entry                 = &Table->Sections[Table->SectionCount++];
    ZeroMem (Entry, sizeof (*Entry));
    Entry->Type           = SdMmcSectionPciSubsys;
    Entry->VendorId       = (UINT16)V;
    Entry->DeviceId       = (UINT16)D;
    Entry->SubsysVendorId = (UINT16)Sv;
    Entry->SubsysDeviceId = (UINT16)Sd;
    return Entry;
  }

  // [spi:XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX] (40 chars)
  if ((Len == 40) && EqualsIgnoreCaseN (Header, 4, "spi:")) {
    if (!ParseGuidString (Header + 4, 36, &SpiGuid)) {
      return NULL;
    }

    for (Index = 0; Index < Table->SectionCount; Index++) {
      Entry = &Table->Sections[Index];
      if ((Entry->Type == SdMmcSectionSpiGuid) && CompareGuid (&Entry->SpiDriverGuid, &SpiGuid)) {
        return Entry;
      }
    }

    if (Table->SectionCount >= SD_MMC_CONFIG_MAX_SECTIONS) {
      return NULL;
    }

    Entry = &Table->Sections[Table->SectionCount++];
    ZeroMem (Entry, sizeof (*Entry));
    Entry->Type = SdMmcSectionSpiGuid;
    CopyGuid (&Entry->SpiDriverGuid, &SpiGuid);
    return Entry;
  }

  return NULL;
}

STATIC
VOID
ApplyKeyValue (
  IN OUT SD_MMC_CONFIG_ENTRY  *Entry,
  IN     CONST CHAR8          *Key,
  IN     UINTN                KeyLen,
  IN     CONST CHAR8          *Val,
  IN     UINTN                ValLen,
  IN OUT UINTN                *WarningCount
  )
{
  BOOLEAN  BoolVal;
  UINT64   NumVal;

  TrimSpan (&Key, &KeyLen);
  TrimSpan (&Val, &ValLen);

  if (EqualsIgnoreCaseN (Key, KeyLen, "Ignore")) {
    if (ParseBoolean (Val, ValLen, &BoolVal)) {
      Entry->Ignore     = BoolVal;
      Entry->FieldMask |= SD_MMC_CFG_HAS_IGNORE;
      return;
    }
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "BaseClockMHz")) {
    if (ParseUint64 (Val, ValLen, &NumVal) && (NumVal <= MAX_UINT32)) {
      Entry->BaseClockMHz = (UINT32)NumVal;
      Entry->FieldMask   |= SD_MMC_CFG_HAS_BASE_CLOCK_MHZ;
      return;
    }
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "MaxClockMHz")) {
    if (ParseUint64 (Val, ValLen, &NumVal) && (NumVal <= MAX_UINT32)) {
      Entry->MaxClockMHz = (UINT32)NumVal;
      Entry->FieldMask  |= SD_MMC_CFG_HAS_MAX_CLOCK_MHZ;
      return;
    }
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "MaxBusWidth")) {
    if (ParseUint64 (Val, ValLen, &NumVal) &&
        ((NumVal == 0) || (NumVal == 1) || (NumVal == 4) || (NumVal == 8)))
    {
      Entry->MaxBusWidth = (UINT8)NumVal;
      Entry->FieldMask  |= SD_MMC_CFG_HAS_MAX_BUS_WIDTH;
      return;
    }
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "DisableUhs")) {
    if (ParseBoolean (Val, ValLen, &BoolVal)) {
      Entry->DisableUhs = BoolVal;
      Entry->FieldMask |= SD_MMC_CFG_HAS_DISABLE_UHS;
      return;
    }
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "DisableHighSpeed")) {
    if (ParseBoolean (Val, ValLen, &BoolVal)) {
      Entry->DisableHighSpeed = BoolVal;
      Entry->FieldMask       |= SD_MMC_CFG_HAS_DISABLE_HIGH_SPEED;
      return;
    }
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "DisableAdma2")) {
    if (ParseBoolean (Val, ValLen, &BoolVal)) {
      Entry->DisableAdma2 = BoolVal;
      Entry->FieldMask   |= SD_MMC_CFG_HAS_DISABLE_ADMA2;
      return;
    }
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "ForcePio")) {
    if (ParseBoolean (Val, ValLen, &BoolVal)) {
      Entry->ForcePio   = BoolVal;
      Entry->FieldMask |= SD_MMC_CFG_HAS_FORCE_PIO;
      return;
    }
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "CapClearMask")) {
    if (ParseUint64 (Val, ValLen, &NumVal)) {
      Entry->CapClearMask = NumVal;
      Entry->FieldMask   |= SD_MMC_CFG_HAS_CAP_CLEAR_MASK;
      return;
    }
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "CapSetMask")) {
    if (ParseUint64 (Val, ValLen, &NumVal)) {
      Entry->CapSetMask = NumVal;
      Entry->FieldMask |= SD_MMC_CFG_HAS_CAP_SET_MASK;
      return;
    }
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "PowerOnDelayMs")) {
    if (ParseUint64 (Val, ValLen, &NumVal)) {
      Entry->PowerOnDelayMs = (NumVal > SD_MMC_CONFIG_MAX_POWER_MS)
                              ? SD_MMC_CONFIG_MAX_POWER_MS
                              : (UINT32)NumVal;
      Entry->FieldMask |= SD_MMC_CFG_HAS_POWER_ON_DELAY_MS;
      return;
    }
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "ResetDelayUs")) {
    if (ParseUint64 (Val, ValLen, &NumVal)) {
      Entry->ResetDelayUs = (NumVal > SD_MMC_CONFIG_MAX_RESET_US)
                            ? SD_MMC_CONFIG_MAX_RESET_US
                            : (UINT32)NumVal;
      Entry->FieldMask |= SD_MMC_CFG_HAS_RESET_DELAY_US;
      return;
    }
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "CsDelayUs")) {
    if (ParseUint64 (Val, ValLen, &NumVal)) {
      Entry->CsDelayUs = (NumVal > SD_MMC_CONFIG_MAX_CS_US)
                         ? SD_MMC_CONFIG_MAX_CS_US
                         : (UINT32)NumVal;
      Entry->FieldMask |= SD_MMC_CFG_HAS_CS_DELAY_US;
      return;
    }
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "ForceCrcCheck")) {
    if (ParseBoolean (Val, ValLen, &BoolVal)) {
      Entry->ForceCrcCheck = BoolVal;
      Entry->FieldMask    |= SD_MMC_CFG_HAS_FORCE_CRC_CHECK;
      return;
    }
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "ForceCardPresent")) {
    if (ParseBoolean (Val, ValLen, &BoolVal)) {
      Entry->ForceCardPresent = BoolVal;
      Entry->FieldMask       |= SD_MMC_CFG_HAS_FORCE_CARD_PRESENT;
      return;
    }
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "ResetPre")) {
    if (ParseRegOpList (Val, ValLen, &Entry->ResetPreOps, WarningCount)) {
      Entry->FieldMask |= SD_MMC_CFG_HAS_RESET_PRE_OPS;
    }

    return;
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "ResetPost")) {
    if (ParseRegOpList (Val, ValLen, &Entry->ResetPostOps, WarningCount)) {
      Entry->FieldMask |= SD_MMC_CFG_HAS_RESET_POST_OPS;
    }

    return;
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "InitHostPre")) {
    if (ParseRegOpList (Val, ValLen, &Entry->InitHostPreOps, WarningCount)) {
      Entry->FieldMask |= SD_MMC_CFG_HAS_INIT_HOST_PRE_OPS;
    }

    return;
  } else if (EqualsIgnoreCaseN (Key, KeyLen, "InitHostPost")) {
    if (ParseRegOpList (Val, ValLen, &Entry->InitHostPostOps, WarningCount)) {
      Entry->FieldMask |= SD_MMC_CFG_HAS_INIT_HOST_POST_OPS;
    }

    return;
  }

  (*WarningCount)++;
}

STATIC
VOID
SetBuiltinDefaults (
  OUT SD_MMC_CONFIG_ENTRY  *Entry
  )
{
  ZeroMem (Entry, sizeof (*Entry));
  Entry->PowerOnDelayMs = 10;
  Entry->ResetDelayUs   = 100;
  Entry->CsDelayUs      = 5;
  Entry->ForceCrcCheck  = TRUE;
}

STATIC
VOID
MergeEntry (
  IN OUT SD_MMC_CONFIG_ENTRY        *Dest,
  IN     CONST SD_MMC_CONFIG_ENTRY  *Src
  )
{
  if ((Src->FieldMask & SD_MMC_CFG_HAS_IGNORE) != 0) {
    Dest->Ignore = Src->Ignore;
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_BASE_CLOCK_MHZ) != 0) {
    Dest->BaseClockMHz = Src->BaseClockMHz;
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_MAX_CLOCK_MHZ) != 0) {
    Dest->MaxClockMHz = Src->MaxClockMHz;
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_MAX_BUS_WIDTH) != 0) {
    Dest->MaxBusWidth = Src->MaxBusWidth;
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_DISABLE_UHS) != 0) {
    Dest->DisableUhs = Src->DisableUhs;
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_DISABLE_HIGH_SPEED) != 0) {
    Dest->DisableHighSpeed = Src->DisableHighSpeed;
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_DISABLE_ADMA2) != 0) {
    Dest->DisableAdma2 = Src->DisableAdma2;
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_FORCE_PIO) != 0) {
    Dest->ForcePio = Src->ForcePio;
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_CAP_CLEAR_MASK) != 0) {
    Dest->CapClearMask = Src->CapClearMask;
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_CAP_SET_MASK) != 0) {
    Dest->CapSetMask = Src->CapSetMask;
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_POWER_ON_DELAY_MS) != 0) {
    Dest->PowerOnDelayMs = Src->PowerOnDelayMs;
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_RESET_DELAY_US) != 0) {
    Dest->ResetDelayUs = Src->ResetDelayUs;
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_CS_DELAY_US) != 0) {
    Dest->CsDelayUs = Src->CsDelayUs;
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_FORCE_CRC_CHECK) != 0) {
    Dest->ForceCrcCheck = Src->ForceCrcCheck;
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_FORCE_CARD_PRESENT) != 0) {
    Dest->ForceCardPresent = Src->ForceCardPresent;
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_RESET_PRE_OPS) != 0) {
    CopyMem (&Dest->ResetPreOps, &Src->ResetPreOps, sizeof (Dest->ResetPreOps));
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_RESET_POST_OPS) != 0) {
    CopyMem (&Dest->ResetPostOps, &Src->ResetPostOps, sizeof (Dest->ResetPostOps));
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_INIT_HOST_PRE_OPS) != 0) {
    CopyMem (&Dest->InitHostPreOps, &Src->InitHostPreOps, sizeof (Dest->InitHostPreOps));
  }

  if ((Src->FieldMask & SD_MMC_CFG_HAS_INIT_HOST_POST_OPS) != 0) {
    CopyMem (&Dest->InitHostPostOps, &Src->InitHostPostOps, sizeof (Dest->InitHostPostOps));
  }

  Dest->FieldMask |= Src->FieldMask;
}

VOID
EFIAPI
SdMmcConfigInitTable (
  OUT SD_MMC_CONFIG_TABLE  *Table
  )
{
  if (Table == NULL) {
    return;
  }

  ZeroMem (Table, sizeof (*Table));
}

EFI_STATUS
EFIAPI
SdMmcConfigParseBuffer (
  IN     CONST CHAR8          *Buffer,
  IN     UINTN                BufferSize,
  IN OUT SD_MMC_CONFIG_TABLE  *Table
  )
{
  UINTN                Pos;
  UINTN                LineStart;
  UINTN                LineLen;
  CONST CHAR8          *Line;
  UINTN                EqPos;
  UINTN                CommentPos;
  BOOLEAN              IsRegOpKey;
  SD_MMC_CONFIG_ENTRY  *CurrentSection;

  if ((Table == NULL) || ((Buffer == NULL) && (BufferSize > 0))) {
    return EFI_INVALID_PARAMETER;
  }

  if (BufferSize > SD_MMC_CONFIG_MAX_FILE_SIZE) {
    return EFI_BAD_BUFFER_SIZE;
  }

  SdMmcConfigInitTable (Table);
  Table->Loaded  = TRUE;
  CurrentSection = NULL;
  Pos            = 0;

  // Skip optional UTF-8 BOM (EF BB BF)
  if ((BufferSize >= 3) &&
      ((UINT8)Buffer[0] == 0xEF) &&
      ((UINT8)Buffer[1] == 0xBB) &&
      ((UINT8)Buffer[2] == 0xBF))
  {
    Pos = 3;
  }

  while (Pos < BufferSize) {
    LineStart = Pos;
    while ((Pos < BufferSize) && (Buffer[Pos] != '\n')) {
      Pos++;
    }

    Line    = Buffer + LineStart;
    LineLen = Pos - LineStart;
    if ((Pos < BufferSize) && (Buffer[Pos] == '\n')) {
      Pos++;
    }

    TrimSpan (&Line, &LineLen);
    if ((LineLen == 0) || (Line[0] == '#') || (Line[0] == ';')) {
      continue;
    }

    // Strip inline '#' comments unconditionally; strip inline ';' comments only if not a RegOpList key
    CommentPos = LineLen;
    for (EqPos = 0; EqPos < LineLen; EqPos++) {
      if (Line[EqPos] == '#') {
        CommentPos = EqPos;
        break;
      }
    }

    LineLen = CommentPos;
    TrimSpan (&Line, &LineLen);
    if (LineLen == 0) {
      continue;
    }

    if (Line[0] == '[') {
      if (Line[LineLen - 1] != ']') {
        Table->WarningCount++;
        CurrentSection = NULL;
        continue;
      }

      CurrentSection = SelectSection (Table, Line + 1, LineLen - 2);
      if (CurrentSection == NULL) {
        Table->WarningCount++;
      }

      continue;
    }

    if (CurrentSection == NULL) {
      Table->WarningCount++;
      continue;
    }

    EqPos = LineLen;
    for (CommentPos = 0; CommentPos < LineLen; CommentPos++) {
      if (Line[CommentPos] == '=') {
        EqPos = CommentPos;
        break;
      }
    }

    if ((EqPos == 0) || (EqPos == LineLen)) {
      Table->WarningCount++;
      continue;
    }

    {
      CONST CHAR8  *Key    = Line;
      UINTN        KeyLen  = EqPos;
      CONST CHAR8  *Val    = Line + EqPos + 1;
      UINTN        ValLen  = LineLen - EqPos - 1;

      TrimSpan (&Key, &KeyLen);
      IsRegOpKey = EqualsIgnoreCaseN (Key, KeyLen, "ResetPre") ||
                   EqualsIgnoreCaseN (Key, KeyLen, "ResetPost") ||
                   EqualsIgnoreCaseN (Key, KeyLen, "InitHostPre") ||
                   EqualsIgnoreCaseN (Key, KeyLen, "InitHostPost");

      if (!IsRegOpKey) {
        for (CommentPos = 0; CommentPos < ValLen; CommentPos++) {
          if (Val[CommentPos] == ';') {
            ValLen = CommentPos;
            break;
          }
        }
      }

      ApplyKeyValue (CurrentSection, Key, KeyLen, Val, ValLen, &Table->WarningCount);
    }
  }

  return EFI_SUCCESS;
}

BOOLEAN
EFIAPI
SdMmcConfigResolvePci (
  IN  CONST SD_MMC_CONFIG_TABLE  *Table,
  IN  UINT16                     VendorId,
  IN  UINT16                     DeviceId,
  IN  UINT16                     SubsysVendorId,
  IN  UINT16                     SubsysDeviceId,
  OUT SD_MMC_CONFIG_ENTRY        *Effective
  )
{
  CONST SD_MMC_CONFIG_ENTRY  *DevMatch;
  CONST SD_MMC_CONFIG_ENTRY  *SubsysMatch;
  UINTN                      Index;
  BOOLEAN                    Matched;

  SetBuiltinDefaults (Effective);
  if (Table == NULL) {
    return FALSE;
  }

  Matched = FALSE;
  if (Table->HasDefault) {
    MergeEntry (Effective, &Table->DefaultEntry);
    Matched = TRUE;
  }

  DevMatch    = NULL;
  SubsysMatch = NULL;
  for (Index = 0; Index < Table->SectionCount; Index++) {
    CONST SD_MMC_CONFIG_ENTRY  *Entry = &Table->Sections[Index];

    if ((Entry->Type == SdMmcSectionPciDev) &&
        (Entry->VendorId == VendorId) &&
        (Entry->DeviceId == DeviceId))
    {
      DevMatch = Entry;
    } else if ((Entry->Type == SdMmcSectionPciSubsys) &&
               (Entry->VendorId == VendorId) &&
               (Entry->DeviceId == DeviceId) &&
               (Entry->SubsysVendorId == SubsysVendorId) &&
               (Entry->SubsysDeviceId == SubsysDeviceId))
    {
      SubsysMatch = Entry;
    }
  }

  if (DevMatch != NULL) {
    MergeEntry (Effective, DevMatch);
    Matched = TRUE;
  }

  if (SubsysMatch != NULL) {
    MergeEntry (Effective, SubsysMatch);
    Matched = TRUE;
  }

  return Matched;
}

BOOLEAN
EFIAPI
SdMmcConfigResolveSpi (
  IN  CONST SD_MMC_CONFIG_TABLE  *Table,
  IN  CONST GUID                 *SpiDriverGuid,
  OUT SD_MMC_CONFIG_ENTRY        *Effective
  )
{
  UINTN    Index;
  BOOLEAN  Matched;

  SetBuiltinDefaults (Effective);
  if (Table == NULL) {
    return FALSE;
  }

  Matched = FALSE;
  if (Table->HasDefault) {
    MergeEntry (Effective, &Table->DefaultEntry);
    Matched = TRUE;
  }

  if (SpiDriverGuid != NULL) {
    for (Index = 0; Index < Table->SectionCount; Index++) {
      CONST SD_MMC_CONFIG_ENTRY  *Entry = &Table->Sections[Index];

      if ((Entry->Type == SdMmcSectionSpiGuid) &&
          CompareGuid (&Entry->SpiDriverGuid, SpiDriverGuid))
      {
        MergeEntry (Effective, Entry);
        Matched = TRUE;
        break;
      }
    }
  }

  return Matched;
}
