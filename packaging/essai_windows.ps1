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
Verifier 'saisie accentuee' (Lancer "soit n = demande `"nom ? `"`naffiche n longueur(n)" "Zo$e") "Zo$e 3$"
Verifier 'console' ("affiche 6 * 7`nquitter" | & $easylang --console) '42'
Verifier 'module standard' (Lancer "importe math`naffiche math.racine(16)") '^4'
Verifier 'recursion sans fin' (Lancer "fonction f(n):`n    retourne f(n + 1)`naffiche f(1)") '(?i)erreur'
Verifier 'web.lire en HTTPS' (Lancer "importe web`naffiche web.lire(`"https://example.com`")") 'Example Domain'
Verifier 'web.lire, site absent' (Lancer "importe web`naffiche web.lire(`"https://absent.invalid`")") 'site introuvable'

$site = Start-Process $easylang "`"$Dossier\exemples\web\site.elg`"" -PassThru -WindowStyle Hidden
try {
    Verifier 'site local' (curl.exe -s --retry 10 --retry-connrefused --retry-delay 1 'http://127.0.0.1:8080/bonjour?nom=%3Cb%3E') 'Bonjour &lt;b&gt; !'
    Verifier 'page absente' (curl.exe -s -o NUL -w '%{http_code}' 'http://127.0.0.1:8080/rien') '^404$'
} finally { Stop-Process $site -ErrorAction SilentlyContinue }

foreach ($exemple in Get-ChildItem "$Dossier\exemples\*.elg") {
    "Alice`n25" | & $easylang $exemple.FullName 2>&1 | Out-Null
    Verifier "exemple $($exemple.Name)" $LASTEXITCODE '^0$'
}

$editeur = Start-Process "$Dossier\easy_editeur.exe" "`"$Dossier\exemples\bonjour.elg`"" -PassThru
Start-Sleep 5
$editeur.Refresh()
Verifier 'editeur ouvert' (-not $editeur.HasExited) 'True'
Verifier "titre de l'editeur" $editeur.MainWindowTitle 'bonjour\.elg'
if ($Capture) {
    Add-Type -AssemblyName System.Windows.Forms, System.Drawing
    $ecran = [Windows.Forms.Screen]::PrimaryScreen.Bounds
    $image = [Drawing.Bitmap]::new($ecran.Width, $ecran.Height)
    [Drawing.Graphics]::FromImage($image).CopyFromScreen($ecran.Location, [Drawing.Point]::Empty, $ecran.Size)
    $image.Save($Capture)
}
Stop-Process $editeur -ErrorAction SilentlyContinue

Remove-Item -Recurse -Force $travail
if ($echecs) { Write-Host "$echecs echec(s)"; exit 1 }
Write-Host 'Tout fonctionne sous Windows.'
exit 0
