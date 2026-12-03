## Install

- **Installer (recommended):** download `DROBS-<version>-windows-x64-setup.msi` and run it. It adds DRO-BS to the Start menu and the desktop, and installing a newer version replaces the old one.
- **Portable:** download `DROBS-<version>-windows-x64.zip`, unzip it anywhere and run `bin\64bit\obs64.exe`.

DRO-BS installs beside OBS Studio and keeps its own settings in `%APPDATA%\drobs`. On its first start it imports your OBS scenes and settings (the originals are not changed), or, on a PC that never had OBS, picks settings that suit your hardware.

**"Windows protected your PC"?** DRO-BS is not code-signed yet, so Windows SmartScreen warns about new downloads. Click **More info**, then **Run anyway**.

## Updates

DRO-BS checks for a new version when it starts (Settings → General → "Automatically check for updates on startup", or Help → Check for Updates). Updates are signed: DRO-BS only installs updates published from this repository.

`SHA256SUMS` lists each file's checksum.
