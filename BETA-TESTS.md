# Beta verification

Use a copy of the portable preview. Keep the earlier release and back up your profile before testing with real music. Record the build hash, Windows version, result and any unexpected behavior. Omit personal paths, hardware serial numbers and account details from reports.

## Beta 2 verification on Windows 10 build 19044

Portable ZIP SHA-256 `ba050d7783127f167b5eb83788ac7b89610d3f1d24de9809ffb59701b0648539` (unsigned).

- All ten Release tests and the muted regression suite passed. The 6.125-second playback sample used 0.45% CPU across eight logical processors with five transitions and zero starvation observations. The separate idle run used 38,688 KiB for 100,004 tracks at 1309 × 917. These are individual measurements.
- The new updater found, downloaded and installed the pinned public Beta 1 package in isolation using a simulated Alpha 6 version. Local package tests covered hash rejection, staged version, installation, rollback and preservation of adjacent files. A test executable stood in for the window during the restart handoff. The interactive restart with a real profile remains untested.
- Seeded profiles from Alpha 5, Alpha 6 and both Beta 1 archives survived migration and reopening. The portable checks passed under PowerShell 5.1 and 7. The verifier rejected a wrong checksum and rejected the unsigned build when a signature was required.

## Beta 1 verification history

Beta 1 is unsigned by decision. The stable channel excludes prereleases. Code signing, publisher authentication and an end-to-end signed update are separate future work.

The maintainer reports successful fresh extraction, folder import, playback and reopening on a Windows 11 PC without developer tools. The exact build and hash were not recorded. This covers the tested preview, not the newly packaged beta. Windows 10 testing on the development host uses an isolated profile and system-only PATH. A separate clean Windows 10 machine, real mixed-DPI displays, Narrator and contrast themes remain unverified.

## Candidate checks on Windows 10 build 19044

- The refreshed release suite passed ten tests, including one-time recursive folder imports, duplicate handling, exclusions, restart persistence and watched-folder reconciliation. Full portable extraction, version and notice checks, repeated isolated profile creation and reopen, and UI smoke tests passed using PowerShell 5.1 and 7. Wrong checksums and requiring a signature on the unsigned build both failed as expected.
- Alpha 5 and 6 ZIPs matched their pinned SHA-256 values. Seeded queue, settings, edits, playlists, exclusions and library rows survived profile migration and a second open. The updater test checked a late installation failure, restoration of an older Signature notice and an untouched adjacent personal file.
- Muted Shared playback passed on Realtek and FiiO. The default Scarlett endpoint failed again at initialization on the development laptop. The maintainer reports normal Scarlett operation on the desktop PC. A separate WASAPI client reproduced the error using Windows' mix without Lilium, FFmpeg, sample conversion flags or a playback start. This narrows the failure to stream initialization. It does not identify the cause.

The refreshed Beta 1 portable ZIP has SHA-256 `5a8e1c0d5f7a989c1f2e7a305fdb4447c6637d9e5299e4ac0ed22232cf32c9ba`. The extracted executables matched the tested build byte for byte. The original Beta 1 build also passed its nine tests from an empty CMake directory using the local libraries. Static imports resolved to the packaged DLLs, Windows libraries or API sets.

The five-minute muted Shared endurance test on Realtek completed in 300.406 seconds. Space was active with 100,004 library entries, 300 one-second FLAC plays, 299 transitions and zero starvation observations. Sampled peak working set was 39,216 KiB and CPU was 0.453% across eight logical processors. Other build and test activity ran on the host during this check.

## Portable startup

Use separate clean Windows 10 and 11 x64 installations without a development toolchain. Download the trusted test ZIP and portable-check.ps1 separately. Check the ZIP against a separately recorded SHA-256 before running it. In PowerShell use the following command with the expected hash.

```powershell
./portable-check.ps1 -Archive ./Lilium-win64-preview.zip -Sha256 $expectedHash
```

The script extracts into a new temporary directory. It checks the product names, versions, signature status and isolated window launches with a system-only PATH. It leaves the test directory in place for diagnosis. Run the player interactively on a fresh test account too. Import a folder, seek, change settings, queue an album, close and reopen. Verify the saved position and that the files remain on disk.

For a signed candidate also pass `-SignerCertificateSha256` with the independently confirmed SHA-256 fingerprint of the signing certificate. Both Lilium executables must pass Windows trust checks and have a timestamp and the expected signer. Never send a private key or credentials. Check a real update from a previous version separately, including restart, rejection of altered downloads and preservation of adjacent files. The local verification script does not add publisher verification to the in-app updater.

## Hardware

Start at a low listening level in Shared mode. Use local tracks lasting several minutes. Select a specific output in Settings and note the track and position. Keep the speakers muted when testing headphones. Default output follows Windows routing in Shared mode.

- **Scarlett Solo** — Disconnect USB during playback, reconnect to the same port and press Play. Repeat while paused. Confirm the player keeps the song and approximate position, remains responsive and never silently switches to another device. Try a different port and reselect the device if Windows assigns a new ID. No loopback cable is needed.
- **Bluetooth** — Pair the WH-1000XM5 wirelessly. Select the headphones explicitly, disconnect and reconnect, then retry Play. Repeat with Default output and check the Windows route before resuming.
- **Sleep** — Save other work first. Put Windows to sleep manually during playback and again while paused. Wake it, check for unexpected sound and press Play. Verify the current title, position, artwork and media keys. Repeat near a gapless boundary.
- **Pure** — Lower the hardware volume first. Use a supported lossless format with the Scarlett. Verify the player waits for Play after losing the output and still rejects unsupported formats. Pure bypasses application volume and effects.
- **Displays** — Move the player between screens with different scaling. Check search, title buttons, compact mode, EQ handles and removal dialogs. With Narrator, use Tab and Shift+Tab, activate toggles, adjust sliders with arrows and listen for the value. Repeat with a Windows contrast theme.

## Observed hardware results through test 24

User-reported checks on the Windows 10 development host with preview 5d6256b. These checks cover recovery and routing. No digital capture was taken across an interruption.

- Scarlett Solo 4th Gen, 44.1 kHz, 256-sample driver buffer. Shared playback retained the position through USB reconnect and sleep while playing and paused. A different USB port also retained the selection. Play resumed without manual reselection.
- Pure recovered exclusive Direct PCM after unplug and sleep at both 16 and 24 bits. The listener confirmed clean stereo at 16 bits. The 24-bit checks ran with hardware volume down. With interruption at 0:25 of a 30-second file, playback resumed there and advanced automatically about five seconds later in both tests. The player reported zero starvation. This does not establish sample accuracy across recovery.
- Pure rejected MP3 and resumed 16-bit FLAC without restarting. Beta 1 now suggests switching to Shared playback.
- WH-1000XM5 Stereo, Shared, 44.1 kHz system mix. Power cycling during active and paused playback retained the selected stereo endpoint and position. Sleep during playback and while paused preserved the position. After waking from paused playback, a double-tap on the right earcup resumed the track at the saved position. The system mix remained at 44.1 kHz stereo after 30 seconds. After resuming, the listener reported clear stereo and the player showed zero starvation.
- With Default output selected, Windows switched between the XM5 and Scarlett during playback and while paused. Lilium followed the route, including automatic fallback and return after powering the headphones off and on. Headphone play, pause, next and previous commands worked. Metadata, artwork and Dynamic Color followed the selected track.

## Additional endpoint check

The FiiO USB DAC-E07K became available on a later muted Shared retry. The 44.1 kHz client used a 48 kHz stereo system mix. The pause and cue checks passed and the mixed-codec test submitted 176,400 frames with three transitions. Audible output remains unverified.

## Distribution review

Before public signing, confirm the maintainer account, review and approval roles, repository MFA and signing service MFA. For [SignPath Foundation](https://signpath.org/terms), confirm eligibility and source verification with the provider. Sign only the two project executables. Leave upstream DLLs distinct. Update the public policy, release attribution and role links only after acceptance. Publish matching GPL source, library sources, build instructions, notices and hashes with the ZIP.

Review codec and bandwidth-extension patent exposure for intended distribution regions with qualified counsel. No review of the build artifacts alone can settle these questions.
