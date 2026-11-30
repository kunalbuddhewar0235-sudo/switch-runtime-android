# Local Switch firmware extraction on Android (Termux)

This path avoids GitHub-hosted Actions and does not require adding a payment method. It uses the upstream NSTool source and the user's own firmware/key files.

## Requirements

- Android with Termux installed from a trusted distribution source.
- Enough free internal storage for the ZIP, expanded archive, and extracted files. The script uses temporary storage in Termux's private area; large firmware archives may need several GB free.
- Your own legally obtained `prod.keys`; optional `title.keys`.
- The firmware ZIP you are authorized to inspect.

## 1. Prepare Termux

Open Termux and run:

```sh
termux-setup-storage
```

Grant storage access. Then install and build upstream NSTool:

```sh
pkg update -y
pkg install -y git gh
gh auth login
git clone https://github.com/kunalbuddhewar0235-sudo/switch-runtime-android.git
cd switch-runtime-android
bash tools/build-nstool-termux.sh
```

The build script checks out upstream NSTool v1.9.2, initializes its submodules, builds it locally, and installs the binary in Termux. Compilation on Android/Termux is not yet verified on every device; if it fails, keep the full error output for diagnosis.

## 2. Put your keys in Termux private storage

Do not put keys in the project repository, shared Downloads folder, or a public location.

Create the private directory:

```sh
mkdir -p ~/.switch
chmod 700 ~/.switch
```

Use the Android file picker or a trusted local file manager to copy your own `prod.keys` to:

```
/data/data/com.termux/files/home/.switch/prod.keys
```

If you have `title.keys`, copy it to:

```
/data/data/com.termux/files/home/.switch/title.keys
```

Then run:

```sh
chmod 600 ~/.switch/prod.keys
[ ! -f ~/.switch/title.keys ] || chmod 600 ~/.switch/title.keys
```

NSTool automatically loads keyset files in `$HOME/.switch/`. Never paste key contents into chat or commit them.

## 3. Locate the firmware ZIP

Place `Firmware.23.5.0.zip` in Android Downloads, then in Termux:

```sh
ls -lh ~/storage/downloads/Firmware.23.5.0.zip
df -h "$HOME" ~/storage/shared
```

Check free storage before extracting. Do not proceed if storage is low.

## 4. Run extraction

From the cloned project directory:

```sh
bash tools/extract-firmware-termux.sh \
  ~/storage/downloads/Firmware.23.5.0.zip
```

The default output directory is:

```
~/storage/shared/SwitchFirmwareExtracted
```

You can choose another output directory as the second argument.

## 5. Review results

Open `summary.txt`, `nca-results.txt`, and the per-NCA `nstool-info.log` / `nstool-extract.log` files in the output directory.

A successful command is not proof that every NCA was decrypted. Some NCAs may require title keys or tickets; patch NCAs may require their matching base NCA. The script reports failures separately and does not fabricate missing keys.

## Privacy and cost

- The firmware ZIP and keys stay on your device during this local workflow.
- The scripts do not upload firmware, keys, or extracted files.
- No GitHub Actions runner is started and no Actions budget is changed.
- The GitHub repository remains private; the local scripts are just source files.
