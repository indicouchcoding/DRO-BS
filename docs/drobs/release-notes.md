## Install

- **Installer (recommended):** download `DROBS-<version>-windows-x64-setup.msi` and run it. It adds DROBS to the Start menu and the desktop, and installing a newer version replaces the old one.
- **Portable:** download `DROBS-<version>-windows-x64.zip`, unzip it anywhere and run `bin\64bit\obs64.exe`.

DROBS installs beside OBS Studio and keeps its own settings in `%APPDATA%\drobs`. On its first start it imports your OBS scenes and settings (the originals are not changed), or, on a PC that never had OBS, picks settings that suit your hardware.

**"Windows protected your PC"?** DROBS is not code-signed yet, so Windows SmartScreen warns about new downloads. Click **More info**, then **Run anyway**.

## Updates

DROBS checks for a new version when it starts (Settings → General → "Automatically check for updates on startup", or Help → Check for Updates). Updates are signed: DROBS only installs updates published from this repository.

`SHA256SUMS` lists each file's checksum.
