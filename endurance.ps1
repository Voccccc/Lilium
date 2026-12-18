# SPDX-License-Identifier: GPL-3.0-only
# After regression.ps1. Five minutes of muted Shared playback.
$ErrorActionPreference='Stop'
$work=New-Item -ItemType Directory -Path (Join-Path (Resolve-Path build) ('endurance-'+[guid]::NewGuid()))
Copy-Item build/Lilium.exe,build/*.dll,build/test.wav,build/test.aiff,build/test.flac,build/test.m4a -Destination $work.FullName
$p=Start-Process (Join-Path $work.FullName 'Lilium.exe') -ArgumentList '--endurance' -WorkingDirectory $work.FullName -WindowStyle Hidden -Wait -PassThru
$log=Get-Content (Join-Path $work.FullName 'soak.txt')
$log | Tee-Object -FilePath build/endurance.txt
if($p.ExitCode){throw "Endurance test failed with $($p.ExitCode)"}
if(!(($log -match '^Sampled playback peak KiB ') -match 'KiB [0-9]+$')){throw 'Missing playback peak'}
if(!($log -match '^CPU % of .+ CPUs [0-9]+(\.[0-9]+)?(($log -match '^Sampled playback peak KiB ')[0].Split(' ')[-1])
$cpu=[double](($log -match '^CPU % of ')[0].Split(' ')[-1])
if($peak*1024 -ge 50000000 -or $cpu -ge 1){throw 'Playback exceeded resource target'}
)){throw 'Missing playback CPU'}
$peak=[long](($log -match '^Sampled playback peak KiB ')[0].Split(' ')[-1])
$cpu=[double](($log -match '^CPU % of ')[0].Split(' ')[-1])
if($peak*1024 -ge 50000000 -or $cpu -ge 1){throw 'Playback exceeded resource target'}
