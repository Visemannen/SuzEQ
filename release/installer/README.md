# SuzEQ 2.0.0 by Wiseman

Copyright © 2026 Shaun Wiseman

SuzEQ is a 24-band parametric EQ for Windows x64 VST® 3 hosts. Adjust the whole stereo signal or work on the centre and sides separately. Use the same audio passage to compare snapshots. This is an effect that runs inside a host.

VST is a registered trademark of Steinberg Media Technologies GmbH.

## Before installing

Use an AVX2-capable processor and the [Microsoft Visual C++ x64 runtime](<https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist>). Setup and removal also need Windows .NET Framework 4.x. The installer is unsigned. Windows may show an unknown publisher. Only proceed if you trust the source. Compare the SHA-256 digest with a trusted copy of the release checksums. A checksum alone cannot identify the publisher.

Close all audio applications. Save separate copies of your songs, the complete previous plug-in and Documents\SuzEQ\Presets. All editions share presets. The regular 2.0.0 uses the original plug-in ID, so a host can use it in old songs. Keep SuzEQ 1.1 Test and SuzEQ 2.0 Test for songs that use those separate IDs.

## Choose one installation method

Use the Windows installer for normal upgrades. A recognised earlier build may also say 2.0.0. Setup checks the actual files. After this update, About SuzEQ shows the Windows format, licence and component notices. Only the Windows installer registers an entry in Installed apps. If you previously used setup and now want to install manually, follow the removal instructions below before the general file-copy steps in Read me.txt.

1. **Windows setup**. Run Install SuzEQ.exe. Windows requires administrator approval to install for all users. If you cannot get approval, cancel and check the manual option below. Check the requirements, location and action. On a first installation there is no backup page. For a known existing copy, explicitly choose Yes or No each time, including reinstalls. Yes moves the previous file or complete folder into a unique verified location under %CommonProgramFiles%\SuzEQ Backups. Note the path shown on Finish. No keeps no permanent backup of the replaced version. Older backups remain untouched. Neither option backs up projects or presets.
2. **Manual ZIP**. Extract the archive first. Move any existing manual copy outside all scan folders. If you have an installed edition, use Installed apps to remove it first after saving your own copy. Copy the entire SuzEQ.vst3 folder, including Contents, to a single location. Use %CommonProgramFiles%\VST3 for all users with administrator approval. For your account only, use %LOCALAPPDATA%\Programs\Common\VST3 if your host scans it and no system copy is installed. Create missing folders in your local profile as needed. Never copy just the file inside. Manual installation creates no uninstall entry.

If setup stops, close the host and check for duplicate, changed, locked or linked files. Check custom scan paths and each account's %LOCALAPPDATA%\Programs\Common\VST3, especially if a different administrator approved the installation. Keep unknown files safe outside scan folders. Retry after correcting the problem. Return to Welcome to rescan if the installed version changed. If a replacement was interrupted, preserve any recovery folder and verify its contents before continuing.

## Check the result

Rescan VST3 effects and click About at the top left of SuzEQ. Open a copy of an existing song at low volume. Compare sound, automation and export with the original. Save under a new name, reopen and listen again. Open Settings > User Guide for help. The manual archive also includes the illustrated User Guide.html.

## Remove or restore

Close audio hosts. For the installer edition, open Windows Settings > Apps > Installed apps, choose SuzEQ 2.0.0 (VST3) and confirm removal. If the check fails, keep the files and resolve the conflict first. For a manual installation, move the whole SuzEQ.vst3 folder out of VST3. Keep your backups, songs and presets.

To go back, remove the current copy first. Copy the backed-up SuzEQ.vst3 file or entire folder to its original location and rescan. Keep the backup outside the scan path. This restores a manual installation. Open the untouched original song. Earlier versions may ignore or discard settings saved by a later version.

## Licence and contact

AGPL-3.0-only. See LICENSE and Notices.txt. The source and JUCE build inputs are provided separately. Contact [Wiseman on Discord](<https://discord.com/invite/PeJfSu767P>).
