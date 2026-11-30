#!/data/data/com.termux/files/usr/bin/bash
set -euo pipefail

usage() {
  echo "Usage: $0 /path/to/Firmware.zip [output-directory]"
  echo "Keys must be stored privately in ~/.switch/prod.keys."
  echo "Optional ~/.switch/title.keys is loaded automatically by NSTool."
}

if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
  usage
  exit 2
fi

INPUT="$(realpath "$1")"
OUT="${2:-$HOME/storage/shared/SwitchFirmwareExtracted}"
OUT="$(mkdir -p "$OUT" && realpath "$OUT")"
KEYS="$HOME/.switch/prod.keys"

command -v nstool >/dev/null 2>&1 || {
  echo "NSTool is not installed. Run tools/build-nstool-termux.sh first."
  exit 1
}
command -v python >/dev/null 2>&1 || {
  echo "Python is missing. Run: pkg install python"
  exit 1
}
command -v unzip >/dev/null 2>&1 || {
  echo "unzip is missing. Run: pkg install unzip"
  exit 1
}
[ -s "$INPUT" ] || { echo "Input ZIP is missing or empty: $INPUT"; exit 1; }
[ -s "$KEYS" ] || {
  echo "Missing $KEYS. Copy your own legally obtained prod.keys there."
  exit 1
}

WORK="$(mktemp -d "${TMPDIR:-$PREFIX/tmp}/switch-fw.XXXXXX")"
cleanup() { rm -rf "$WORK"; }
trap cleanup EXIT

mkdir -p "$OUT/nca"
echo "Validating archive paths, links, entry count and expanded size..."
python - "$INPUT" <<'PY'
import pathlib, sys, zipfile
with zipfile.ZipFile(sys.argv[1]) as z:
    items = z.infolist()
    if len(items) > 100000:
        raise SystemExit("Archive has more than 100,000 entries")
    total = 0
    for item in items:
        p = pathlib.PurePosixPath(item.filename)
        if p.is_absolute() or ".." in p.parts or "\\" in item.filename:
            raise SystemExit("Unsafe archive path: " + item.filename)
        mode = (item.external_attr >> 16) & 0o170000
        if mode == 0o120000:
            raise SystemExit("Archive symlinks are not accepted")
        total += item.file_size
        if total > 40 * 1024**3:
            raise SystemExit("Expanded archive exceeds 40 GiB safety limit")
    print(f"{len(items)} entries; expanded size {total:,} bytes")
PY

echo "Extracting ZIP into temporary storage..."
unzip -q "$INPUT" -d "$WORK/unpacked"

mapfile -d '' NCA_FILES < <(find "$WORK/unpacked" -type f -iname '*.nca' -print0)
if [ "${#NCA_FILES[@]}" -eq 0 ]; then
  echo "No .nca files found in the ZIP."
  exit 1
fi

printf 'Found %s NCA files.\n' "${#NCA_FILES[@]}" | tee "$OUT/summary.txt"
SUCCESS=0
FAILED=0

for FILE in "${NCA_FILES[@]}"; do
  NAME="$(basename "$FILE")"
  DEST="$OUT/nca/${NAME%.nca}"
  mkdir -p "$DEST"
  echo "Inspecting: $NAME"

  nstool -k "$KEYS" --showkeys "$FILE" > "$DEST/nstool-info.log" 2>&1 || true

  if nstool -k "$KEYS" -x "$DEST/filesystem" "$FILE" \
      > "$DEST/nstool-extract.log" 2>&1; then
    SUCCESS=$((SUCCESS + 1))
    printf 'OK   %s\n' "$NAME" >> "$OUT/nca-results.txt"
  else
    FAILED=$((FAILED + 1))
    printf 'FAIL %s\n' "$NAME" >> "$OUT/nca-results.txt"
    echo "Extraction failed for $NAME; see $DEST/nstool-extract.log"
  fi
done

find "$WORK/unpacked" -type f -iname '*.cnmt' -print0 |
while IFS= read -r -d '' META; do
  NAME="$(basename "$META")"
  nstool -t cnmt "$META" > "$OUT/${NAME}.txt" 2>&1 || true
done

{
  echo
  echo "Successful NCA extractions: $SUCCESS"
  echo "Failed NCA extractions: $FAILED"
} | tee -a "$OUT/summary.txt"

if [ "$SUCCESS" -eq 0 ]; then
  echo "No NCA filesystem was extracted. Check key availability, rights-managed content, and NSTool logs."
  exit 1
fi

(
  cd "$WORK/unpacked"
  find . -type f -print0 | sort -z | xargs -0 -r sha256sum
) > "$OUT/input-sha256-manifest.txt"

echo
echo "Finished. Results: $OUT"
echo "Your key files were not copied into the output directory."
