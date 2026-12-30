/* Un travailleur par execution : une boucle sans fin ne fige pas la page,
   il suffit de l'arreter. */
importScripts('easylang.js');

onmessage = async ({ data }) => {
  const saisie = new TextEncoder().encode(data.reponses ? data.reponses.replace(/\n?$/, '\n') : '');
  globalThis.ENTREES = data.entrees;
  let lu = 0, tampon = '', dernier = 0;
  const vider = () => {
    if (tampon) postMessage({ texte: tampon });
    tampon = '';
    dernier = performance.now();
  };
  const ecrire = (ligne) => {
    tampon += ligne + '\n';
    if (tampon.length > 8000 || performance.now() - dernier > 50) vider();
  };
  try {
    const module = await EasyLang({
      noInitialRun: true,
      stdin: () => (lu < saisie.length ? saisie[lu++] : null),
      print: ecrire,
      printErr: ecrire,
    });
    module.FS.writeFile('/programme.elg', data.programme);
    module.callMain(['/programme.elg']);
  } catch (e) {
    if (e?.name !== 'ExitStatus') ecrire('Le programme a ete interrompu : ' + (e?.message ?? e));
  }
  vider();
  postMessage({ fin: true });
};
