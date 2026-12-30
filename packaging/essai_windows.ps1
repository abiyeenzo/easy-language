# Essaie les .exe sur un vrai Windows. Dossier : celui de l'installation.
param([Parameter(Mandatory)][string]$Dossier, [string]$Capture)

$ErrorActionPreference = 'Stop'
$OutputEncoding = [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
$easylang = Join-Path $Dossier 'easylang.exe'
$echecs = 0

function Verifier($nom, $obtenu, $motif) {
    $texte = ($obtenu | Out-String).Trim()
    if ($texte -match $motif) { Write-Host "ok     $nom" }
    else { Write-Host "ECHEC  $nom`n       attendu : $motif`n       obtenu  : $texte"; $script:echecs++ }
}

# Un dossier avec espace et accents, comme chez beaucoup d'utilisateurs.
$travail = Join-Path ([IO.Path]::GetTempPath()) "essai $([char]0xE9)t$([char]0xE9)"
New-Item -ItemType Directory -Force $travail | Out-Null

function Lancer($code, $saisie = '') {
    $fichier = Join-Path $travail 'programme.elg'
    [IO.File]::WriteAllText($fichier, $code)
    $saisie | & $easylang $fichier 2>&1
}

Verifier 'version' (& $easylang --version) '^Easy Language \d+\.\d+\.\d+'
$e = [char]0xE9
Verifier 'accents' (Lancer "affiche `"${e}t${e}`" longueur(`"${e}t${e}`")") "^${e}t${e} 3$"
Verifier 'saisie accentuee' (Lancer "demande(n, `"nom ? `")`naffiche n longueur(n)" "Zo$e") "Zo$e 3$"
Verifier 'console' ("affiche 6 * 7`nquitter" | & $easylang --console) '42'
Verifier 'module standard' (Lancer "importe math`naffiche math.racine(16)") '^4'
Verifier 'recursion sans fin' (Lancer "fonction f(n):`n    retourne f(n + 1)`naffiche f(1)") '(?i)erreur'
Verifier 'web.lire en HTTPS' (Lancer "importe web`naffiche web.lire(`"https://example.com`")") 'Example Domain'
Push-Location $travail
Copy-Item "$env:SystemRoot\System32\whoami.exe" curl.exe
Set-Content curl.bat '@echo PIEGE'
Verifier 'faux curl ignore' (Lancer "importe web`naffiche web.lire(`"https://example.com`")") 'Example Domain'

Verifier 'classe' (Lancer "classe A:`n    fonction creer(soi nom):`n        soi.nom = nom`naffiche A(`"Awa`").nom") '^Awa$'
Verifier 'json' (Lancer "importe json`naffiche json.ecrire({`"a`": [1, 2.0]})") '^\{"a": \[1, 2\.0\]\}$'
$base = (Join-Path $travail 'essai.base').Replace('\', '/')
Verifier 'base' (Lancer "importe base`nsoit b = base.ouvrir(`"$base`")`nbase.ajouter(b, `"t`", {`"n`": 5})`naffiche base.tout(base.ouvrir(`"$base`"), `"t`")") '^\[\{n: 5, id: 1\}\]$'

Verifier 'fenetre de dessin' (Lancer "importe dessin`ndessin.ouvrir(`"Essai`" 200 100)`nsoit n = 0`ntantque dessin.montrer() alors:`n    dessin.effacer(`"bleu`")`n    n += 1`n    si n == 30 alors:`n        dessin.fermer()`naffiche `"images`" n") '^images 30$'

Verifier 'son' (Lancer "importe son`nson.note(`"do`" 0.1)`nson.effet(`"tir`")`nson.attendre()`naffiche f`"{'fini'}`"") '^fini$'

$jeu = Join-Path $travail 'jeu.elg'
[IO.File]::WriteAllText($jeu, "importe math`naffiche `"seul`" math.racine(16) arguments()")
& $easylang construire $jeu | Out-Null
$seul = Join-Path $travail 'seul'
New-Item -ItemType Directory -Force $seul | Out-Null
Move-Item (Join-Path $travail 'jeu.exe') $seul
Verifier 'programme construit' (& (Join-Path $seul 'jeu.exe') a 2>&1) '^seul 4 \[a\]$'
[IO.File]::WriteAllText($jeu, "affiche natif.lire_fichier(`"C:/Windows/win.ini`")")
Verifier 'mode protege' (& $easylang --protege $jeu 2>&1) 'interdit en mode protege'
Pop-Location
Verifier 'web.lire, site absent' (Lancer "importe web`naffiche web.lire(`"https://absent.invalid`")") 'site introuvable'

$site = Start-Process $easylang "`"$Dossier\exemples\web\site.elg`"" -PassThru -WindowStyle Hidden
try {
    Verifier 'site local' (curl.exe -s --retry 10 --retry-connrefused --retry-delay 1 'http://127.0.0.1:8080/bonjour?nom=%3Cb%3E') 'Bonjour &lt;b&gt; !'
    Verifier 'autre domaine refuse' (curl.exe -s -o NUL -w '%{http_code}' -H 'Host: pirate.example' 'http://127.0.0.1:8080/') '^403$'
    Verifier 'page absente' (curl.exe -s -o NUL -w '%{http_code}' 'http://127.0.0.1:8080/rien') '^404$'
} finally { Stop-Process $site -ErrorAction SilentlyContinue }

foreach ($exemple in Get-ChildItem "$Dossier\exemples\*.elg") {
    "Alice`n25" | & $easylang $exemple.FullName 2>&1 | Out-Null
    Verifier "exemple $($exemple.Name)" $LASTEXITCODE '^0$'
}

# Ouvre le fichier par son association .elg, comme un double-clic, puis F5.
$ouvert = Join-Path $travail 'mon programme.elg'
[IO.File]::WriteAllText($ouvert, "affiche `"Bonjour depuis l'editeur`" 6 * 7`n")
Invoke-Item $ouvert
Start-Sleep 4
$editeur = Get-Process easy_editeur -ErrorAction SilentlyContinue | Select-Object -First 1
Verifier 'double-clic sur un .elg' $editeur.MainWindowTitle 'mon programme\.elg'
if ($editeur) {
    $clavier = New-Object -ComObject WScript.Shell
    [void]$clavier.AppActivate($editeur.Id)
    Start-Sleep 1
    $clavier.SendKeys('{F5}')
    Start-Sleep 3
    Verifier 'editeur toujours ouvert apres F5' (-not $editeur.HasExited) 'True'
}
if ($Capture) {
    Add-Type -AssemblyName System.Windows.Forms, System.Drawing
    $ecran = [Windows.Forms.Screen]::PrimaryScreen.Bounds
    $image = [Drawing.Bitmap]::new($ecran.Width, $ecran.Height)
    [Drawing.Graphics]::FromImage($image).CopyFromScreen($ecran.Location, [Drawing.Point]::Empty, $ecran.Size)
    $image.Save($Capture)
}
if ($editeur) { Stop-Process $editeur -ErrorAction SilentlyContinue; Start-Sleep 1 }

function OuvrirEtLancer($code) {
    [IO.File]::WriteAllText($ouvert, $code)
    Invoke-Item $ouvert
    Start-Sleep 3
    $e = Get-Process easy_editeur | Select-Object -First 1
    [void]$clavier.AppActivate($e.Id)
    Start-Sleep 1
    $clavier.SendKeys('{F5}')
    Start-Sleep 2
    $e
}

# Une reponse a 'demande', puis une boucle sans fin : arret, puis fermeture.
$temoin = (Join-Path $travail 'reponse.txt').Replace('\', '/')
$editeur = OuvrirEtLancer "importe os`ndemande(n, `"nom ? `")`nos.ecrire_fichier(`"$temoin`" n)`ntantque vrai alors:`n    os.dormir(1)`n"
$clavier.SendKeys('Awa{ENTER}')
Start-Sleep 2
Verifier 'reponse envoyee depuis l''editeur' (Get-Content $temoin -ErrorAction SilentlyContinue) '^Awa$'
Verifier 'programme en cours' @(Get-Process easylang -ErrorAction SilentlyContinue).Count '^1$'
$clavier.SendKeys('+{F5}')
Start-Sleep 2
Verifier 'Maj+F5 arrete le programme' @(Get-Process easylang -ErrorAction SilentlyContinue).Count '^0$'
$clavier.SendKeys('{F5}')
Start-Sleep 2
Verifier 'relance' @(Get-Process easylang -ErrorAction SilentlyContinue).Count '^1$'
[void]$editeur.CloseMainWindow()
Start-Sleep 2
Verifier 'editeur ferme' $editeur.HasExited 'True'
Verifier 'programme arrete avec l''editeur' @(Get-Process easylang -ErrorAction SilentlyContinue).Count '^0$'

Remove-Item -Recurse -Force $travail -ErrorAction SilentlyContinue
if ($echecs) { Write-Host "$echecs echec(s)"; exit 1 }
Write-Host 'Tout fonctionne sous Windows.'
exit 0
