# Essaie la mise a jour de l'editeur sur un vrai Windows : telechargement de la
# version en ligne par un editeur ancien, puis installateur de ce depot.
param([Parameter(Mandatory)][string]$Dossier, [Parameter(Mandatory)][string]$Ancien, [Parameter(Mandatory)][string]$Installateur)

$ErrorActionPreference = 'Stop'
$exe = Join-Path $Dossier 'easy_editeur.exe'
$journal = "$env:APPDATA\EasyLanguage\editeur.log"
$neuf = (Get-FileHash $exe).Hash
$echecs = 0

function Verifier($nom, $vrai) { if ($vrai) { Write-Host "ok     $nom" } else { Write-Host "ECHEC  $nom"; $script:echecs++ } }
function Attendre($condition, $secondes) {
    for ($i = 0; $i -lt $secondes * 4; $i++) { if (& $condition) { return $true }; Start-Sleep -Milliseconds 250 }
    $false
}
function Empreinte { try { (Get-FileHash $exe -ErrorAction Stop).Hash } catch { '' } }

Get-Process easy_editeur -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep 1
Remove-Item $journal -ErrorAction SilentlyContinue
Copy-Item -Force $Ancien $exe
$vieux = (Get-FileHash $exe).Hash
$p = Start-Process $exe -PassThru
[void](Attendre { (Get-Content -Raw $journal -ErrorAction SilentlyContinue) -match 'jour .*(prête|disponible|réponse|refusée)' } 60)
$dit = Get-Content -Raw $journal -Encoding utf8
if ($dit -match 'pas de réponse') { Write-Host 'saute  GitHub ne repond pas a cette machine' ; Write-Host $dit; Stop-Process $p }
else {
    Verifier 'mise a jour recue et verifiee' ($dit -match 'prête')
    [void]$p.CloseMainWindow()
    Verifier 'editeur ferme' ($p.WaitForExit(10000))
    Verifier 'editeur remplace tout seul' (Attendre { $h = Empreinte; $h -and $h -ne $vieux } 90)
}
[void](Attendre { -not (Get-Process *installateur* -ErrorAction SilentlyContinue) } 60)
Write-Host (Get-Content -Raw $journal -Encoding utf8)

# Installateur de ce depot : il attend la fermeture, installe, puis rouvre le fichier.
$fichier = Join-Path $env:USERPROFILE "mon programme $([char]0xE9)t$([char]0xE9).elg"
[IO.File]::WriteAllText($fichier, 'affiche 1')
Copy-Item -Force $Ancien $exe
$p = Start-Process $exe -PassThru
Start-Sleep 2
$i = Start-Process $Installateur "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /NOCLOSEAPPLICATIONS /attendre=$($p.Id) /relancer=1 `"/fichier=$fichier`"" -PassThru
Start-Sleep 4
Verifier 'installateur en attente' (-not $i.HasExited -and (Empreinte) -eq $vieux)
Stop-Process $p
Verifier 'installateur fini' ($i.WaitForExit(90000))
Verifier 'nouvel editeur en place' ((Empreinte) -eq $neuf)
Verifier 'fichier rouvert' (Attendre { (Get-Process easy_editeur -ErrorAction SilentlyContinue).MainWindowTitle -like "*mon programme*" } 20)
Get-Process easy_editeur -ErrorAction SilentlyContinue | Stop-Process -Force
Remove-Item $fichier
if ($echecs) { Write-Host "$echecs echec(s)"; exit 1 }
exit 0
