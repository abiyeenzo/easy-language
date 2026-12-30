/* Installe le .vsix dans un vrai VS Code et essaie l'extension.
   node lancer.js extension.vsix, avec easylang dans le PATH. */
const { spawnSync } = require('child_process');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { downloadAndUnzipVSCode, resolveCliArgsFromVSCodeExecutablePath, runTests } = require('@vscode/test-electron');

(async () => {
  const vsix = path.resolve(process.argv[2]);
  const reel = spawnSync('which', ['easylang'], { encoding: 'utf8' }).stdout.trim();
  if (!reel) throw new Error('easylang introuvable');
  for (const version of ['1.75.0', 'stable']) {
    const vscode = await downloadAndUnzipVSCode(version);
    const travail = fs.mkdtempSync(path.join(os.tmpdir(), 'elg-'));
    const dossier = path.join(travail, 'programmes é');
    fs.mkdirSync(dossier);
    fs.writeFileSync(path.join(dossier, 'essai.elg'), 'importe math\naffiche math.racine(9)\n');
    /* Relais qui note chaque lancement et ce qui l'a termine. */
    const trace = path.join(travail, 'trace.txt');
    const relais = path.join(travail, 'bin', 'easylang');
    fs.mkdirSync(path.dirname(relais));
    fs.writeFileSync(relais, `#!/bin/bash
note() { echo "$(date +%T.%N) $$ $*" >> '${trace}'; }
for s in HUP TERM INT; do trap "note signal $s; exit 129" $s; done
note debut "$@"
'${reel}' "$@"; code=$?
note fin $code
exit $code
`, { mode: 0o755 });
    const profil = [`--extensions-dir=${travail}/ext`, `--user-data-dir=${travail}/u`];
    const [cli, ...args] = resolveCliArgsFromVSCodeExecutablePath(vscode).filter((a) => !/^--(extensions-dir|user-data-dir)/.test(a));
    const r = spawnSync(cli, [...args, ...profil, '--install-extension', vsix], { encoding: 'utf8' });
    if (r.status) throw new Error(r.stdout + r.stderr);
    for (const ouvrir of version === 'stable' ? [dossier, '', '', ''] : [dossier, '']) {
      console.log(`--- VS Code ${version}, ${ouvrir ? 'dossier ouvert' : 'fichier seul'}`);
      await runTests({
        vscodeExecutablePath: vscode,
        extensionDevelopmentPath: path.join(__dirname, 'temoin'),
        extensionTestsPath: path.join(__dirname, 'essais.js'),
        extensionTestsEnv: { TRACE: trace, PATH: `${path.dirname(relais)}:${process.env.PATH}`, ELG: path.join(dossier, 'essai.elg') },
        launchArgs: [...(ouvrir ? [ouvrir] : []), ...profil, '--disable-workspace-trust', '--no-sandbox'],
      });
    }
  }
})().catch((e) => { console.error(e); process.exit(1); });
