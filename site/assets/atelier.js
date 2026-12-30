/* Petit atelier de la page d'accueil : le vrai interpreteur, charge au premier lancement. */
(() => {
  const $ = (id) => document.getElementById(id);
  const lancer = $('lancer'), sortie = $('sortie');
  if (!lancer) return;
  let travailleur, minuterie;
  const finir = () => { clearTimeout(minuterie); travailleur?.terminate(); travailleur = null; lancer.disabled = false; };
  lancer.addEventListener('click', () => {
    finir();
    lancer.disabled = true;
    sortie.textContent = '';
    travailleur = new Worker(lancer.dataset.moteur);
    minuterie = setTimeout(() => { sortie.textContent += '\n' + lancer.dataset.long; finir(); }, 15000);
    travailleur.onerror = () => { sortie.textContent = lancer.dataset.echec; finir(); };
    travailleur.onmessage = ({ data }) => {
      if (data.texte && sortie.textContent.length < 100000) sortie.textContent += data.texte;
      if (data.fin) finir();
    };
    travailleur.postMessage({ programme: $('programme').value, reponses: '' });
  });
  $('programme').addEventListener('keydown', (e) => {
    if (e.ctrlKey && e.key === 'Enter') { e.preventDefault(); lancer.click(); }
  });
})();
