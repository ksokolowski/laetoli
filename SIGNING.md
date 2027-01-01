# Signing, and opening a download

Laetoli's downloads are **not signed**. Signing costs money and paperwork that a hobby project hasn't taken on yet. Each
release lists a SHA-256 sum for every file in `SHA256SUMS.txt`, so you can check that what you downloaded is what was built:

```sh
shasum -a 256 -c SHA256SUMS.txt --ignore-missing
```

On Windows, in PowerShell: `Get-FileHash laetoli-<version>-windows-x86_64.zip`, and compare it with the line in the file.

## Opening an unsigned app

- **macOS.** Open the `.dmg` and drag Laetoli to Applications. The first time, macOS refuses to open an app from an
  unidentified developer: open *System Settings, Privacy & Security*, and choose *Open Anyway* beside Laetoli's line. Or, in
  Terminal: `xattr -dr com.apple.quarantine /Applications/Laetoli.app`.
- **Windows.** Unzip the folder anywhere. If SmartScreen says it protected your PC, choose *More info*, then *Run anyway*.
- **Linux.** Make the AppImage executable, `chmod +x laetoli-<version>-x86_64.AppImage`, and run it.
- **Handhelds.** PortMaster installs the zip; nothing there checks signatures.

## Privacy

Laetoli makes **no network connections** and collects **no data**. It reads the game files you point it at, writes its
settings and saves to your user folder, and writes a bug report only when you press F5, all on your machine. There's no
telemetry, no update check and no account. To remove it, delete the program and those folders, which
[docs/SETTINGS.md](docs/SETTINGS.md) lists.
