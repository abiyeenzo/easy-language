/* La memoire partagee entre la page et le programme (clavier, souris) demande
   deux en-tetes que l'hebergement n'envoie pas : ils sont ajoutes ici. */
oninstall = () => skipWaiting();
onactivate = (e) => e.waitUntil(clients.claim());
onfetch = (e) => {
  if (new URL(e.request.url).origin !== location.origin) return;
  e.respondWith(fetch(e.request).then((r) => {
    if (!r.ok) return r;
    const entetes = new Headers(r.headers);
    entetes.set('Cross-Origin-Opener-Policy', 'same-origin');
    entetes.set('Cross-Origin-Embedder-Policy', 'require-corp');
    return new Response(r.body, { status: r.status, statusText: r.statusText, headers: entetes });
  }));
};
