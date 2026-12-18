# SPDX-License-Identifier: GPL-3.0-only
# Windows PowerShell 5.1 or PowerShell 7. Only run on a trusted local build.
param(
    [Parameter(Mandatory)][string]$Archive,
    [Parameter(Mandatory)][ValidatePattern('^[0-9a-fA-F]{64}$')][string]$Sha256,
    [ValidatePattern('^[0-9a-fA-F]{64}$')][string]$SignerCertificateSha256
)
$ErrorActionPreference='Stop'
$zip=(Resolve-Path -LiteralPath $Archive).Path
if((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash -ne $Sha256){
    throw 'Archive checksum mismatch'
}
$root=New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ('Lilium QA '+[guid]::NewGuid()))
Expand-Archive -LiteralPath $zip -DestinationPath $root.FullName
$dir=Join-Path $root.FullName 'Lilium'
$version=(Get-Item -LiteralPath (Join-Path $dir 'Lilium.exe')).VersionInfo.ProductVersion
if(!$version -or $version -notmatch '^\d+\.\d+\.\d+(-[a-z]+\.\d+)?$'){throw 'Missing or invalid version'}
foreach($name in 'Lilium.exe','verify_pcm.exe'){
    $file=Get-Item -LiteralPath (Join-Path $dir $name)
    $info=$file.VersionInfo
    if($info.ProductVersion -cne $version -or $info.ProductName -cne 'Lilium' -or $info.OriginalFilename -cne $name){
        throw "Metadata mismatch on $name"
    }
    $signature=Get-AuthenticodeSignature -LiteralPath $file.FullName
    Write-Output "$name $version $($signature.Status)"
    if($SignerCertificateSha256){
        if($signature.Status -ne 'Valid' -or !$signature.TimeStamperCertificate){throw "No valid timestamped signature on $name"}
        $sha=[Security.Cryptography.SHA256]::Create()
        try{
            $digest=[BitConverter]::ToString($sha.ComputeHash($signature.SignerCertificate.RawData)).Replace('-','')
        }finally{$sha.Dispose()}
        if($digest -ne $SignerCertificateSha256){throw "Unexpected signing certificate on $name"}
    }elseif($signature.Status -ne 'NotSigned'){
        throw 'Supply the independently confirmed signing certificate SHA-256 to check a signed build'
    }
}
foreach($name in 'BETA.md','SIGNATURE.md','LICENSE','GUIDE.md','FFmpeg-build.txt','TagLib-LGPL-2.1.txt'){
    if(!(Test-Path -LiteralPath (Join-Path $dir $name) -PathType Leaf)){throw "Missing package file $name"}
}
$oldPath=$env:PATH
try{
    $env:PATH="$env:SystemRoot\System32;$env:SystemRoot"
    foreach($mode in "--check-version v$version",'--verify-controls','--check-session-full','--idle-check','--idle-check','--smoke','--smoke'){
        $start=New-Object System.Diagnostics.ProcessStartInfo
        $start.FileName=Join-Path $dir 'Lilium.exe'
        $start.WorkingDirectory=$root.FullName
        $start.UseShellExecute=$false
        $start.WindowStyle='Hidden'
        $start.Arguments=$mode
        $p=[Diagnostics.Process]::Start($start)
        if(!$p.WaitForExit(30000)){throw "Timed out during $mode"}
        if($p.ExitCode){throw "Failed $mode with code $($p.ExitCode)"}
        Write-Output "Passed $mode"
    }
}finally{$env:PATH=$oldPath}
Write-Output "Passed on Windows build $([Environment]::OSVersion.Version.Build) with isolated test profile"
