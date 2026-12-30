const assert = require('assert');
const fs = require('fs');
const vscode = require('vscode');

const fini = (delai) => new Promise((oui, non) => {
  const minuteur = setTimeout(() => { ecoute.dispose(); non(new Error('le programme ne se lance pas')); }, delai);
  const ecoute = vscode.tasks.onDidEndTaskProcess((e) => { if (e.exitCode === undefined) return; clearTimeout(minuteur); ecoute.dispose(); oui(e.exitCode); });
});

async function lancer(commande) {
  const fin = fini(15000);
  fin.catch(() => {});
  await vscode.commands.executeCommand(commande);
  return fin;
}

async function remplacer(texte) {
  const e = vscode.window.activeTextEditor;
  await e.edit((m) => m.replace(new vscode.Range(0, 0, e.document.lineCount, 0), texte));
}

async function noms(texte) {
  await remplacer(texte);
  const d = vscode.window.activeTextEditor.document;
  const l = await vscode.commands.executeCommand('vscode.executeCompletionItemProvider', d.uri, d.positionAt(d.getText().length));
  return l.items.map((i) => (typeof i.label === 'string' ? i.label : i.label.label));
}

const lancements = () => (fs.existsSync(process.env.TRACE) ? fs.readFileSync(process.env.TRACE, 'utf8').split(' debut ').length - 1 : 0);

exports.run = async () => {
  const avant = lancements();
  let echecs = 0;
  const essai = async (nom, f) => {
    try { await f(); console.log('ok     ' + nom); } catch (e) { echecs++; console.log('ECHEC  ' + nom + ' : ' + e.message); }
  };
  const d = await vscode.workspace.openTextDocument(process.env.ELG);
  await vscode.window.showTextDocument(d);
  await essai('extension installee', async () => { const x = vscode.extensions.getExtension('abiye-enzo.easy-language-elg'); assert(x); await x.activate(); });
  await essai('langage reconnu', () => assert.strictEqual(d.languageId, 'easylang'));
  await essai('programme lance', async () => assert.strictEqual(await lancer('easylang.lancer'), 0));
  await essai('dix lancements de suite', async () => {
    const codes = [];
    for (let i = 0; i < 10; i++) codes.push(await lancer('easylang.lancer'));
    assert(codes.every((c) => c === 0), codes.join(' '));
  });
  await essai('aucun lancement en double', async () => {
    await new Promise((r) => setTimeout(r, 1500));
    assert.strictEqual(lancements() - avant, 11);
  });
  await essai('mode protege', async () => assert.strictEqual(await lancer('easylang.proteger'), 0));
  await essai('modules proposes', async () => assert((await noms('importe ')).includes('math')));
  await essai('fonctions du module', async () => assert((await noms('importe math comme m\naffiche m.')).includes('racine')));
  await essai('nom piege sans effet', async () => assert(!(await noms('constructor.')).includes('racine') && !(await noms('__proto__.')).includes('racine')));
  await essai('longue ligne sans blocage', async () => { const t = Date.now(); await noms('a'.repeat(200000)); assert(Date.now() - t < 4000, `${Date.now() - t} ms`); });
  await essai('lignes vides sans blocage', async () => { const t = Date.now(); await noms('\n'.repeat(100000) + 'math.'); assert(Date.now() - t < 6000, `${Date.now() - t} ms`); });
  await essai('faute signalee', async () => { await remplacer('afiche 1\n'); assert.notStrictEqual(await lancer('easylang.lancer'), 0); assert.strictEqual(fs.readFileSync(process.env.ELG, 'utf8'), 'afiche 1\n'); });
  await remplacer('importe math\naffiche math.racine(9)\n');
  await d.save();
  if (echecs) console.log(fs.readFileSync(process.env.TRACE, 'utf8'));
  if (echecs) throw new Error(`${echecs} echec(s)`);
};
