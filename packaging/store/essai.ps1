# Installe le paquet du Store sur un Windows d'essai, avec un certificat jetable,
# et verifie ce qui change par rapport a l'installateur.
param([Parameter(Mandatory)][string]$Paquet, [string]$Rapport)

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
Export-Certificate $c -FilePath $cer | Out-Null
Import-Certificate $cer -CertStoreLocation Cert:\LocalMachine\TrustedPeople | Out-Null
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

Start-Process "shell:AppsFolder\$($p.PackageFamilyName)!Editeur"
Start-Sleep 6
$e = Get-Process easy_editeur -ErrorAction SilentlyContinue | Select-Object -First 1
Verifier 'editeur ouvert' $e.MainWindowTitle 'Easy Language'
$journal = "$env:LOCALAPPDATA\Packages\$($p.PackageFamilyName)\LocalCache\Roaming\EasyLanguage\editeur.log", "$env:APPDATA\EasyLanguage\editeur.log" | Where-Object { Test-Path $_ }
Write-Host "journal : $journal"
Verifier 'aucune recherche de mise a jour' @($journal | ForEach-Object { Get-Content $_ } | Select-String 'Mise .* jour').Count '^0$'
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
