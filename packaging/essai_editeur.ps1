# Pilote l'editeur au clavier sur un vrai Windows. Dossier : celui des .exe.
param([Parameter(Mandatory)][string]$Dossier, [string]$Captures)

$ErrorActionPreference = 'Stop'
$OutputEncoding = [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -Namespace Win -Name Api -MemberDefinition @'
[StructLayout(LayoutKind.Sequential)] public struct R { public int g, h, d, b; }
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr f, out R r);
[DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
[DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassNameW(IntPtr f, System.Text.StringBuilder s, int n);
[DllImport("user32.dll")] public static extern void mouse_event(uint quoi, int x, int y, int molette, IntPtr plus);
'@
[void][Win.Api]::SetProcessDPIAware()
$echecs = 0
$exe = Join-Path $Dossier 'easy_editeur.exe'
$clavier = New-Object -ComObject WScript.Shell
# pas dans TEMP : les boites de Windows refusent de s'y ouvrir
$travail = Join-Path $env:USERPROFILE "editeur $([char]0xE9)t$([char]0xE9)"
Remove-Item -Recurse -Force $travail -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $travail | Out-Null
if ($Captures) { New-Item -ItemType Directory -Force $Captures | Out-Null }

function Verifier($nom, $obtenu, $attendu) {
    $texte = ($obtenu | Out-String).Trim() -replace "`r", ''
    if ($texte -ceq $attendu) { Write-Host "ok     $nom" }
    else { Write-Host "ECHEC  $nom`n--- attendu`n$attendu`n--- obtenu`n$texte`n---"; $script:echecs++ }
}

function Touches($t, $attente = 350) { [Windows.Forms.SendKeys]::SendWait($t); Start-Sleep -Milliseconds $attente }

# Depuis le coin haut gauche de la fenetre, ou droit si x est negatif.
function Cliquer($x, $y, $attente = 500) {
    [void][Win.Api]::GetWindowRect($e.MainWindowHandle, [ref]$r)
    [void][Win.Api]::SetCursorPos($(if ($x -lt 0) { $r.d + $x } else { $r.g + $x }), $r.h + $y)
    Start-Sleep -Milliseconds 150
    [Win.Api]::mouse_event(2, 0, 0, 0, [IntPtr]::Zero)
    [Win.Api]::mouse_event(4, 0, 0, 0, [IntPtr]::Zero)
    Start-Sleep -Milliseconds $attente
}

function Capturer($nom) {
    if (-not $Captures) { return }
    $e = [Windows.Forms.Screen]::PrimaryScreen.Bounds
    $image = [Drawing.Bitmap]::new($e.Width, $e.Height)
    [Drawing.Graphics]::FromImage($image).CopyFromScreen($e.Location, [Drawing.Point]::Empty, $e.Size)
    $image.Save((Join-Path $Captures "$nom.png"))
}

function Attendre($condition, $secondes = 10) {
    for ($i = 0; $i -lt $secondes * 5; $i++) { if (& $condition) { return $true }; Start-Sleep -Milliseconds 200 }
    $false
}

# Les boites de Windows ont la classe #32770 ; leur delai d'ouverture varie.
function AttendreBoite {
    $debut = Get-Date
    $classe = [Text.StringBuilder]::new(64)
    $vue = Attendre { [void][Win.Api]::GetClassNameW([Win.Api]::GetForegroundWindow(), $classe, 64); "$classe" -eq '#32770' } 30
    Write-Host "       boite : $vue apres $([int]((Get-Date) - $debut).TotalMilliseconds) ms (devant : $classe)"
    Start-Sleep -Milliseconds 800
    $vue
}

function Ouvrir($nom, $code) {
    $script:fichier = Join-Path $travail $nom
    [IO.File]::WriteAllText($fichier, $code)
    Start-Process $exe "`"$fichier`""
    [void](Attendre { $script:e = Get-Process easy_editeur -ErrorAction SilentlyContinue | Select-Object -First 1; $e -and $e.MainWindowTitle -like "*$nom*" })
    [void]$clavier.AppActivate($e.Id)
    Start-Sleep -Milliseconds 900
}

function Contenu {
    Touches '^s' 600
    for ($i = 0; ; $i++) {
        try { return [IO.File]::ReadAllText($fichier) }
        catch [IO.IOException] { if ($i -ge 20) { throw }; Start-Sleep -Milliseconds 200 }
    }
}

Start-Process $exe
Start-Sleep 2
$e = Get-Process easy_editeur
[void]$clavier.AppActivate($e.Id)
$r = New-Object Win.Api+R
[void][Win.Api]::GetWindowRect($e.MainWindowHandle, [ref]$r)
$zone = [Windows.Forms.Screen]::PrimaryScreen.WorkingArea
Verifier 'fenetre dans l''ecran' ($r.h -ge $zone.Top -and $r.b -le $zone.Bottom + 8) 'True'
Capturer '01-accueil'

Ouvrir 'fautes.elg' "soit prenom = `"Awa`"`nafiche `"Bonjour`" prenom`nsi prenom == `"Awa`"`n    affiche `"oui`"`n"
Verifier 'une seule fenetre' @(Get-Process easy_editeur).Count '1'
Capturer '02-fautes'
Touches '{F8}' 700
Capturer '03-carte'
Touches '%{ENTER}' 1200
Touches '{F8}' 700
Touches '%{ENTER}' 1200
Capturer '04-corrige'
Verifier 'fautes corrigees' (Contenu) "soit prenom = `"Awa`"`naffiche `"Bonjour`" prenom`nsi prenom == `"Awa`" alors:`n    affiche `"oui`""

Ouvrir 'frappe.elg' "soit total = 3`n"
Touches '^{END}affiche lon' 700
Capturer '05-suggestions'
Touches '{TAB}' 500
Capturer '06-arguments'
Verifier 'suggestion acceptee' (Contenu) "soit total = 3`naffiche longueur()"

Ouvrir 'edition.elg' "soit a = 1`nsoit b = 2`nsoit c = 3`n"
Touches '^{HOME}^d'
Verifier 'dupliquer' (Contenu) "soit a = 1`nsoit a = 1`nsoit b = 2`nsoit c = 3"
Touches '^z'
Verifier 'annuler' (Contenu) "soit a = 1`nsoit b = 2`nsoit c = 3"
Touches '^{HOME}%{DOWN}'
Verifier 'descendre la ligne' (Contenu) "soit b = 2`nsoit a = 1`nsoit c = 3"
Touches '^/'
Verifier 'commenter' (Contenu) "soit b = 2`n# soit a = 1`nsoit c = 3"
Touches '^/'
Touches '^a'
Touches '^c'
Touches '{DOWN}'
Touches '^v' 600
Verifier 'copier et coller' (Contenu) "soit b = 2`nsoit a = 1`nsoit c = 3`nsoit b = 2`nsoit a = 1`nsoit c = 3"
Touches '^{HOME}^f' 500
Touches 'soit' 600
Capturer '07-recherche'
Touches '{ESC}{ESC}'

Ouvrir 'pas.elg' "importe math`nsoit total = 0`npour i de 1 jusqua 5 alors:`n    soit carre = i * i`n    total += carre`naffiche `"total`" total`n"
Touches '^g' 500
Touches '5{ENTER}' 500
Touches '{F9}'
Touches '{F6}' 2500
Capturer '08-debogueur'
Touches '{F7}' 1200
Touches '{F10}' 1200
Capturer '09-pas'
Verifier 'debogueur en cours' @(Get-Process easy_debogueur -ErrorAction SilentlyContinue).Count '1'
Touches '+{F5}' 1200
Verifier 'debogueur arrete' @(Get-Process easy_debogueur -ErrorAction SilentlyContinue).Count '0'

Ouvrir 'cadeau.elg' "affiche `"Bonjour`" 6 * 7`n"
Touches '^+b'
Verifier 'boite de creation' (AttendreBoite) 'True'
Capturer '10-creer'
Touches '{ENTER}'
$cadeau = Join-Path $travail 'cadeau.exe'
Verifier 'exe cree' (Attendre { Test-Path $cadeau }) 'True'
Start-Sleep 1
Capturer '11-cree'
Verifier 'exe lance seul' $(if (Test-Path $cadeau) { & $cadeau }) 'Bonjour 42'

Touches '^+p' 600
Capturer '12-palette'
Touches 'theme' 600
Touches '{ENTER}' 800
Capturer '13-clair'
Ouvrir 'erreur.elg' "fonction diviser(a b):`n    retourne a / b`n`nclasse Compte:`n    fonction creer(soi nom):`n        soi.nom = nom`n`naffiche `"debut`"`naffiche diviser(4 0)`n"
Touches '{F5}' 2000
Capturer '14-erreur'
Touches '^+p' 500
Touches 'theme' 500
Touches '{ENTER}' 500

# a la souris : Lancer, puis un fichier de la liste
Ouvrir 'souris.elg' "importe os`nos.ecrire_fichier(`"vu.txt`" `"oui`")`naffiche `"fini`"`n"
Cliquer -60 54 2000
Verifier 'bouton Lancer' (Get-Content (Join-Path $travail 'vu.txt') -ErrorAction SilentlyContinue) 'oui'
Cliquer 80 126 800
$e.Refresh()
Verifier 'clic sur un fichier' ($e.MainWindowTitle -like '*cadeau.elg*') 'True'
Cliquer 243 126 500
Capturer '16-souris'

Ouvrir 'garder.elg' "affiche 1`n"
Touches '^{END}affiche 2' 400
Touches '%{F4}' 1500
Capturer '15-question'
Verifier 'question avant de perdre' $e.HasExited 'False'
Touches '{ESC}' 800
Verifier 'editeur garde' $e.HasExited 'False'
Verifier 'texte garde' (Contenu) "affiche 1`naffiche 2"
Touches '%{F4}' 1500
Verifier 'editeur ferme' $e.HasExited 'True'
if (-not $e.HasExited) { Stop-Process $e }

Ouvrir 'efface.elg' ("affiche 1`n" * 60 + "afiche 2`n")
Start-Sleep 2
Touches '^a{DEL}{F8}%{ENTER}x' 1500
Verifier 'faute sur une ligne effacee' $e.HasExited 'False'
if (-not $e.HasExited) { Verifier 'texte apres la faute effacee' (Contenu) 'x'; Stop-Process $e }

Remove-Item -Recurse -Force $travail -ErrorAction SilentlyContinue
if ($echecs) { Write-Host "$echecs echec(s)"; exit 1 }
Write-Host 'L''editeur repond comme prevu.'
exit 0
