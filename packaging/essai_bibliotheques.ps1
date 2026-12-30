# Une bibliotheque posee a cote de l'editeur ne doit jamais etre chargee.
# De faux fichiers portent le nom de celles de Windows : un programme qui les
# prend ne demarre pas, ou garde le fichier ouvert.
param([Parameter(Mandatory)][string]$Dossier)
$ErrorActionPreference = 'Stop'
$copie = Join-Path ([IO.Path]::GetTempPath()) ("elg_" + [guid]::NewGuid().ToString('N'))
Copy-Item $Dossier $copie -Recurse
Remove-Item (Join-Path $copie 'unins000.*') -ErrorAction SilentlyContinue
foreach ($nom in 'winhttp', 'dwmapi', 'uxtheme', 'winmm') {
    Set-Content (Join-Path $copie "$nom.dll") 'faux'
}
$p = Start-Process (Join-Path $copie 'easy_editeur.exe') -PassThru
try {
    $fin = (Get-Date).AddSeconds(20)
    do { Start-Sleep -Milliseconds 300; $p.Refresh() } until ($p.HasExited -or $p.MainWindowHandle -ne 0 -or (Get-Date) -gt $fin)
    if ($p.HasExited) { throw "l'editeur ne demarre pas (code $($p.ExitCode))" }
    Start-Sleep 3 # la recherche de mise a jour charge winhttp apres l'ouverture
    $p.Refresh()
    $modules = $p.Modules | ForEach-Object FileName
    foreach ($nom in 'winhttp', 'dwmapi') {
        $lu = $modules | Where-Object { (Split-Path $_ -Leaf) -eq "$nom.dll" }
        if (-not $lu) { throw "$nom.dll n'est pas chargee : l'editeur n'a pas vraiment demarre" }
        if ($lu -notlike "$env:SystemRoot\*") { throw "$nom.dll prise au mauvais endroit : $lu" }
    }
    Write-Host 'Bibliotheques posees a cote : ignorees.'
} finally {
    if (-not $p.HasExited) { $p.Kill(); $p.WaitForExit() }
    Remove-Item $copie -Recurse -Force -ErrorAction SilentlyContinue
}
