# Fabrique le paquet MSIX du Microsoft Store. Le Store le signe lui-meme.
# Exes : dossier des trois .exe. Sortie : fichier .msix.
param([Parameter(Mandatory)][string]$Exes, [Parameter(Mandatory)][string]$Sortie)

$ErrorActionPreference = 'Stop'
$racine = (Resolve-Path "$PSScriptRoot\..\..").Path
$sdk = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\10.*\x64\makeappx.exe" | Sort-Object { [version]$_.Directory.Parent.Name } | Select-Object -Last 1
if (-not $sdk) { throw 'SDK Windows introuvable' }
$outils = $sdk.DirectoryName
$dossier = Join-Path ([IO.Path]::GetTempPath()) 'easylanguage-msix'
Remove-Item -Recurse -Force $dossier -ErrorAction SilentlyContinue
New-Item -ItemType Directory $dossier | Out-Null

Copy-Item "$Exes\easylang.exe", "$Exes\easy_debogueur.exe", "$Exes\easy_editeur.exe" $dossier
Copy-Item -Recurse "$racine\exemples", "$racine\bibliotheque", "$PSScriptRoot\images" $dossier
Copy-Item "$racine\GUIDE_UTILISATEUR.md", "$racine\LICENSE" $dossier
$version = (Get-Item "$dossier\easy_editeur.exe").VersionInfo.FileVersion
$m = [IO.File]::ReadAllText("$PSScriptRoot\AppxManifest.xml").Replace('Version="0.0.0.0"', "Version=`"$version`"")
[IO.File]::WriteAllText("$dossier\AppxManifest.xml", $m)

$config = Join-Path ([IO.Path]::GetTempPath()) 'easylanguage-pri.xml'
& "$outils\makepri.exe" createconfig /cf $config /dq fr-FR /o | Out-Null
& "$outils\makepri.exe" new /pr $dossier /cf $config /mn "$dossier\AppxManifest.xml" /of "$dossier\resources.pri" /o | Out-Null
if ($LASTEXITCODE) { throw 'makepri a echoue' }
& "$outils\makeappx.exe" pack /d $dossier /p $Sortie /o /v > "$dossier.log"
$code = $LASTEXITCODE
Get-Content "$dossier.log" | Where-Object { $code -or $_ -match 'succeeded' }
if ($code) { throw 'makeappx a echoue' }
