# Attaque la mise a jour de l'editeur avec un faux GitHub. Change le fichier hosts
# et les certificats de la machine : a lancer seulement sur une machine jetable.
param([Parameter(Mandatory)][string]$Dossier, [Parameter(Mandatory)][string]$Ancien)

$ErrorActionPreference = 'Stop'
if (-not $env:CI) { throw 'Cet essai change les certificats de la machine : seulement en CI.' }
$exe = Join-Path $Dossier 'easy_editeur.exe'
$journal = "$env:APPDATA\EasyLanguage\editeur.log"
$recu = "$env:LOCALAPPDATA\EasyLanguage\maj\installateur.exe"
$hosts = "$env:SystemRoot\System32\drivers\etc\hosts"
$t = Join-Path $env:RUNNER_TEMP 'faux_github'
New-Item -ItemType Directory -Force $t | Out-Null
$echecs = 0
function Verifier($nom, $vrai) { if ($vrai) { Write-Host "ok     $nom" } else { Write-Host "ECHEC  $nom"; $script:echecs++ } }

# Une recherche de mise a jour ; rend ce que dit le journal.
function Chercher($cas) {
    Set-Content "$t\cas.txt" $cas
    Remove-Item $journal -ErrorAction SilentlyContinue
    $script:p = Start-Process $exe -PassThru
    for ($i = 0; $i -lt 120; $i++) {
        Start-Sleep -Milliseconds 250
        $dit = Get-Content -Raw -Encoding utf8 $journal -ErrorAction SilentlyContinue
        if ($p.HasExited -or $dit -match 'jour \S+ (prête|disponible)|déjà la dernière|illisible' -or ($dit -match 'pas de réponse de github')) { break }
    }
    Start-Sleep -Milliseconds 500
    "$dit"
}
function Fermer { if (-not $p.HasExited) { [void]$p.CloseMainWindow(); if (-not $p.WaitForExit(8000)) { Stop-Process $p } } }

$neuf = "$t\neuf.exe"
$garde = Get-Content -Raw $hosts
Get-Process easy_editeur -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep 1
Copy-Item $exe $neuf
$openssl = 'C:\Program Files\Git\usr\bin\openssl.exe'
& $openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj '/CN=github.com' -addext 'subjectAltName=DNS:github.com' -keyout "$t\cle.pem" -out "$t\cert.pem" 2>$null
$serveur = $null
$racine = $null
try {
    Copy-Item -Force $Ancien $exe
    Remove-Item $recu -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Force (Split-Path $recu) | Out-Null
    Stop-Service W3SVC, WAS -Force -ErrorAction SilentlyContinue # port 80
    $serveur = Start-Process python -ArgumentList "`"$PSScriptRoot\faux_github.py`"", "$t\cert.pem", "$t\cle.pem", $t -PassThru -RedirectStandardOutput "$t\pret.txt" -RedirectStandardError "$t\erreurs.txt" -NoNewWindow
    for ($i = 0; $i -lt 60 -and -not (Get-Content "$t\pret.txt" -ErrorAction SilentlyContinue); $i++) { Start-Sleep -Milliseconds 250 }
    Add-Content $hosts "`r`n127.0.0.1 github.com"
    ipconfig /flushdns | Out-Null

    $dit = Chercher 'faux_certificat'
    Verifier 'faux certificat refuse' ($dit -match 'pas de réponse de github' -and -not (Test-Path $recu) -and -not (Test-Path "$t\visites.txt"))
    Fermer

    # Desormais Windows croit le faux site : seules les verifications de l'editeur restent.
    $racine = Import-Certificate "$t\cert.pem" -CertStoreLocation Cert:\LocalMachine\Root

    $page = try { (Invoke-WebRequest 'https://github.com/abiyeenzo/easy-language/releases/latest/download/maj.json').Content } catch { "$_" }
    Write-Host "faux site : $page"
    $dit = Chercher 'temoin'
    Verifier 'temoin : le faux site est bien lu, fichier conforme accepte' ($dit -match 'prête' -and (Test-Path $recu))
    if ($echecs) { Write-Host $dit; Get-Content "$t\pret.txt", "$t\erreurs.txt", "$t\visites.txt" -ErrorAction SilentlyContinue | Write-Host; throw 'essai sans valeur : le temoin a echoue' }
    $change = $true
    try { [IO.File]::WriteAllText($recu, 'change') } catch { $change = $false }
    Verifier 'fichier verifie protege contre un changement' (-not $change)
    $supprime = $true
    try { [IO.File]::Delete($recu) } catch { $supprime = $false }
    Verifier 'fichier verifie protege contre une suppression' (-not $supprime)
    Stop-Process $p

    foreach ($cas in 'truque', 'coupe', 'erreur', 'geant', 'vers_http', 'sans_empreinte', 'empreinte_courte', 'etiquette', 'ancienne', 'geante', 'page_geante', 'page_coupee', 'octets') {
        Start-Sleep -Milliseconds 300
        # un installateur etranger attend deja a la bonne place
        [IO.File]::WriteAllText($recu, 'MZ etranger')
        $dit = Chercher $cas
        $vivant = -not $p.HasExited
        Fermer
        Start-Sleep -Milliseconds 300
        Verifier "$cas refuse" ($vivant -and $dit.Length -gt 0 -and $dit -notmatch 'prête|Plantage' -and (Get-Content -Raw -Encoding utf8 $journal) -notmatch 'Mise à jour lancée')
    }
    Verifier 'rien demande en clair' (-not (Select-String -Quiet -Path "$t\visites.txt" -Pattern ' 80 '))
    Write-Host (Get-Content -Raw "$t\visites.txt")
} finally {
    [IO.File]::WriteAllText($hosts, $garde)
    ipconfig /flushdns | Out-Null
    if ($racine) { Remove-Item "Cert:\LocalMachine\Root\$($racine.Thumbprint)" }
    if ($serveur) { Stop-Process $serveur -ErrorAction SilentlyContinue }
    Get-Process easy_editeur -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep 1
    Remove-Item $recu -ErrorAction SilentlyContinue
    Copy-Item -Force $neuf $exe
}
if ($echecs) { Write-Host "$echecs echec(s)"; exit 1 }
exit 0
