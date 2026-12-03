# GTA IV Setup Manager (PS4)

The standalone Setup Manager is a utility application with its own PS4 title ID, `GIVS00001`. It is separate from the Liberty Recompiled game runtime and does not launch the GTA IV guest executable.

## Current build

- Application version: 1.05
- Target: PS4 / OpenOrbis
- Latest successful native build: [GitHub Actions run 46879378517](https://github.com/LJ-ctrl-gif/GTA-IV-PS4/actions/runs/46879378517)
- Source commit: `16faa7fc2f6d6e702ef5d261529c1358699eca84`
- Artifact: `GTA-IV-PS4-APPS-01.00`

The workflow completed the PS4 compile, Setup Manager fake-PKG creation, staging, and artifact upload steps. The Actions artifact is a ZIP archive of build outputs; select the artifact on the run page and inspect its contents for the installable `.pkg`. Do not rename the ZIP to `.pkg`.

## What the app does

- Creates the manager's working folders under `/data/LibertyRecomp/`.
- Preserves an existing `env.txt` rather than overwriting it.
- Checks whether `game/default.xex`, `game/default.xexp`, and `game/update/` exist.
- Counts regular files and sums their sizes.
- Calculates CRC32 checksums for `default.xex` and `default.xexp`.
- Lets you save a local checksum baseline and compare later scans to detect changes to those two files.
- Displays the last scan time and lists missing required files.
- Writes `setup-status.txt` and `Diagnostics/setup-manager.log`.
- Includes a phone-friendly transfer guide.

CRC32 detects accidental changes against a baseline saved by the user, but it is not a cryptographic authenticity check and does not prove that files are genuine. The checksum baseline covers only `default.xex` and `default.xexp`; other game files are counted but not checksummed. The app does not transfer files itself, download game assets, or generate replacement game binaries.

## Android-to-PS4 file transfer

1. Enable the existing GoldHEN FTP service on the PS4.
2. Connect Android AndFTP to the PS4's LAN IP using port `2121` and plain FTP.
3. Browse to `/data/LibertyRecomp/game/`.
4. Upload only compatible files you are authorized to use.
5. Return to Setup Manager and select **SCAN AGAIN**.

Do not delete or overwrite existing files unless you have a backup. The app does not configure GoldHEN or open a separate FTP server.

## Test checklist

- Confirm the installed app appears as a separate home-screen item.
- Launch it and confirm the Setup Manager screen opens.
- Confirm the missing-file checklist is accurate when the game folder is empty or incomplete.
- After both required files are present, select **SAVE CHECKSUM BASELINE**. Change neither file, select **SCAN AGAIN**, and confirm the checksums match. Any later change to either required file should produce a mismatch.
- After a completed transfer, select **SCAN AGAIN** and confirm the file count and total size change.
- Confirm the existing Liberty Recompiled installation and its settings remain untouched.

A successful CI build does not replace a real install-and-launch test on the target PS4.
