param([Parameter(Mandatory=$true)][string]$Root,[ValidateSet(32768,65536)][int]$Width=32768)
$ErrorActionPreference='Stop'
$ProgressPreference='SilentlyContinue'
$Root=[IO.Path]::GetFullPath($Root)
$Work=Join-Path $Root 'science-cache'
New-Item -ItemType Directory -Force $Work | Out-Null
function Status([string]$Message) {
    $Temp=Join-Path $Work 'status.tmp'
    [IO.File]::WriteAllText($Temp,$Message+[Environment]::NewLine)
    Move-Item -Force $Temp (Join-Path $Work 'status.txt')
}
try {
    $Drive=[IO.DriveInfo]::new([IO.Path]::GetPathRoot($Root))
    if ($Drive.AvailableFreeSpace -lt 12GB) { throw 'At least 12 GiB free space required to begin' }
    $Mamba=Join-Path $Work 'Library\bin\micromamba.exe'
    $EnvDir=Join-Path $Work 'runtime'
    $env:MAMBA_ROOT_PREFIX=Join-Path $Work 'mamba'
    if (!(Test-Path $Mamba)) {
        Status 'Preparing private GDAL/Python runtime (conda-forge)'
        $Archive=Join-Path $Work 'micromamba.tar.bz2'
        Invoke-WebRequest -UseBasicParsing -Uri 'https://conda.anaconda.org/conda-forge/win-64/micromamba-2.3.2-0.tar.bz2' -OutFile $Archive
        & tar.exe -xjf $Archive -C $Work Library/bin/micromamba.exe
        if ($LASTEXITCODE -ne 0 -or !(Test-Path $Mamba)) { throw 'Micromamba extraction failed' }
        Remove-Item $Archive
    }
    $Ready=Join-Path $EnvDir 'atlas-runtime-ready.txt'
    if (!(Test-Path $Ready)) {
        Status 'Installing Python, GDAL, NumPy and Pillow locally'
        & $Mamba create -y -p $EnvDir --override-channels -c conda-forge 'python=3.12' 'gdal>=3.9,<4' numpy pillow
        if ($LASTEXITCODE -ne 0) { throw 'Private runtime installation failed; retry from F8' }
        & $Mamba run -p $EnvDir python -c "from osgeo import gdal; import numpy,PIL; print(gdal.VersionInfo())"
        if ($LASTEXITCODE -ne 0) { throw 'GDAL runtime validation failed' }
        New-Item -ItemType File -Force $Ready | Out-Null
    }
    & $Mamba run -p $EnvDir python -u (Join-Path $PSScriptRoot 'install_scientific_maps.py') --root $Root --width $Width
    if ($LASTEXITCODE -ne 0) { exit 1 }
    exit 0
} catch {
    Status ("Installation incomplete: "+$_.Exception.Message)
    Write-Error $_
    exit 1
}
