/* Installe le .vsix dans un vrai VS Code et essaie l'extension.
   node lancer.js extension.vsix, avec easylang dans le PATH. */
const { spawnSync } = require('child_process');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { downloadAndUnzipVSCode, resolveCliArgsFromVSCodeExecutablePath, runTests } = require('@vscode/test-electron');

(async () => {
  const vsix = path.resolve(process.argv[2]);
  for (const version of ['1.75.0', 'stable']) {
    const vscode = await downloadAndUnzipVSCode(version);
    const travail = fs.mkdtempSync(path.join(os.tmpdir(), 'elg-'));
    const dossier = path.join(travail, 'programmes é');
    fs.mkdirSync(dossier);
    fs.writeFileSync(path.join(dossier, 'essai.elg'), 'importe math\naffiche math.racine(9)\n');
    const profil = [`--extensions-dir=${travail}/ext`, `--user-data-dir=${travail}/u`];
    const [cli, ...args] = resolveCliArgsFromVSCodeExecutablePath(vscode).filter((a) => !/^--(extensions-dir|user-data-dir)/.test(a));
    const r = spawnSync(cli, [...args, ...profil, '--install-extension', vsix], { encoding: 'utf8' });
    if (r.status) throw new Error(r.stdout + r.stderr);
    for (const ouvrir of [dossier, '']) {
      console.log(`--- VS Code ${version}, ${ouvrir ? 'dossier ouvert' : 'fichier seul'}`);
      await runTests({
        vscodeExecutablePath: vscode,
        extensionDevelopmentPath: path.join(__dirname, 'temoin'),
        extensionTestsPath: path.join(__dirname, 'essais.js'),
        extensionTestsEnv: { ELG: path.join(dossier, 'essai.elg') },
        launchArgs: [...(ouvrir ? [ouvrir] : []), ...profil, '--disable-workspace-trust', '--no-sandbox'],
      });
    }
  }
})().catch((e) => { console.error(e); process.exit(1); });
