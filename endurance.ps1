# SPDX-License-Identifier: GPL-3.0-only
# After regression.ps1. Five minutes of muted Shared playback.
param([ValidatePattern('^\{0\.0\.0\.[0-9a-f]+\}\.\{[0-9a-f-]+\}$')][string]$PlaybackID)
$ErrorActionPreference='Stop'
$work=New-Item -ItemType Directory -Path (Join-Path (Resolve-Path build) ('endurance-'+[guid]::NewGuid()))
Copy-Item build/Lilium.exe,build/*.dll,build/test.wav,build/test.aiff,build/test.flac,build/test.m4a -Destination $work.FullName
$mode=if($PlaybackID){"--endurance-device $PlaybackID"}else{'--endurance'}
$p=Start-Process (Join-Path $work.FullName 'Lilium.exe') -ArgumentList $mode -WorkingDirectory $work.FullName -WindowStyle Hidden -Wait -PassThru
$log=Get-Content (Join-Path $work.FullName 'soak.txt')
$log | Tee-Object -FilePath build/endurance.txt
if($p.ExitCode){throw "Endurance test failed with $($p.ExitCode)"}
$peakLine=@($log -match '^Sampled playback peak KiB [0-9]+$')
$cpuLine=@($log -match '^CPU % of [0-9]+ logical CPUs [0-9]+(\.[0-9]+)?$')
if($peakLine.Count -ne 1 -or $cpuLine.Count -ne 1){throw 'Missing or ambiguous playback measurements'}
$peak=[long]$peakLine[0].Split(' ')[-1]
$cpu=[double]::Parse($cpuLine[0].Split(' ')[-1],[Globalization.CultureInfo]::InvariantCulture)
if($peak*1024 -ge 50000000 -or $cpu -ge 1){throw 'Playback exceeded resource target'}
