@echo off
rem Your PlayStation account ID, with chiaki-ng, on Windows 10 and 11 (there are others for Mac and Linux).
rem It downloads chiaki-ng from its official page, opens it, says what to press and, when you are done, deletes it with
rem everything it left behind. It never asks for your password: you type it on Sony's page, in your browser.
rem Double click for the menu, or:  psn-id-windows.bat get   psn-id-windows.bat delete   (-y: without asking)
rem PSN_ID_LANG=en or es chooses the language. This part only hands the rest of the file to PowerShell.
setlocal
title Chiaki Wii U
set "PSN_ID_FILE=%~f0"
set "PSN_ID_DO=%~1"
set "PSN_ID_YES=%~2"
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -Command "$t = [IO.File]::ReadAllText($env:PSN_ID_FILE); & ([scriptblock]::Create($t.Substring($t.IndexOf('#' + '--PowerShell--', [StringComparison]::Ordinal))))"
set "PSN_ID_END=%errorlevel%"
if not "%PSN_ID_END%"=="0" if "%PSN_ID_DO%"=="" pause
exit /b %PSN_ID_END%

#--PowerShell--
$ErrorActionPreference = 'Stop'
$language = $env:PSN_ID_LANG
if (-not $language) { $language = (Get-UICulture).Name }
$Spanish = $language -like 'es*'
$State = @{ Sure = ($env:PSN_ID_YES -eq '-y') }

# chiaki-ng's release, with the SHA-256 that GitHub publishes for each file. Other than these are not accepted.
$Version = '1.10.1'
$Arch = $env:PROCESSOR_ARCHITEW6432
if (-not $Arch) { $Arch = $env:PROCESSOR_ARCHITECTURE }
switch ($Arch) {
  'AMD64' { $Package = 'win_x64'; $MB = 119; $Sha = '6ca3f5e6780608104d79345ab7755cfa77fefc33a41ae10651a874c43f54ea57' }
  'ARM64' { $Package = 'win_arm64'; $MB = 95; $Sha = 'b69f753e076a59b2c13f1358a2bcb4a2e2a9d36f183a1614027f8d23ddf3779d' }
}
$Address = "https://github.com/chiaki-ng/chiaki-ng/releases/download/v$Version/chiaki-ng-$Package-MSYS2-portable-$Version.zip"

$Folder = Join-Path $env:LOCALAPPDATA 'chiaki-wiiu-psn-id'
$Unpacked = Join-Path $Folder 'chiaki-ng-Win'
$Program = Join-Path $Unpacked 'chiaki.exe'
$Ready = Join-Path $Folder 'ready.txt'  # it is all there: the last thing that is written
$Before = Join-Path $Folder 'before.txt'  # the traces that were there already: they are yours and are never deleted
# what chiaki-ng leaves outside its own folder: settings (in the registry), logs, caches
$Traces = @('HKCU:\Software\Chiaki', (Join-Path $env:APPDATA 'Chiaki'), (Join-Path $env:LOCALAPPDATA 'Chiaki'))

function T($es, $en) { if ($Spanish) { $es } else { $en } }
function Say($es, $en) { Write-Host (T $es $en) }
function Ask($es, $en) { "$(Read-Host (T $es $en))".Trim() }
function Confirm-It($es, $en) { $State.Sure -or ((Ask $es $en) -match '^[sy]') }
function Remove-It($path) { if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Recurse -Force } }
function Test-Open {
  $inside = $Folder + [IO.Path]::DirectorySeparatorChar
  [bool](Get-Process -Name 'chiaki' -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($inside, 'OrdinalIgnoreCase') })
}

function Save-Package($file) {
  $curl = Join-Path $env:SystemRoot 'System32\curl.exe'  # it is in Windows since 2018, and shows the progress
  if (Test-Path -LiteralPath $curl) {
    & $curl -fL --proto '=https' --retry 2 --progress-bar -o $file $Address
    if ($LASTEXITCODE -ne 0) { throw "curl: $LASTEXITCODE" }
  } else {
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    (New-Object Net.WebClient).DownloadFile($Address, $file)
  }
}

function Install-Program {
  if ((Test-Path -LiteralPath $Ready) -and (Test-Path -LiteralPath $Program)) { return }
  if (-not $Package) { throw (T "chiaki-ng no existe para este procesador ($Arch)." "There is no chiaki-ng for this processor ($Arch).") }
  if ([Environment]::OSVersion.Version.Major -lt 10) { throw (T 'chiaki-ng necesita Windows 10 u 11.' 'chiaki-ng needs Windows 10 or 11.') }
  Say "Se va a descargar chiaki-ng $Version de su página oficial en GitHub ($MB MB)." "chiaki-ng $Version will be downloaded from its official page on GitHub ($MB MB)."
  [void][IO.Directory]::CreateDirectory($Folder)
  if (-not (Test-Path -LiteralPath $Before)) {
    [IO.File]::WriteAllLines($Before, [string[]]@($Traces | Where-Object { Test-Path -LiteralPath $_ }))
  }
  $file = Join-Path $Folder 'download.part'
  try {
    try { Save-Package $file }
    catch { throw (T "No se pudo descargar. Comprueba tu conexión a Internet. ($($_.Exception.Message))" "It could not be downloaded. Check your Internet connection. ($($_.Exception.Message))") }
    if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $Sha) {
      throw (T 'El archivo descargado no es el que publicó chiaki-ng, así que se ha borrado sin abrirlo.' 'The downloaded file is not the one chiaki-ng published, so it was deleted without opening it.')
    }
    Say 'Descargado y comprobado. Preparándolo...' 'Downloaded and checked. Getting it ready...'
    Remove-It $Unpacked
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::ExtractToDirectory($file, $Folder)
    [IO.File]::WriteAllText($Ready, $Version)
  } finally { Remove-It $file }
}

function Show-Steps {
  Say @'

  QUÉ HACER EN CHIAKI-NG (está en inglés)

  1. Si te pregunta algo sobre PSN o Steam al abrirse, di que no. Si Windows te pide permiso
     para la red, también puedes decir que no: para esto no hace falta.
  2. Pulsa la rueda dentada de arriba a la derecha, luego «Consoles» y luego «Register New».
  3. Junto a «PSN Account-ID» hay dos botones. Usa el que prefieras:

     PSN Login       Se abre la página de Sony en tu navegador. Entra con tu cuenta. Al acabar sale
                     una página que solo pone «redirect»: copia su dirección entera, la de la barra
                     de arriba del navegador.
                     En chiaki-ng, pulsa «Click to Paste URL» y luego «Get Account ID», arriba a la
                     derecha. Esa dirección es privada: no se la pases a nadie.

     Public Lookup   Escribe tu ID online y pulsa «Submit». No pide contraseña, pero lo busca en
                     psn.flipscreen.games, que es una web de terceros, y solo te encuentra si tu
                     privacidad de PSN deja que cualquiera te busque. Si además se abre la página
                     de Sony, no le hagas caso.

  4. Copia el texto que sale en «PSN Account-ID». Son 12 caracteres y el último es «=».
     No hace falta registrar nada: ya puedes cerrar chiaki-ng.

'@ @'

  WHAT TO DO IN CHIAKI-NG

  1. If it asks anything about PSN or Steam when it opens, say no. If Windows asks for permission
     to use the network, you can say no too: it is not needed for this.
  2. Press the gear at the top right, then "Consoles", then "Register New".
  3. Next to "PSN Account-ID" there are two buttons. Use the one you prefer:

     PSN Login       Sony's page opens in your browser. Sign in with your account. At the end there
                     is a page that only says "redirect": copy its whole address, the one in the bar
                     at the top of the browser.
                     In chiaki-ng, press "Click to Paste URL" and then "Get Account ID", at the top
                     right. That address is private: do not give it to anybody.

     Public Lookup   Type your online ID and press "Submit". It does not ask for a password, but it
                     looks for it on psn.flipscreen.games, a third-party website, and only finds you
                     if your PSN privacy settings let anyone search for you. If Sony's page opens
                     too, ignore it.

  4. Copy the text that appears in "PSN Account-ID". It has 12 characters and the last one is "=".
     You do not need to register anything: chiaki-ng can be closed.

'@
}

# The 8 bytes in hexadecimal, last one first, as Apollo Save Tool shows them; nothing if it is not an ID.
function ConvertTo-Hex($id) {
  if ($id -notmatch '^[A-Za-z0-9+/]{11}=$') { return }
  $bytes = [Convert]::FromBase64String($id)
  [Array]::Reverse($bytes)
  -join ($bytes | ForEach-Object { $_.ToString('x2') })
}

function Test-Id {
  while ($true) {
    $id = Ask 'Pega aquí el ID para comprobarlo, o pulsa Intro para saltarte este paso' 'Paste the ID here to check it, or press Enter to skip this step'
    if (-not $id) { return }
    $hex = ConvertTo-Hex $id
    if ($hex) {
      Say "`n  Es correcto. En la Wii U puedes escribirlo de cualquiera de estas dos maneras:`n" "`n  It is right. On the Wii U you can type it in either of these two ways:`n"
      Write-Host "      $id"
      Write-Host "      $hex   $(T '(más fácil: sin mayúsculas ni símbolos)' '(easier: no capitals or symbols)')`n"
      return
    }
    Say '  Eso no parece un ID: tiene que tener 12 caracteres y acabar en «=».' '  That does not look like an ID: it must have 12 characters and end in "=".'
  }
}

function Get-Id {
  Install-Program
  Show-Steps
  Start-Process -FilePath $Program -WorkingDirectory $Unpacked
  Say 'chiaki-ng se está abriendo. La primera vez puede tardar un poco.' 'chiaki-ng is opening. The first time may take a while.'
  if ($State.Sure) { return }
  Test-Id
  if (Confirm-It '¿Borrar ya chiaki-ng y lo que ha dejado? (s/n)' 'Delete chiaki-ng and what it left behind now? (y/n)') {
    $State.Sure = $true
    try { Remove-Everything } finally { $State.Sure = $false }
  }
}

function Remove-Everything {
  if (-not (Test-Path -LiteralPath $Before)) { Say 'No hay nada que borrar: este script no ha instalado nada.' 'There is nothing to delete: this script has not installed anything.'; return }
  while (Test-Open) {
    if ($env:PSN_ID_YES -eq '-y') { throw (T 'chiaki-ng está abierto: ciérralo y vuelve a intentarlo.' 'chiaki-ng is open: close it and try again.') }
    if ((Ask 'chiaki-ng está abierto. Ciérralo y pulsa Intro (o escribe n para dejarlo)' 'chiaki-ng is open. Close it and press Enter (or type n to leave it)') -match '^n') { return }
  }
  $mine = [IO.File]::ReadAllLines($Before)
  $there = @($Traces | Where-Object { Test-Path -LiteralPath $_ })
  $kept = @($there | Where-Object { $mine -contains $_ })
  $gone = @($there | Where-Object { $mine -notcontains $_ }) + $Folder  # the last one: it has the list of what was there before
  Say 'Se va a borrar:' 'This will be deleted:'
  $gone | ForEach-Object { Write-Host "  $_" }
  if ($kept) {
    Say 'Esto NO se toca, porque ya usabas chiaki-ng antes:' 'This is NOT touched, because you were already using chiaki-ng:'
    $kept | ForEach-Object { Write-Host "  $_" }
  } elseif ($gone.Count -gt 1) {
    Say '(Si después has instalado chiaki-ng por tu cuenta, también perderá sus ajustes.)' '(If you installed chiaki-ng yourself afterwards, it will lose its settings too.)'
  }
  if (-not (Confirm-It '¿Borrarlo? (s/n)' 'Delete it? (y/n)')) { Say 'No se ha borrado nada.' 'Nothing was deleted.'; return }
  $gone | ForEach-Object { Remove-It $_ }
  Say 'Borrado. No queda nada de chiaki-ng.' 'Deleted. Nothing of chiaki-ng is left.'
}

function Show-Menu {
  while ($true) {
    Say "`nID de cuenta de PlayStation para Chiaki Wii U`n" "`nPlayStation account ID for Chiaki Wii U`n"
    Say '  1  Sacar mi ID (descarga chiaki-ng si hace falta, y lo abre)' '  1  Get my ID (downloads chiaki-ng if needed, and opens it)'
    Say '  2  Borrar chiaki-ng y todo lo que ha dejado' '  2  Delete chiaki-ng and everything it left behind'
    Say "  0  Salir`n" "  0  Leave`n"
    $choice = Ask 'Elige un número' 'Choose a number'
    Write-Host ''
    try {
      if ($choice -eq '1') { Get-Id } elseif ($choice -eq '2') { Remove-Everything } elseif (-not $choice -or $choice -eq '0') { return }
    } catch { Write-Host "`n$($_.Exception.Message)" -ForegroundColor Red }
  }
}

$what = $env:PSN_ID_DO
try {
  if (-not $what) { Show-Menu }
  elseif ($what -eq 'get') { Get-Id }
  elseif ($what -eq 'delete') { Remove-Everything }
  else { Say 'Uso: psn-id-windows.bat [get|delete] [-y]' 'Usage: psn-id-windows.bat [get|delete] [-y]'; exit 2 }
} catch { Write-Host "`n$($_.Exception.Message)" -ForegroundColor Red; exit 1 }
exit 0
