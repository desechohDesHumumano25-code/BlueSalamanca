# Source-only setup: run explicitly after compiling BlueSalamanca.exe.
# Never opens the Bridge, installs dependencies, sends a request, or
# migrates an existing laboratory. If a later step fails, retain the incomplete new lab; never roll back or overwrite.
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Assert-PlainLocalDirectory([string]$Path) {
    # ASCII drive path only; directory names may contain Unicode.
    if ($Path.Length -gt 240 -or $Path -notmatch '^[A-Za-z]:\\[^\\]' -or $Path.EndsWith('\')) {
        throw 'Se requiere una ruta local absoluta convencional.'
    }
    $drive = [IO.DriveInfo]::new($Path.Substring(0, 3))
    if ($drive.DriveType -ne [IO.DriveType]::Fixed) {
        throw 'Se requiere una unidad local fija.'
    }
    $parts = $Path.Substring(3).Split('\')
    $current = $Path.Substring(0, 3)
    foreach ($part in $parts) {
        if (!$part -or $part -eq '.' -or $part -eq '..' -or $part.EndsWith('.') -or $part.EndsWith(' ') -or $part -match '[<>:"/|?*;\x00-\x1f\x7f]') {
            throw 'No se permiten alias ni componentes ambiguos de ruta.'
        }
        $current = Join-Path $current $part
        $item = Get-Item -LiteralPath $current -Force -ErrorAction Stop
        if (!$item.PSIsContainer -or (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0)) {
            throw 'La ruta no es un directorio ordinario. No se modificó el destino.'
        }
    }
}

$local = [Environment]::GetFolderPath([Environment+SpecialFolder]::LocalApplicationData).TrimEnd('\')
Assert-PlainLocalDirectory $local
$root = Join-Path $local 'BlueSalamancaLab'
if ($root.Length -gt 240) { throw 'La ruta del laboratorio es demasiado larga.' }

# Refuse existing destination regardless of whether it is empty.
# No automatic deletion/overwrite/repair or creation of a second workspace.
$seen = Get-Item -LiteralPath $root -Force -ErrorAction SilentlyContinue
if ($null -ne $seen -or [IO.File]::Exists($root) -or [IO.Directory]::Exists($root)) {
    throw 'Ya existe el laboratorio, una instalación o un incidente. No se modificó. No repitas pedidos ni borres archivos.'
}

Assert-PlainLocalDirectory $PSScriptRoot
$source = Join-Path $PSScriptRoot 'BlueSalamanca.exe'
$exe = Get-Item -LiteralPath $source -Force -ErrorAction Stop
if ($exe.PSIsContainer -or (($exe.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) -or $exe.Length -le 0) {
    throw 'Compilá previamente un EXE local válido desde las fuentes.'
}

# New-Item has no Force here; every nested path is new. File.Copy
# overwrite=false and FileMode.CreateNew protect every file.
$created = New-Item -Path $root -ItemType Directory -ErrorAction Stop
Assert-PlainLocalDirectory $root
foreach ($child in @('BridgeLab', 'Preparacion', 'Evidencia', 'Trazas')) {
    $null = New-Item -Path (Join-Path $root $child) -ItemType Directory -ErrorAction Stop
}
$null = New-Item -Path (Join-Path $root 'BridgeLab\Actual') -ItemType Directory -ErrorAction Stop
[IO.File]::Copy($source, (Join-Path $root 'BlueSalamanca.exe'), $false)
foreach ($name in @('Sesion.lock', 'ControlDeUso.lock', 'BlueSalamancaLab.v1')) {
    $lock = [IO.File]::Open((Join-Path $root $name), [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
    try { $lock.Flush($true) } finally { $lock.Dispose() }
}
Write-Output 'Laboratorio nuevo inicializado; no se abrió el programa ni se envió ningún pedido.'
Write-Output (Join-Path $root 'BlueSalamanca.exe')
Write-Output 'Las dependencias externas deben configurarse y verificarse aparte. No uses material personal.'
