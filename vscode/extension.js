const vscode = require('vscode');
const fs = require('fs');
const path = require('path');
const modules = require('./modules.json');

const NATIVES = {
  longueur: 'longueur(liste)', ajoute: 'ajoute(liste, valeur)', retire: 'retire(liste, position)', trier: 'trier(liste)',
  contient: 'contient(liste, valeur)', cles: 'cles(dictionnaire)', type: 'type(valeur)', texte: 'texte(valeur)',
  entier: 'entier(valeur)', reel: 'reel(valeur)', arguments: 'arguments()',
};

/* Chemin complet, jamais un simple nom : sous Windows un nom seul pourrait
   designer un easylang.exe pose dans le dossier ouvert. */
function trouver(config, env, plateforme, existe) {
  if (config) return path.isAbsolute(config) && existe(config) ? config : null;
  const windows = plateforme === 'win32';
  const dossiers = (env.PATH || env.Path || '').split(windows ? ';' : ':').filter((d) => path.isAbsolute(d));
  if (windows && env.LOCALAPPDATA) dossiers.unshift(path.join(env.LOCALAPPDATA, 'Programs', 'Easy Language'));
  for (const d of dossiers) {
    const f = path.join(d, windows ? 'easylang.exe' : 'easylang');
    if (existe(f)) return f;
  }
  return null;
}

/* Sans dossier ouvert, VS Code perd la premiere tache : son terminal n'est pas
   encore pret et aucun processus n'est cree. Dans ce seul cas, on relance. */
async function executer(tache) {
  let perdue = false;
  const debut = vscode.tasks.onDidStartTaskProcess((e) => {
    if (e.execution.task.source === tache.source) perdue = !e.processId;
  });
  const fin = vscode.tasks.onDidEndTask((e) => {
    if (e.execution.task.source !== tache.source) return;
    debut.dispose();
    fin.dispose();
    if (perdue) vscode.tasks.executeTask(tache);
  });
  try {
    await vscode.tasks.executeTask(tache);
  } catch (e) {
    debut.dispose();
    fin.dispose();
    throw e;
  }
}

async function lancer(options) {
  const document = vscode.window.activeTextEditor?.document;
  if (document?.languageId !== 'easylang') return;
  if (document.isUntitled) {
    vscode.window.showInformationMessage('Enregistrez d\'abord le programme (Ctrl+S), avec un nom qui finit par .elg.');
    return;
  }
  if (document.uri.scheme !== 'file' || !(await document.save())) return;
  const programme = trouver(vscode.workspace.getConfiguration('easylang').get('chemin'), process.env, process.platform, fs.existsSync);
  if (!programme) {
    const choix = await vscode.window.showErrorMessage('Easy Language n\'est pas installé, ou son chemin est mal réglé.', 'Télécharger');
    if (choix) vscode.env.openExternal(vscode.Uri.parse('https://abiyeenzo.github.io/easy-language/'));
    return;
  }
  const fichier = document.uri.fsPath;
  const tache = new vscode.Task(
    { type: 'process' }, vscode.TaskScope.Workspace, path.basename(fichier), 'Easy Language',
    new vscode.ProcessExecution(programme, [...options, fichier], { cwd: path.dirname(fichier) }));
  tache.presentationOptions = { focus: true, clear: true, panel: vscode.TaskPanelKind.Shared };
  await executer(tache);
}

function suggestions(document, position) {
  const avant = document.lineAt(position).text.slice(0, position.character);
  const nouvelle = (nom, genre, detail, aide) => {
    const s = new vscode.CompletionItem(nom, genre);
    s.detail = detail;
    if (aide) s.documentation = aide;
    return s;
  };
  if (/^\s*importe\s+\w*$/.test(avant)) {
    return Object.keys(modules).map((m) => nouvelle(m, vscode.CompletionItemKind.Module, 'module', modules[m].aide));
  }
  const membre = /([\p{L}_][\p{L}\p{N}_]*)\.[\p{L}\p{N}_]*$/u.exec(avant.slice(-200)); /* borne : sinon tres lent sur une ligne geante */
  if (membre) {
    const alias = new RegExp(`^[ \\t]*importe[ \\t]+(\\w+)[ \\t]+comme[ \\t]+${membre[1]}[ \\t]*\\r?$`, 'm').exec(document.getText());
    const nom = alias ? alias[1] : membre[1];
    if (!Object.hasOwn(modules, nom)) return [];
    return modules[nom].fonctions.map((f) => nouvelle(f.nom, vscode.CompletionItemKind.Function, f.appel, f.aide));
  }
  return Object.entries(NATIVES).map(([nom, appel]) => nouvelle(nom, vscode.CompletionItemKind.Function, appel));
}

function activate(contexte) {
  contexte.subscriptions.push(
    vscode.commands.registerCommand('easylang.lancer', () => lancer([])),
    vscode.commands.registerCommand('easylang.proteger', () => lancer(['--protege'])),
    vscode.languages.registerCompletionItemProvider('easylang', { provideCompletionItems: suggestions }, '.'));
}

module.exports = { activate, trouver, suggestions };
