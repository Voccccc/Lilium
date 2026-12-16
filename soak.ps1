# SPDX-License-Identifier: GPL-3.0-only
$ErrorActionPreference='Stop'
Push-Location build
try {
 ../deps/bin/ffmpeg.exe -nostdin -loglevel error -y -f lavfi -i 'sine=frequency=441:sample_rate=44100:duration=60' -ac 2 -c:a flac minute.flac
 if($LASTEXITCODE){throw 'Unable to generate FLAC'}
 $p=Start-Process ./Lilium.exe -ArgumentList '--soak' -WindowStyle Hidden -WorkingDirectory (Get-Location) -Wait -PassThru
 Get-Content soak.txt
 if($p.ExitCode){throw "Long playback benchmark failed with $($p.ExitCode)"}
}finally{Pop-Location}
