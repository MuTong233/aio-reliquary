#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

CLEAN_CONFIG=0
NO_NVS_IMPORT=0
BACKUP_DIR="${FOLOTOY_BACKUP_DIR:-${HOME}/Documents/FoloToy恢复出厂备份}"

usage() {
    cat <<EOF
Usage: $(basename "$0") [options]

Build aio-reliquary firmware, generate the clean merged image, and optionally
merge local NVS calibration/settings from a FoloToy vendor backup.

Options:
  --clean-config        Remove sdkconfig so Kconfig regenerates from sdkconfig.defaults
  --backup-dir <dir>    Override vendor backup directory
                        (default: \${FOLOTOY_BACKUP_DIR:-\$HOME/Documents/FoloToy恢复出厂备份})
  --no-nvs-import       Skip importing NVS from backup
  -h, --help            Show this help message
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --clean-config)
            CLEAN_CONFIG=1
            shift
            ;;
        --no-nvs-import)
            NO_NVS_IMPORT=1
            shift
            ;;
        --backup-dir)
            if [[ $# -lt 2 ]]; then
                echo "ERROR: --backup-dir requires an argument" >&2
                exit 2
            fi
            BACKUP_DIR="$2"
            shift 2
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "ERROR: Unknown option: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

cd "${REPO_ROOT}"

if ! command -v idf.py >/dev/null 2>&1; then
    if [[ -f "${HOME}/.espressif/tools/activate_idf_v6.1.1.sh" ]]; then
        # activate_idf_v6.1.1.sh checks $ZSH_VERSION without default under bash
        set +u
        # shellcheck disable=SC1091
        source "${HOME}/.espressif/tools/activate_idf_v6.1.1.sh"
        set -u
    elif [[ -n "${IDF_PATH:-}" && -f "${IDF_PATH}/export.sh" ]]; then
        set +u
        # shellcheck disable=SC1091
        source "${IDF_PATH}/export.sh"
        set -u
    else
        echo "ERROR: idf.py not found and ESP-IDF v6.1.1 activation script is missing." >&2
        exit 1
    fi
fi

if [[ "${CLEAN_CONFIG}" -eq 1 ]]; then
    echo "Removing sdkconfig to regenerate from sdkconfig.defaults..."
    rm -f "${REPO_ROOT}/sdkconfig"
fi

idf.py build
idf.py merge-bin -o aio-reliquary-full.bin

LOCAL_WITH_NVS="${REPO_ROOT}/build/aio-reliquary-local-with-nvs.bin"
IMPORTED_DIR="${REPO_ROOT}/build/imported"

if [[ "${NO_NVS_IMPORT}" -eq 0 ]]; then
    python3 "${REPO_ROOT}/tools/import_backup_nvs.py" \
        --optional \
        --backup-dir "${BACKUP_DIR}" \
        --partitions "${REPO_ROOT}/partitions.csv" \
        --out-dir "${IMPORTED_DIR}"
fi

if [[ "${NO_NVS_IMPORT}" -eq 0 && -f "${IMPORTED_DIR}/manifest.json" && -f "${IMPORTED_DIR}/nvs.bin" ]]; then
    mapfile -t MERGE_ARGS < <(python3 -c "
import json, pathlib
m = json.loads(pathlib.Path('${IMPORTED_DIR}/manifest.json').read_text())
print(hex(m['nvs_offset']))
print(m['nvs_path'])
if 'phy_init_path' in m:
    print(hex(m['phy_init_offset']))
    print(m['phy_init_path'])
")
    (
        cd "${REPO_ROOT}/build"
        python -m esptool --chip esp32c3 merge-bin \
            -o aio-reliquary-local-with-nvs.bin -f raw \
            --flash-mode dio --flash-freq 80m --flash-size 8MB \
            0x0 bootloader/bootloader.bin \
            0x8000 partition_table/partition-table.bin \
            "${MERGE_ARGS[@]}" \
            0x10000 aio-reliquary.bin
    )
else
    rm -f "${LOCAL_WITH_NVS}"
    rm -rf "${IMPORTED_DIR}"
fi

python3 - <<'PY'
import hashlib, json, pathlib

b = pathlib.Path("build")
boot = (b / "bootloader/bootloader.bin").read_bytes()
part = (b / "partition_table/partition-table.bin").read_bytes()
app = (b / "aio-reliquary.bin").read_bytes()
assert app[0] == 0xE9, "aio-reliquary.bin missing ESP magic 0xE9"

def verify_image(path: pathlib.Path, extra: list[tuple[int, bytes]] | None = None) -> None:
    data = path.read_bytes()
    assert len(data) <= 8 * 1024 * 1024, f"{path} exceeds 8 MB"
    assert data[0:len(boot)] == boot, f"{path}: bootloader mismatch"
    assert data[0x8000:0x8000 + len(part)] == part, f"{path}: partition table mismatch"
    assert data[0x10000:0x10000 + len(app)] == app, f"{path}: app mismatch"
    for off, blob in (extra or []):
        assert data[off:off + len(blob)] == blob, f"{path}: region at 0x{off:x} mismatch"
    sha = hashlib.sha256(data).hexdigest()
    print(f"Verified {path}: {len(data)} bytes, sha256={sha}")

verify_image(b / "aio-reliquary-full.bin")

local_nvs = b / "aio-reliquary-local-with-nvs.bin"
manifest_path = b / "imported/manifest.json"
if local_nvs.is_file() and manifest_path.is_file():
    m = json.loads(manifest_path.read_text(encoding="utf-8"))
    extra = [(int(m["nvs_offset"]), pathlib.Path(m["nvs_path"]).read_bytes())]
    if "phy_init_path" in m:
        extra.append((int(m["phy_init_offset"]), pathlib.Path(m["phy_init_path"]).read_bytes()))
    verify_image(local_nvs, extra)
PY

idf.py size

echo ""
echo "=== Build Artifacts ==="
echo "  Clean (shareable): build/aio-reliquary-full.bin"
if [[ -f "${LOCAL_WITH_NVS}" ]]; then
    echo "  Local-only (with imported NVS, DO NOT SHARE): build/aio-reliquary-local-with-nvs.bin"
fi
echo "Note: Flashing is manual and requires explicit user approval."
