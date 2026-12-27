# =============================================================================
#  flash.ps1 - Compila, flashea y muestra los logs de un calefactor
# -----------------------------------------------------------------------------
#  Ejemplos:
#    .\flash.ps1 vevor-heater-1.yaml                 (primera vez, por USB)
#    .\flash.ps1 vevor-heater-1.yaml -Port COM3      (forzando el puerto)
#    .\flash.ps1 vevor-heater-1.yaml -Ota            (actualización por WiFi/OTA)
#    .\flash.ps1 vevor-heater-1.yaml -NoLogs         (solo flashear)
#
#  Si PowerShell bloquea la ejecución de scripts:
#    powershell -ExecutionPolicy Bypass -File .\flash.ps1 vevor-heater-1.yaml
# =============================================================================
param(
    [Parameter(Mandatory = $true, Position = 0)]
    [string]$Config,

    [string]$Port = '',

    [switch]$Ota,

    [switch]$NoLogs
)

$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot

# En Windows, la caché de ESP-IDF en %LOCALAPPDATA% puede superar el límite de
# 260 caracteres de ruta. Usamos una ruta corta salvo que ya hayas definido la
# variable de entorno ESPHOME_ESP_IDF_PREFIX.
if (-not $env:ESPHOME_ESP_IDF_PREFIX) {
    $env:ESPHOME_ESP_IDF_PREFIX = 'C:\ESPHome\idf'
}

$esphome = Join-Path $PSScriptRoot '.venv\Scripts\esphome.exe'
if (-not (Test-Path -LiteralPath $esphome)) {
    # Permite ejecutar este script desde una copia del proyecto (p. ej. un
    # clon o subcarpeta) usando el .venv de la carpeta padre.
    $esphome = Join-Path $PSScriptRoot '..\.venv\Scripts\esphome.exe'
}
if (-not (Test-Path -LiteralPath $esphome)) {
    throw 'No existe .venv. Ejecuta primero:  .\install.ps1'
}
if (-not (Test-Path -LiteralPath $Config)) {
    throw "No se encontró el archivo de configuración '$Config'."
}
if ($Ota -and $Port) {
    throw 'Usa -Ota o -Port, no ambos a la vez.'
}

$esphomeArgs = @('run', $Config)
if ($Ota) {
    $esphomeArgs += @('--device', 'OTA')
} elseif ($Port) {
    $esphomeArgs += @('--device', $Port)
}
if ($NoLogs) {
    $esphomeArgs += '--no-logs'
}

& $esphome @esphomeArgs
exit $LASTEXITCODE
