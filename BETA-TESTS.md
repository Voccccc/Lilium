# Beta verification

Use a copy of the portable preview. Keep the earlier release and back up your profile before testing with real music. Record the build hash, Windows version, result and any unexpected behavior. Omit personal paths, hardware serial numbers and account details from reports.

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

## Distribution review

Before public signing, confirm the maintainer account, review and approval roles, repository MFA and signing service MFA. For [SignPath Foundation](https://signpath.org/terms), confirm eligibility and source verification with the provider. Sign only the two project executables. Leave upstream DLLs distinct. Update the public policy, release attribution and role links only after acceptance. Publish matching GPL source, library sources, build instructions, notices and hashes with the ZIP.

Check redistribution rights for the character illustration and reference image separately from the music player code. Review codec and bandwidth-extension patent exposure for intended distribution regions with qualified counsel. No review of the build artifacts alone can settle these questions.
