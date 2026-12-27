# =============================================================================
#  install.ps1 - Crea el entorno virtual e instala ESPHome
# -----------------------------------------------------------------------------
#  Uso (desde PowerShell, en la carpeta del proyecto):
#    powershell -ExecutionPolicy Bypass -File .\install.ps1
# =============================================================================
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot

$python = Get-Command python -ErrorAction SilentlyContinue
if (-not $python) {
    throw 'No se encontró Python en el PATH. Instala Python 3.10 o superior y marca "Add python.exe to PATH".'
}

if (-not (Test-Path -LiteralPath '.\.venv\Scripts\python.exe')) {
    Write-Host 'Creando entorno virtual .venv ...'
    & python -m venv .venv
    if ($LASTEXITCODE -ne 0) { throw 'No se pudo crear el entorno virtual.' }
}

Write-Host 'Instalando dependencias (ESPHome) ...'
& '.\.venv\Scripts\python.exe' -m pip install --upgrade pip
if ($LASTEXITCODE -ne 0) { throw 'No se pudo actualizar pip.' }
& '.\.venv\Scripts\python.exe' -m pip install -r requirements.txt
if ($LASTEXITCODE -ne 0) { throw 'No se pudo instalar ESPHome.' }

Write-Host ''
Write-Host 'Entorno listo:'
& '.\.venv\Scripts\esphome.exe' version
