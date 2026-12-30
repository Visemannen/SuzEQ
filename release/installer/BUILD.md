# Windows installer build and verification

Run Build-SuzEQ.cmd from the repository root. See the [build requirements](../../README.md). Install the signed Inno Setup 7 x64 compiler (tested with 7.1.1) and the .NET Framework 4.x x64 C# compiler. The plug-in build itself does not require either installer tool.

~~~powershell
$env:ISCC = "C:\Program Files\Inno Setup 7\ISCC.exe"
python -B release/installer/build.py out/installer20/production
python -B release/installer/verify.py out/installer20/production
~~~

Use a new empty output path each time. The compiler and its two main DLLs must have valid publisher signatures. Build inputs are the regular 2.0.0 VST3 bundle, source files here, licence, manual and third-party notices. The build checks both class IDs, metadata, Windows architecture, contact details and bundle layout. It creates Install SuzEQ.exe and a manual ZIP under Downloads. Only the complete folder from the ZIP is suitable for manual installation. A rebuilt binary may have a different SHA-256 even with identical source.

Use the actual previous module and metadata to retain the paired hashes of shipped versions in Known.txt before releasing updates. The original single-file version is identified separately. For a previous installer, also add the exact four SHA-256 values from its verified SetupHashes.txt to KnownSetups.txt in module, metadata, guard and notices order. Keep the two files from the same package together. A guard from a previous build is only checked as data during replacement. Removal requires the current guard and notices. A recognised manual plug-in without either file is supported. A partial pair, a modified file or an unrecognised combination stops setup. Keep SetupHashes.txt and the original downloads for future upgrade tests.

The verification script checks the unmodified installer and ZIP in memory against both helpers, the two plug-in files, the guide, the notices and the checksum list. It does not launch setup. Run it with the original build directory intact. The payload check targets Inno Setup 7.1.1.

## Before distribution

Test upgrades, backup choices and removal on a disposable Windows x64 system before distribution. Keep the matching source and checksums with the downloads.
