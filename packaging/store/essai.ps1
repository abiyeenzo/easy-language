# Installe le paquet du Store sur un Windows d'essai, avec un certificat jetable,
# et verifie ce qui change par rapport a l'installateur.
param([Parameter(Mandatory)][string]$Paquet, [string]$Rapport, [string]$Captures)

$ErrorActionPreference = 'Stop'
$OutputEncoding = [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
$echecs = 0
function Verifier($nom, $obtenu, $motif) {
    $texte = ($obtenu | Out-String).Trim()
    if ($texte -match $motif) { Write-Host "ok     $nom" }
    else { Write-Host "ECHEC  $nom`n       attendu : $motif`n       obtenu  : $texte"; $script:echecs++ }
}

$copie = Join-Path ([IO.Path]::GetTempPath()) 'essai.msix'
Copy-Item $Paquet $copie -Force
$c = New-SelfSignedCertificate -Type Custom -Subject 'CN=300DA1C0-4205-4EAF-996D-004BA6AD78A5' -KeyUsage DigitalSignature -CertStoreLocation Cert:\CurrentUser\My -TextExtension @('2.5.29.37={text}1.3.6.1.5.5.7.3.3', '2.5.29.19={text}')
$cer = Join-Path ([IO.Path]::GetTempPath()) 'essai.cer'
Export-Certificate -Cert $c -FilePath $cer | Out-Null
Import-Certificate -FilePath $cer -CertStoreLocation Cert:\LocalMachine\TrustedPeople | Out-Null
$signer = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\10.*\x64\signtool.exe" | Sort-Object { [version]$_.Directory.Parent.Name } | Select-Object -Last 1
& $signer.FullName sign /fd SHA256 /sha1 $c.Thumbprint $copie | Select-Object -Last 2
if ($LASTEXITCODE) { throw 'signature impossible' }
Add-AppxPackage $copie
$p = Get-AppxPackage AbiyeEnzo.EasyLanguage
Verifier 'famille du paquet' $p.PackageFamilyName '^AbiyeEnzo\.EasyLanguage_p2cmxg59mx7jm$'

$alias = "$env:LOCALAPPDATA\Microsoft\WindowsApps\easylang.exe"
$travail = Join-Path $env:USERPROFILE "store $([char]0xE9)t$([char]0xE9)"
New-Item -ItemType Directory -Force $travail | Out-Null
$f = Join-Path $travail 'programme.elg'
function Lancer($code) { [IO.File]::WriteAllText($f, $code); & $alias $f 2>&1 }
Verifier 'commande easylang' (& $alias --version) '^Easy Language \d+\.\d+\.\d+'
Verifier 'accents' (Lancer "affiche `"$([char]0xE9)t$([char]0xE9)`"") "^$([char]0xE9)t$([char]0xE9)$"
Verifier 'module standard' (Lancer "importe math`naffiche math.racine(16)") '^4'
$note = (Join-Path $travail 'note.txt').Replace('\', '/')
Lancer "importe os`nos.ecrire_fichier(`"$note`" `"ok`")" | Out-Null
Verifier 'fichier ecrit pour de bon' (Get-Content $note -ErrorAction SilentlyContinue) '^ok$'
[IO.File]::WriteAllText($f, "affiche `"seul`" 6 * 7")
& $alias construire $f | Out-Null
Verifier 'programme construit' (& (Join-Path $travail 'programme.exe') 2>&1) '^seul 42$'

if ($Captures) { try { Set-DisplayResolution -Width 1920 -Height 1080 -Force } catch { Write-Host "resolution : $_" } }
Start-Process "shell:AppsFolder\$($p.PackageFamilyName)!Editeur"
Start-Sleep 6
$e = Get-Process easy_editeur -ErrorAction SilentlyContinue | Select-Object -First 1
Verifier 'editeur ouvert' $e.MainWindowTitle 'Easy Language'
$journal = "$env:LOCALAPPDATA\Packages\$($p.PackageFamilyName)\LocalCache\Roaming\EasyLanguage\editeur.log", "$env:APPDATA\EasyLanguage\editeur.log" | Where-Object { Test-Path $_ }
Write-Host "journal : $journal"
Verifier 'aucune recherche de mise a jour' @($journal | ForEach-Object { Get-Content $_ } | Select-String 'Mise .* jour').Count '^0$'
if ($e -and $Captures) {
    # Images de la fiche du Store
    Add-Type -AssemblyName System.Windows.Forms, System.Drawing
    New-Item -ItemType Directory -Force $Captures | Out-Null
    $clavier = New-Object -ComObject WScript.Shell
    function Capturer($nom) {
        $r = [Windows.Forms.Screen]::PrimaryScreen.Bounds
        $i = [Drawing.Bitmap]::new($r.Width, $r.Height)
        [Drawing.Graphics]::FromImage($i).CopyFromScreen($r.Location, [Drawing.Point]::Empty, $r.Size)
        $i.Save("$Captures\$nom.png")
        Write-Host "capture $nom $($r.Width)x$($r.Height)"
    }
    [IO.File]::WriteAllText($f, "# Des notes et leur moyenne`nsoit notes = {`"Awa`": 15, `"Karim`": 12, `"Lina`": 18}`nsoit total = 0`n`nfonction mention(note):`n    si note >= 16 alors:`n        retourne `"très bien`"`n    sinon si note >= 14 alors:`n        retourne `"bien`"`n    retourne `"passable`"`n`npour chaque nom dans notes alors:`n    affiche f`"{nom} : {notes[nom]}, {mention(notes[nom])}`"`n    total += notes[nom]`n`naffiche `"Moyenne :`" total / longueur(notes)`n")
    Invoke-Item $f
    Start-Sleep 4
    [void]$clavier.AppActivate($e.Id); Start-Sleep 1
    $clavier.SendKeys('% x'); Start-Sleep 2
    $clavier.SendKeys('{F5}'); Start-Sleep 3; Capturer '1-lancer'
    $clavier.SendKeys('{F6}'); Start-Sleep 3
    1..4 | ForEach-Object { $clavier.SendKeys('{F10}'); Start-Sleep 1 }
    Capturer '2-deboguer'
    $clavier.SendKeys('+{F5}'); Start-Sleep 2
    $clavier.SendKeys('^+p'); Start-Sleep 2; Capturer '3-palette'
    $clavier.SendKeys('{ESC}'); Start-Sleep 1
}
if ($e) { [void]$e.CloseMainWindow(); Start-Sleep 2; Verifier 'editeur ferme' $e.HasExited 'True' }

if ($Rapport) {
    $wack = "${env:ProgramFiles(x86)}\Windows Kits\10\App Certification Kit\appcert.exe"
    if (Test-Path $wack) {
        & $wack reset | Out-Null
        & $wack test -appxpackagepath $copie -reportoutputpath $Rapport | Select-Object -Last 5
        if (Test-Path $Rapport) {
            $x = [xml](Get-Content $Rapport)
            Write-Host "certification : $($x.REPORT.OVERALL_RESULT)"
            foreach ($t in $x.SelectNodes('//TEST')) { if ($t.RESULT.InnerText -ne 'PASS') { Write-Host "  $($t.RESULT.InnerText) $($t.NAME) optionnel=$($t.OPTIONAL) : $($t.MESSAGES.MESSAGE.TEXT -join ' | ')" } }
        }
    } else { Write-Host 'kit de certification absent' }
}
Remove-Item -Recurse -Force $travail
if ($echecs) { Write-Host "$echecs echec(s)"; exit 1 }
Write-Host 'Le paquet du Store fonctionne.'
exit 0
