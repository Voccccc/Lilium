# Building Lilium

Run ./bootstrap.ps1, cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release, then cmake --build build. Use PowerShell 7, Git for Windows, CMake, Ninja, GNU mingw32-make and LLVM-MinGW on PATH. The bootstrap script builds the four audio DLLs locally with Git Bash. Run it in the repository root. Win32 and GDI+ avoid a GUI runtime. The visual reference is the [Xperia Z3 player](https://www.whathifi.com/sony/xperia-z3/review). No assets are reused.

[TagLib 2.3.2](https://taglib.org/releases/taglib-2.3.2.tar.gz) is built unmodified under the LGPL 2.1 option. Its bundled utfcpp uses the Boost Software License. The bootstrap script pins source and binary hashes. The GPL-3.0-only grant applies to original Lilium files. Third-party components retain their own terms.

SQLite amalgamation is [public domain](https://sqlite.org/copyright.html). Lilium links dynamically to a file-only FFmpeg build. See codecs.ps1 for the pinned source, checksum and build flags. The larger prebuilt FFmpeg tool in deps/bin generates development fixtures only. The companion library source ZIP includes the FFmpeg, TagLib and SQLite archives. Keep the codec DLLs replaceable and include notices, source and build instructions with any distribution. Public release review remains open.

For an offline player build, extract the companion Lilium-library-sources.zip at the root of the Lilium source tree, run `./bootstrap.ps1 -Offline` and use the same CMake commands. The regression and soak scripts additionally need the fixture encoder from the online bootstrap.

For the unsigned beta, use `./package.ps1 -SideBySide` after the Release regression suite. The ZIP contains `BETA.md` and `SIGNATURE.md`. Run `node profile-upgrade.cjs` with the original Alpha 5, Alpha 6 and both Beta 1 ZIP paths in turn to check migration. Packaging compares the ZIP manifest to the updater list. The installer test verifies rollback and replacement. Keep these filenames available for the first stable upgrade from this beta.

Give every published build a new version. Use `vMAJOR.MINOR.PATCH-alpha.N` or `vMAJOR.MINOR.PATCH-beta.N` for prerelease tags, where N is a positive integer. Set the matching version without the v in lilium_version.h and update the numeric resource. Publish previews with GitHub’s prerelease flag. Verify the draft notes and all asset hashes before publishing with release immutability enabled. From build, run `./update_test.exe --published <simulated-installed-tag> <published-tag> <pinned-zip-sha256>` with the locally verified lowercase digest. It downloads the public package and tests installation in a disposable directory.

For stable releases, set LILIUM_VERSION in lilium_version.h to an increasing MAJOR.MINOR.PATCH, update the numeric version and clear the prerelease flag in version.rc. The updater adds the leading v. The [GitHub release](https://github.com/Voccccc/Lilium/releases) must use the identical tag. Attach the tested portable ZIP as `Lilium-win64.zip` with the existing Lilium directory layout and publish the corresponding source archives. The updater trusts this repository, checks GitHub's SHA-256 digest and size (32 MiB maximum), and uses Windows tar.exe. A digest from the same host does not establish publisher identity. Releases that change the runtime file list need a compatible migration.

## Verification

Run ./regression.ps1 from a PowerShell 7 prompt after configuring Release. It generates audio in build, runs CTest and uses the default shared audio device at zero player volume. The benchmark writes measurements.txt and library.png there. Run ./endurance.ps1 for 300 consecutive one-second FLAC plays with Space and 100,004 tracks. Run ./soak.ps1 after the suite to generate a minute of test audio and a synthetic disk-backed library in build. For an optional exclusive device check, run ./device_test.exe --exclusive-silence inside build. This may briefly take control of the endpoint. Run ./package.ps1 to stage a private local preview. Keep the readable version and numeric fields in lilium_version.h together. The version resource marks these builds as prereleases. Packaging checks the two Lilium executables for matching product metadata and verifies the player version against the updater. A scan rejects literal Windows user profile paths in the portable file list. It covers UTF-8 and UTF-16LE strings and does not inspect compressed content or establish anonymity. See STATUS.md and ACOUSTICS.md for evidence and limitations.

Run `./idle.ps1` after the soak test to open the generated index with an isolated profile, paint a hidden native window and check the 50 MB working-set budget.

**Checking Pure**. Run `./verify_pcm.exe` in a writable test folder containing the runtime DLLs. It writes six probe WAV files, replacing files with those names. Add `--exclusive-check` to temporarily take exclusive control of the default output and send low-level nonzero test signals. It compares supported formats at the WASAPI submission boundary and reports unavailable formats separately. For a physical digital loopback, record the probe at the original sample rate and bit depth on a separate digital input, with all processing disabled. Run `./verify_pcm.exe probe-44100-16.wav capture.wav` with the corresponding file names. The complete reference must match at a frame boundary. Keep the capture short because comparison loads both files in memory.

**Checking gapless queue edits**. Build the optional test target with `cmake --build build --target queue_packet_test`. Run `./queue_packet_test.exe --edit-check` from the build directory and wait for it to exit. It replaces four edit-probe WAVs and queue-packets.txt in that directory. It opens the default output in Shared and Pure, temporarily taking exclusive control and submitting low-level nonzero probes. It invokes the library confirmation controls with an in-memory profile. Cases 0, 1 and 2 remove the playing file, the following file, and the playing file plus two following files respectively. Check the exit code and queue-packets.txt for exact sample comparisons, transition counts, drops and unsupported formats. Capture code is excluded from the player build.

To test a specific output without changing the Windows default, pass `--edit-check-device` followed by the MMDevice playback ID. Get the ID from the last component of the matching AudioEndpoint instance ID in PowerShell. Run from a disposable working directory.

```powershell
Get-PnpDevice -PresentOnly -Class AudioEndpoint |
  Where-Object InstanceId -Like '*{0.0.0.*' |
  Select-Object FriendlyName, @{Name='PlaybackID';Expression={$_.InstanceId.Split('\')[-1]}}
```

With an explicit endpoint, a Pure format rejected before the first case is listed as unavailable. The test requires exact comparisons in both modes and fails on initialization errors, drops, mismatches or loss of a previously accepted format. Check individual rates in the report. Some interfaces only expose the rate currently selected in their control panel. The comparison ends at WASAPI submission and does not record any inputs.

For the muted regression suite, use `./regression.ps1 -PlaybackID $id` with the same ID. Both the device test and the integration benchmark use this output. Omitting the parameter keeps the Windows default.

## Space benchmark

Run `Lilium.exe --soak-space` in an isolated working folder with the four regression files (test.wav, test.flac, test.aiff and test.m4a) and a 60-second stereo minute.flac. It builds a fresh 100,004-track index before playback and uses the default output with player volume at zero. It checks the Space processing flag, drop counter and final position. The baseline `--soak` still loads the large index after playback with processing disabled. See [Space](SPACE.md) for offline comparisons.

## Scarlett Solo return test

Build the optional diagnostic with `cmake --build build --target scarlett_test`. Run `./build/scarlett_test.exe --self-test` for synthetic comparisons without audio hardware. The diagnostic stays out of the portable player. It expects the English Focusrite endpoint names and stereo 44.1 kHz. Use the last component of each AudioEndpoint instance ID, including the braces. Enumerate inputs as well as outputs by omitting the playback filter above.

Run from an empty test directory. A hardware run writes a one-second reference WAV and keeps the captured audio in memory only. Set hardware listening levels low, stop other playback and disable monitoring. Use 16 and 24 in separate runs.

- For digital testing, select Audio capture in Focusrite Control 2 and expose Loopback L + R in Focusrite Notifier. In the Loopback mix, turn both analogue faders all the way down and set Playback 1–2 to 0 dB. Run `scarlett_test.exe --digital <output-id> <loopback-id> 16`. Pure playback returns via the interface mixer and shared Windows capture. After alignment the test compares every sample without adjusting gain. Only zero mismatches pass.
- For physical testing, disconnect speakers and headphones. Turn output and gain down and disable Direct Monitor, software monitoring and INST before cabling. Connect rear L to front line input 1 using a ¼-inch TRS cable. Bring the output up gradually. Use `scarlett_test.exe --left <output-id> <analogue-pair-id> 16`. Turn output down before moving the cable to R and repeat with `--right`. The test reads channel 1 only. It checks for the expected signal in each 100 ms interval using a correlation threshold of 0.85 and rejects near-clipping peaks. This is a signal-path check. It cannot establish digital sample equality or calibrated distortion.

For a separate digital check, use `--digital-exclusive` in place of `--digital` to request packed 24-bit exclusive capture from the same loopback endpoint. This bypasses the shared capture mixer. Playback bit depth still comes from the final argument. A nonzero comparison result remains a failure even if a later portion aligns at a different offset. The extra diagnostic lists the relative offsets of exact 256-frame blocks at 100 ms intervals. No frames are adjusted to obtain a pass.

Use `--split` or `--split-exclusive` to exercise a gapless change of file with shared or exclusive capture. The first file has 22,079 frames and the second has 22,021. The comparison still expects the same uninterrupted 44,100-frame source, including its first and last samples. The test also requires exactly one track advance.

The Solo also accepts a ¼-inch TS guitar cable for the single-channel analogue check. It is unbalanced, so the returned level and noise can differ from TRS.

## Architecture

* audio.hpp owns FFmpeg input, sample packing, device enumeration and WASAPI output. A producer feeds a bounded single-producer single-consumer PCM ring. Rendering reads atomics and copies samples. Shared output applies volume and clamps peaks. Pure uses integer interleaving and packing only. endpoint.hpp negotiates formats, handles aligned buffers and fills WASAPI packets. The worker waits for WASAPI events, and requests MMCSS audio scheduling.
* acoustics/dsp.hpp is a header-only C++20 processor with no Windows or FFmpeg dependency. Restore uses libswresample in the host to double rates up to 48 kHz.
* catalog.hpp performs tag reads and indexed folder scans. art.hpp handles embedded and external images. session.hpp owns SQLite session storage, tag overlays and playlist operations.
* main.cpp hosts the Win32 message loop and GDI+ renderer. panels.hpp defines navigation and sound controls. access.hpp exposes MSAA child controls. windows_session.cpp connects to Windows transport controls and device changes. benchmark.hpp exercises native rendering, in-memory SQLite and muted playback without touching a personal library.
