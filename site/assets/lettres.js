/* Pluie de lettres en 3D. Chaque particule est un vrai caractere : elle tombe,
   rejoint la phrase de la scene affichee, puis repart quand on defile. */
(() => {
  const toile = document.getElementById('lettres');
  const scenes = [...document.querySelectorAll('.scene')];
  const bouton = document.getElementById('pause');
  if (!toile || !scenes.length || innerHeight < 560 || matchMedia('(prefers-reduced-motion: reduce)').matches) return;
  const gl = toile.getContext('webgl2', { alpha: false, antialias: false, powerPreference: 'low-power' });
  if (!gl) return;

  const GLYPHES = 'abcdefghijklmnopqrstuvwxyzéèêëàâçùûôîïœÉÀÇ0123456789+=()[]:"<>*';
  const LONGUEUR = 22, PART = 0.82;
  const petit = Math.min(innerWidth, innerHeight) < 600;
  const N = LONGUEUR * (petit ? 300 : 620);

  const VS = `#version 300 es
  layout(location=0) in vec2 coin;
  layout(location=1) in vec4 pluie;   // x, z, vitesse, phase
  layout(location=2) in vec4 graine;  // rang dans la colonne, glyphe, hasard, delai
  layout(location=3) in vec4 cible;   // x, y, z, visible dans la phrase
  uniform float temps, forme, ratio, taille;
  uniform vec2 regard;
  out vec2 uv; out vec4 teinte;
  const float DISTANCE = 2.6, RANGS = ${LONGUEUR}.;
  void main() {
    float h = graine.z;
    float k = clamp(forme * 1.7 - graine.w * .7, 0., 1.);
    k = k * k * (3. - 2. * k) * cible.w;
    float tete = 2.6 - mod(temps * pluie.z + pluie.w, 7.2);
    vec3 a = vec3(pluie.x * ratio, tete + graine.x * .105, pluie.y);
    vec3 p = mix(a, cible.xyz, k);
    p += sin(k * 3.14159) * vec3(sin(h * 40.) * .5, cos(h * 31.) * .35, .9 * sin(h * 23.));
    float c = cos(regard.x), s = sin(regard.x), e = cos(regard.y), f = sin(regard.y);
    p = vec3(c * p.x + s * p.z, p.y, c * p.z - s * p.x);
    p = vec3(p.x, e * p.y - f * p.z, f * p.y + e * p.z);
    float w = DISTANCE - p.z;
    vec2 q = p.xy + coin * mix(.095, taille, k);
    gl_Position = vec4(q.x / ratio * DISTANCE, q.y * DISTANCE, 0., w);
    float change = floor(temps * (.4 + h) + h * 60.) * step(k, .98);
    float g = mod(graine.y + change * 7., 64.);
    uv = (vec2(mod(g, 8.), floor(g / 8.)) + vec2(coin.x + .5, .5 - coin.y)) / 8.;
    float rang = graine.x / RANGS;
    vec3 violet = vec3(.49, .30, .72), corail = vec3(.95, .64, .53), clair = vec3(.96, .92, 1.);
    vec3 cp = graine.x < .5 ? corail : mix(vec3(.72, .55, .92), violet, rang);
    float ap = (1. - rang) * smoothstep(9., 2.5, w) * smoothstep(.35, .9, w) * mix(.95, .3, forme);
    float face = smoothstep(-.12, .0, cible.z);
    vec3 cf = mix(vec3(.55, .30, .62), mix(clair, corail, step(.93, h)), face);
    teinte = vec4(mix(cp, cf, k), mix(ap, mix(.55, 1., face), k));
  }`;
  const FS = `#version 300 es
  precision mediump float;
  uniform sampler2D atlas; in vec2 uv; in vec4 teinte; out vec4 o;
  void main() { float a = texture(atlas, uv).r * teinte.a; if (a < .02) discard; o = vec4(teinte.rgb * a, a); }`;

  const programme = gl.createProgram();
  for (const [type, source] of [[gl.VERTEX_SHADER, VS], [gl.FRAGMENT_SHADER, FS]]) {
    const s = gl.createShader(type);
    gl.shaderSource(s, source);
    gl.compileShader(s);
    if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) { console.error(gl.getShaderInfoLog(s)); return; }
    gl.attachShader(programme, s);
  }
  gl.linkProgram(programme);
  if (!gl.getProgramParameter(programme, gl.LINK_STATUS)) return;
  gl.useProgram(programme);
  const U = Object.fromEntries(['temps', 'forme', 'ratio', 'taille', 'regard'].map((n) => [n, gl.getUniformLocation(programme, n)]));

  const attribut = (indice, champs, donnees, partage) => {
    const b = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, b);
    gl.bufferData(gl.ARRAY_BUFFER, donnees, indice === 3 ? gl.DYNAMIC_DRAW : gl.STATIC_DRAW);
    gl.enableVertexAttribArray(indice);
    gl.vertexAttribPointer(indice, champs, gl.FLOAT, false, 0, 0);
    gl.vertexAttribDivisor(indice, partage);
    return b;
  };
  attribut(0, 2, new Float32Array([-.5, -.5, .5, -.5, -.5, .5, .5, .5]), 0);
  const pluie = new Float32Array(N * 4), graine = new Float32Array(N * 4), cible = new Float32Array(N * 4);
  let colonne;
  for (let i = 0; i < N; i++) {
    const rang = i % LONGUEUR;
    if (!rang) {
      const z = 1.3 - 5 * Math.random();
      colonne = [(Math.random() * 2 - 1) * (1.1 - z / 2.6), z, .35 + Math.random() * .6, Math.random() * 7.2];
    }
    pluie.set(colonne, i * 4);
    graine.set([rang, Math.floor(Math.random() * 64), Math.random(), Math.random()], i * 4);
  }
  attribut(1, 4, pluie, 1);
  attribut(2, 4, graine, 1);
  const tamponCible = attribut(3, 4, cible, 1);

  gl.enable(gl.BLEND);
  gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
  gl.clearColor(.078, .035, .137, 1);

  function dessinerAtlas() {
    const c = document.createElement('canvas'), x = c.getContext('2d');
    c.width = c.height = 512;
    x.font = '700 50px "Fira Code", monospace';
    x.fillStyle = '#fff';
    x.textAlign = 'center';
    [...GLYPHES].forEach((g, i) => x.fillText(g, (i % 8) * 64 + 32, Math.floor(i / 8) * 64 + 47));
    gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, c);
    gl.generateMipmap(gl.TEXTURE_2D);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
  }

  let ratio = 1, corps = .03;
  const encre = document.createElement('canvas').getContext('2d', { willReadFrequently: true });

  /* Coupe la phrase en lignes de facon a l'ecrire le plus gros possible. */
  function composer(phrase, large, haut) {
    const mots = phrase.split(' ');
    let meilleur = null;
    encre.font = '700 100px "Instrument Sans", sans-serif';
    for (let n = 1; n <= Math.min(5, mots.length); n++) {
      const max = phrase.length / n, lignes = [''];
      for (const m of mots) {
        const l = lignes[lignes.length - 1];
        if (l && lignes.length < n && l.length + m.length / 2 > max) lignes.push(m);
        else lignes[lignes.length - 1] = l ? l + ' ' + m : m;
      }
      const px = Math.min(100 * large / Math.max(...lignes.map((l) => encre.measureText(l).width)), haut / (lignes.length * 1.02));
      if (!meilleur || px > meilleur.px * 1.04) meilleur = { px, lignes };
    }
    return meilleur;
  }

  function viser(indice) {
    const L = 1000, H = Math.round(L / ratio), couche = ratio > 1.2;
    encre.canvas.width = L;
    encre.canvas.height = H;
    const { px, lignes } = composer(scenes[indice].dataset.phrase, L * .86, H * (couche ? .42 : .3));
    encre.font = `700 ${px}px "Instrument Sans", sans-serif`;
    encre.fillStyle = '#fff';
    encre.textBaseline = 'middle';
    const milieu = H * (couche ? .33 : .29);
    lignes.forEach((l, i) => encre.fillText(l, L * .07, milieu + (i - (lignes.length - 1) / 2) * px * 1.02));
    const d = encre.getImageData(0, 0, L, H).data, points = [];
    for (let i = 3, n = 0; i < d.length; i += 4, n++) if (d[i] > 140) points.push(n);
    const profondeur = Math.min(.32, px / H);
    corps = Math.max(.02, Math.min(.05, 5 * Math.sqrt(points.length / (N * PART * .72)) / H));
    for (let i = 0; i < N; i++) {
      if (graine[i * 4 + 2] > PART || !points.length) { cible[i * 4 + 3] = 0; continue; }
      const p = points[Math.floor(Math.random() * points.length)];
      const x = p % L + Math.random(), y = Math.floor(p / L) + Math.random();
      cible.set([(x / L * 2 - 1) * ratio, 1 - y / H * 2, Math.random() < .72 ? 0 : -Math.random() * profondeur, 1], i * 4);
    }
    gl.bindBuffer(gl.ARRAY_BUFFER, tamponCible);
    gl.bufferSubData(gl.ARRAY_BUFFER, 0, cible);
  }

  let courant = -1, forme = 0, temps = 0, avant = 0, pause = false, demande = 0;
  const souris = [0, 0], regard = [0, 0];

  function ajuster() {
    const l = toile.clientWidth, h = toile.clientHeight, dpr = Math.min(devicePixelRatio || 1, petit ? 2 : 1.75);
    if (toile.width === Math.round(l * dpr) && toile.height === Math.round(h * dpr)) return;
    toile.width = Math.round(l * dpr);
    toile.height = Math.round(h * dpr);
    gl.viewport(0, 0, toile.width, toile.height);
    ratio = l / h;
    if (courant >= 0) viser(courant);
  }

  /* Scene a l'ecran, et si sa phrase doit etre formee. */
  function situer() {
    for (let i = 0; i < scenes.length; i++) {
      const r = scenes[i].getBoundingClientRect();
      if (r.bottom > innerHeight * .5) return { i, formee: r.top < innerHeight * .45 && r.bottom > innerHeight * .88 };
    }
    return null;
  }

  function image(t) {
    demande = 0;
    const dt = Math.min(.05, (t - avant) / 1000 || 0);
    avant = t;
    const ou = situer();
    bouton.hidden = !ou;
    if (!ou) return;
    ajuster();
    if (!pause) temps += dt;
    const veut = ou.i === courant && ou.formee ? 1 : 0;
    forme += Math.sign(veut - forme) * Math.min(Math.abs(veut - forme), dt * (veut ? .75 : 1.5));
    if (ou.i !== courant && forme === 0) { courant = ou.i; viser(courant); }
    scenes.forEach((s, i) => s.style.setProperty('--vu', i === courant ? Math.min(1, forme * 1.8).toFixed(3) : 0));
    const derive = pause ? 0 : Math.sin(temps * .5) * .16;
    regard[0] += (souris[0] * .4 + derive - regard[0]) * .06;
    regard[1] += (souris[1] * .16 - regard[1]) * .06;
    gl.clear(gl.COLOR_BUFFER_BIT);
    gl.uniform1f(U.temps, temps);
    gl.uniform1f(U.forme, forme);
    gl.uniform1f(U.ratio, ratio);
    gl.uniform1f(U.taille, corps);
    gl.uniform2fv(U.regard, regard);
    gl.drawArraysInstanced(gl.TRIANGLE_STRIP, 0, 4, N);
    if (!pause || forme !== veut || ou.i !== courant) relancer();
  }
  function relancer() {
    if (!demande && !document.hidden) demande = requestAnimationFrame(image);
  }

  addEventListener('pointermove', (e) => {
    if (e.pointerType !== 'mouse') return;
    souris[0] = e.clientX / innerWidth * 2 - 1;
    souris[1] = e.clientY / innerHeight * 2 - 1;
  }, { passive: true });

  bouton.addEventListener('click', () => {
    pause = !pause;
    bouton.textContent = pause ? bouton.dataset.reprendre : bouton.dataset.pause;
    relancer();
  });

  Promise.all(['700 50px "Fira Code"', '700 100px "Instrument Sans"'].map((f) => document.fonts.load(f, 'éa'))).catch(() => {}).then(() => {
    dessinerAtlas();
    document.documentElement.classList.add('anime');
    toile.addEventListener('webglcontextlost', () => document.documentElement.classList.remove('anime'));
    for (const n of ['scroll', 'resize']) addEventListener(n, relancer, { passive: true });
    document.addEventListener('visibilitychange', relancer);
    relancer();
  });
})();
