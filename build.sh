#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECTS_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
EDK2_DIR="${PROJECTS_DIR}/edk2"
ARCH="${1:-X64}"
TARGET="${2:-RELEASE}"
BUILD_EXAMPLES="${BUILD_EXAMPLES:-FALSE}"

cd "${EDK2_DIR}"
export WORKSPACE="${EDK2_DIR}"
export EDK_TOOLS_PATH="${EDK2_DIR}/BaseTools"
export PACKAGES_PATH="${PROJECTS_DIR}:${EDK2_DIR}"
# shellcheck disable=SC1091
set +u
set --
source edksetup.sh
export EDK_TOOLS_PATH="${EDK2_DIR}/BaseTools"
export PATH="${EDK_TOOLS_PATH}/BinWrappers/PosixLike:${PATH}"
set -u

build -p SdSpiBlockDxe/SdSpiBlockDxe.dsc -a "${ARCH}" -b "${TARGET}" -t GCC -n "$(nproc)" -D "BUILD_EXAMPLES=${BUILD_EXAMPLES}"

OUT_DIR="${EDK2_DIR}/Build/SdSpiBlockDxe/${TARGET}_GCC/${ARCH}"
echo ""
echo "Build complete (${ARCH} / ${TARGET}, BUILD_EXAMPLES=${BUILD_EXAMPLES}). Drivers:"
ls -lh \
  "${OUT_DIR}/SdMmcConfigOverrideDxe.efi" \
  "${OUT_DIR}/SdMmcPciHcDxe.efi" \
  "${OUT_DIR}/SdDxe.efi" \
  "${OUT_DIR}/SdSpiBlockDxe.efi"
if [[ "${BUILD_EXAMPLES}" == "TRUE" ]]; then
  ls -lh "${OUT_DIR}/RtsxPciPassThruDxe.efi"
fi
