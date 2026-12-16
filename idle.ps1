# SPDX-License-Identifier: GPL-3.0-only
$ErrorActionPreference='Stop'
$build=Resolve-Path build
$source=Get-ChildItem -Path build -Filter 'bench-*.db' | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if(!$source){throw 'Run soak.ps1 first to create a test library'}
$work=New-Item -ItemType Directory -Path (Join-Path $build ('idle-'+[guid]::NewGuid()))
$profile=New-Item -ItemType Directory -Path (Join-Path $work.FullName 'idle-profile')
Copy-Item -LiteralPath $source.FullName -Destination (Join-Path $profile.FullName 'music.db')
$p=Start-Process ./build/Lilium.exe -ArgumentList '--idle-check' -WorkingDirectory $work.FullName -WindowStyle Hidden -Wait -PassThru
if($p.ExitCode){throw "Idle test failed with code $($p.ExitCode)"}
$result=Get-Content (Join-Path $work.FullName 'idle.txt')
$result | Set-Content build/idle.txt
$result
if($result -notmatch '^Native idle 100004 tracks at \d+x\d+ pixels, (\d+) KiB$'){throw 'Native window or library failed to initialize'}
if([long]$Matches[1]*1024 -ge 50000000){throw 'Idle working set exceeds target'}
Get-Content (Join-Path $work.FullName 'startup.txt') | Tee-Object -FilePath build/startup.txt
