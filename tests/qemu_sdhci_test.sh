#!/usr/bin/env bash
#
# Automated headless QEMU/OVMF integration test for SdSpiBlockDxe v3.0.0:
#   - Verifies zero-flag loading of SdMmcConfigOverrideDxe.efi + SdMmcPciHcDxe.efi + SdDxe.efi
#   - Verifies both default mode (no SdMmcConfig.ini) and companion-config mode (with SdMmcConfig.ini)
#   - Verifies FAT32 ESP mounting and file read from an emulated PCIe SDHCI SD card
#

set -euo pipefail

export TMPDIR=/tmp

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
EDK2_DIR="$(cd "${PROJECT_DIR}/../edk2" && pwd)"
TARGET="${1:-RELEASE}"
MODE="${2:-both}" # default | config | both

DRIVER_DIR="${EDK2_DIR}/Build/SdSpiBlockDxe/${TARGET}_GCC/X64"
OVMF_CODE="${SCRIPT_DIR}/ovmf-x86_64-4m-code.bin"
OVMF_VARS_SRC="${SCRIPT_DIR}/ovmf-x86_64-4m-vars.bin"
SHELL_EFI="${SCRIPT_DIR}/shellx64.efi"

for f in \
  "${DRIVER_DIR}/SdMmcConfigOverrideDxe.efi" \
  "${DRIVER_DIR}/SdMmcPciHcDxe.efi" \
  "${DRIVER_DIR}/SdDxe.efi" \
  "${OVMF_CODE}" \
  "${OVMF_VARS_SRC}" \
  "${SHELL_EFI}"; do
  if [[ ! -f "${f}" ]]; then
    echo "ERROR: Required file missing: ${f}" >&2
    exit 1
  fi
done

run_case() {
  local case_name="$1"
  local use_config="$2"
  local workdir
  workdir="$(mktemp -d /tmp/sdmmc_qemu_XXXXXX)"
  trap 'rm -rf "${workdir}"' RETURN

  local esp_img="${workdir}/esp.img"
  local sd_img="${workdir}/sdcard.img"
  local ovmf_vars="${workdir}/ovmf_vars.bin"
  local serial_log="${workdir}/serial.log"
  local debug_log="${workdir}/debug.log"

  cp "${OVMF_VARS_SRC}" "${ovmf_vars}"

  # Build boot ESP image (FAT16) containing UEFI Shell + drivers + startup.nsh
  dd if=/dev/zero of="${esp_img}" bs=1M count=16 status=none
  mkfs.fat -F 16 -n "BOOT_ESP" "${esp_img}" >/dev/null
  mmd -i "${esp_img}" ::/EFI ::/EFI/BOOT ::/EFI/Drivers
  mcopy -i "${esp_img}" "${SHELL_EFI}" ::/EFI/BOOT/BOOTX64.EFI
  mcopy -i "${esp_img}" "${DRIVER_DIR}/SdMmcConfigOverrideDxe.efi" ::/EFI/Drivers/SdMmcConfigOverrideDxe.efi
  mcopy -i "${esp_img}" "${DRIVER_DIR}/SdMmcPciHcDxe.efi" ::/EFI/Drivers/SdMmcPciHcDxe.efi
  mcopy -i "${esp_img}" "${DRIVER_DIR}/SdDxe.efi" ::/EFI/Drivers/SdDxe.efi

  if [[ "${use_config}" == "yes" ]]; then
    cat > "${workdir}/SdMmcConfig.ini" <<'EOF'
# Companion config exercising QEMU PCIe SDHCI (1B36:0007)
[default]
PowerOnDelayMs = 5
ResetDelayUs = 50

[pci:1b36:0007]
MaxClockMHz = 25
ForcePio = true
EOF
    mcopy -i "${esp_img}" "${workdir}/SdMmcConfig.ini" ::/EFI/Drivers/SdMmcConfig.ini
  fi

  cat > "${workdir}/startup.nsh" <<'EOF'
@echo -off
echo === SdSpiBlockDxe v3.0.0 QEMU SDHCI Test ===
fs0:
load \EFI\Drivers\SdMmcConfigOverrideDxe.efi
load \EFI\Drivers\SdMmcPciHcDxe.efi
load \EFI\Drivers\SdDxe.efi
connect -r
map -r
for %d in fs0 fs1 fs2 fs3
  if exist %d:\SD_BOOT_MARKER.TXT then
    echo FOUND_SD_VOLUME=%d
    type %d:\SD_BOOT_MARKER.TXT
    echo PASS: SD_BOOT_VERIFIED
    reset -s
  endif
endfor
echo FAIL: SD_BOOT_MARKER_NOT_FOUND
reset -s
EOF
  mcopy -i "${esp_img}" "${workdir}/startup.nsh" ::/startup.nsh

  # Build emulated 64 MiB FAT32 SD card image with marker file
  dd if=/dev/zero of="${sd_img}" bs=1M count=64 status=none
  mkfs.fat -F 32 -n "SD_ESP" "${sd_img}" >/dev/null
  printf 'SD_ESP_READY_V3\r\n' > "${workdir}/SD_BOOT_MARKER.TXT"
  mcopy -i "${sd_img}" "${workdir}/SD_BOOT_MARKER.TXT" ::/SD_BOOT_MARKER.TXT

  echo "[QEMU] Running test case: ${case_name} (config=${use_config})..."
  timeout 25 qemu-system-x86_64 \
    -m 512 \
    -nographic \
    -serial "file:${serial_log}" \
    -debugcon "file:${debug_log}" \
    -global isa-debugcon.iobase=0x402 \
    -monitor none \
    -net none \
    -drive "if=pflash,format=raw,readonly=on,file=${OVMF_CODE}" \
    -drive "if=pflash,format=raw,file=${ovmf_vars}" \
    -drive "file=${esp_img},format=raw,if=virtio" \
    -device "sdhci-pci,id=sdhci0" \
    -drive "if=none,id=sdcard0,file=${sd_img},format=raw" \
    -device "sd-card,drive=sdcard0" \
    >/dev/null 2>&1 || true

  if grep -q "SD_ESP_READY_V3" "${serial_log}" && grep -q "PASS: SD_BOOT_VERIFIED" "${serial_log}"; then
    echo "[QEMU] PASS: ${case_name}"
    tr -cd '\11\12\15\40-\176' < "${serial_log}" | grep -E "SdMmcConfigOverride|FOUND_SD_VOLUME|SD_ESP_READY_V3|PASS:" || true
  else
    echo "[QEMU] FAIL: ${case_name}" >&2
    echo "--- SERIAL ---" >&2
    tr -cd '\11\12\15\40-\176' < "${serial_log}" >&2
    echo "" >&2
    echo "--- DEBUG (last 30 lines) ---" >&2
    tail -n 30 "${debug_log}" >&2 || true
    return 1
  fi
}

if [[ "${MODE}" == "default" || "${MODE}" == "both" ]]; then
  run_case "zero-flag-default-no-ini" "no"
fi

if [[ "${MODE}" == "config" || "${MODE}" == "both" ]]; then
  run_case "companion-ini-quirks-pio" "yes"
fi

echo "ALL QEMU SDHCI INTEGRATION TESTS PASSED"
