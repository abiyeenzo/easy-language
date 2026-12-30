#!/usr/bin/env python3
"""Fabrique le site dans _site/ : pages, guide, plan du site, llms.txt.

Le guide, les mesures et le numero de version sont lus dans le depot, pour ne
jamais les recopier a la main. Python seul, aucune bibliotheque.
"""
import html
import json
import re
import shutil
import sys
from pathlib import Path

RACINE = Path(__file__).resolve().parent.parent
SITE = RACINE / "site"
SORTIE = RACINE / "_site"
URL = "https://abiyeenzo.github.io/easy-language/"
DEPOT = "https://github.com/abiyeenzo/easy-language"
AUTEUR = "https://abiyeenzo.github.io/"

VERSION = re.search(r'#define VERSION "([\d.]+)"', (RACINE / "c/main.c").read_text()).group(1)
DATE = re.search(rf"## \[{re.escape(VERSION)}\] - (\S+)", (RACINE / "CHANGELOG.md").read_text()).group(1)
MOIS = "janvier février mars avril mai juin juillet août septembre octobre novembre décembre".split()
DATE_FR = f"{int(DATE[8:])} {MOIS[int(DATE[5:7]) - 1]} {DATE[:4]}"

MOTS = ("soit si sinon alors tantque pour de jusqua pas chaque dans fonction retourne affiche demande "
        "importe comme et ou non vrai faux rien arrete continue essaie attrape leve classe soi").split()
JETON = re.compile(r'(?P<com>#(?![0-9A-Fa-f]{6}).*)|(?P<txt>f?"(?:\\.|[^"\\])*")|(?P<mot>\b(?:' + "|".join(MOTS) + r')\b)|(?P<num>\b\d+(?:\.\d+)?\b)')


def colorer(code):
    sortie, fin = [], 0
    for m in JETON.finditer(code):
        sortie.append(html.escape(code[fin:m.start()], quote=False))
        sortie.append(f'<span class="{m.lastgroup}">{html.escape(m.group(), quote=False)}</span>')
        fin = m.end()
    return "".join(sortie) + html.escape(code[fin:], quote=False)


def ancre(titre):
    return re.sub(r"\s+", "-", re.sub(r"[^\w\s-]", "", titre.lower())).strip("-")


def en_ligne(texte):
    codes = []

    def garder(m):
        codes.append(f"<code>{html.escape(m.group(1), quote=False)}</code>")
        return f"\0{len(codes) - 1}\0"

    texte = re.sub(r"`([^`]+)`", garder, texte)
    texte = re.sub(r"<(https?://[^>]+)>", r"[\1](\1)", texte)
    texte = html.escape(texte, quote=False)
    texte = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", texte)
    texte = re.sub(r"\[([^\]]+)\]\(([^)]+)\)", r'<a href="\2">\1</a>', texte)
    return re.sub(r"\0(\d+)\0", lambda m: codes[int(m.group(1))], texte)


def markdown(source):
    """Le sous-ensemble de Markdown utilise par le guide. Rend (html, titres)."""
    lignes, sortie, titres, i = source.split("\n"), [], [], 0
    while i < len(lignes):
        l = lignes[i]
        if l.startswith("```"):
            langue, bloc = l[3:].strip(), []
            i += 1
            while not lignes[i].startswith("```"):
                bloc.append(lignes[i])
                i += 1
            code = "\n".join(bloc)
            terminal = re.search(r"^(git|easylang|\./|cd |easy_)", code, re.M)
            if langue == "resultat":
                sortie.append(f'<pre class="resultat" aria-label="Résultat">{html.escape(code, quote=False)}</pre>')
            elif terminal:
                sortie.append(f"<pre>{html.escape(code, quote=False)}</pre>")
            else:
                sortie.append(f"<pre>{colorer(code)}</pre>")
            i += 1
        elif m := re.match(r"(#+) (.+)", l):
            n, titre = len(m.group(1)), m.group(2)
            if n > 1:
                titres.append((ancre(titre), titre))
                sortie.append(f'<h{n} id="{ancre(titre)}">{en_ligne(titre)}</h{n}>')
            i += 1
        elif l.startswith("|"):
            rangs = []
            while i < len(lignes) and lignes[i].startswith("|"):
                rangs.append([c.strip().replace("\\|", "|") for c in re.split(r"(?<!\\)\|", lignes[i])[1:-1]])
                i += 1
            tete = "".join(f'<th scope="col">{en_ligne(c)}</th>' for c in rangs[0])
            corps = "".join("<tr>" + "".join(f"<td>{en_ligne(c)}</td>" for c in r) + "</tr>" for r in rangs[2:])
            sortie.append(f'<div class="tableau"><table><thead><tr>{tete}</tr></thead><tbody>{corps}</tbody></table></div>')
        elif m := re.match(r"(-|\d+\.) ", l):
            balise = "ul" if m.group(1) == "-" else "ol"
            points = []
            while i < len(lignes) and lignes[i].strip():
                if p := re.match(r"(?:-|\d+\.) (.+)", lignes[i]):
                    points.append(p.group(1))
                else:
                    points[-1] += " " + lignes[i].strip()
                i += 1
            sortie.append(f"<{balise}>" + "".join(f"<li>{en_ligne(p)}</li>" for p in points) + f"</{balise}>")
        elif not l.strip():
            i += 1
        else:
            para = []
            while i < len(lignes) and lignes[i].strip() and not re.match(r"(```|#+ |\||- |\d+\. )", lignes[i]):
                para.append(lignes[i].strip())
                i += 1
            if not para:
                sys.exit(f"guide : ligne {i + 1} incomprise : {l}")
            sortie.append(f"<p>{en_ligne(' '.join(para))}</p>")
    return "\n".join(sortie), titres


def mesures():
    """Tableau « Performance » du README : [(programme, ancien, actuel, python)]."""
    bloc = (RACINE / "README.md").read_text().split("## Performance")[1].split("\n## ")[0]
    rangs = [[c.strip() for c in l.split("|")[1:-1]] for l in bloc.split("\n") if l.startswith("|")][2:]
    return [(r[0], *(float(v.replace(",", ".")) for v in r[1:])) for r in rangs]


ANGLAIS = {"Tri à bulles, 1 800 nombres": "Bubble sort, 1,800 numbers", "`fib(32)` récursif": "Recursive `fib(32)`",
           "`pour`, 5 millions de tours": "`pour` loop, 5 million turns", "`tantque`, 4 millions de tours": "`tantque` loop, 4 million turns",
           "Mandelbrot, 200 x 200": "Mandelbrot, 200 x 200", "Compter des mots, 2 millions": "Counting 2 million words",
           "Un million de `f\"...\"`": "One million `f\"...\"`", "Trier 500 000 nombres": "Sorting 500,000 numbers"}


def barres(langue, combien=None):
    donnees = mesures()[:combien]
    maximum = max(d[3] for d in donnees)
    fr = langue == "fr"
    nombre = (lambda v: f"{v:.2f}".replace(".", ",") + " s") if fr else (lambda v: f"{v:.2f} s")
    rangs = "".join(
        f'<tr><th scope="row">{en_ligne(p if fr else ANGLAIS[p])}</th>'
        f'<td><span class="barre el" style="--l:{el / maximum:.3f}"></span>{nombre(el)}</td>'
        f'<td><span class="barre py" style="--l:{py / maximum:.3f}"></span>{nombre(py)}</td></tr>'
        for p, _, el, py in donnees)
    titres = ("Programme", f"Easy Language {VERSION}", "Python 3.14") if fr else ("Program", f"Easy Language {VERSION}", "Python 3.14")
    return ('<table class="mesures"><thead><tr>' + "".join(f'<th scope="col">{t}</th>' for t in titres)
            + f"</tr></thead><tbody>{rangs}</tbody></table>")


def donnees_structurees(meta, chemin, corps):
    langue = meta.get("langue", "fr")
    personne = {"@type": "Person", "@id": AUTEUR + "#person", "name": "Abiye Enzo", "url": AUTEUR,
                "sameAs": ["https://github.com/abiyeenzo"]}
    graphe = [
        {"@type": "WebSite", "@id": URL + "#site", "url": URL, "name": "Easy Language", "inLanguage": ["fr", "en"],
         "publisher": {"@id": AUTEUR + "#person"}},
        personne,
        {"@type": "WebPage", "@id": URL + chemin, "url": URL + chemin, "name": meta["titre"], "description": meta["description"],
         "inLanguage": langue, "isPartOf": {"@id": URL + "#site"}, "about": {"@id": URL + "#langage"}, "dateModified": DATE},
    ]
    if meta.get("logiciel"):
        graphe += [
            {"@type": "ComputerLanguage", "@id": URL + "#langage", "name": "Easy Language", "alternateName": ["EasyLang", ".elg"],
             "url": URL, "description": "Langage de programmation interprété dont les mots-clés sont en français."},
            {"@type": "SoftwareApplication", "@id": URL + "#logiciel", "name": "Easy Language", "url": URL,
             "description": meta["description"], "applicationCategory": "DeveloperApplication", "operatingSystem": "Windows, Linux, navigateur web",
             "softwareVersion": VERSION, "dateModified": DATE, "isAccessibleForFree": True, "license": "https://opensource.org/license/mit",
             "downloadUrl": DEPOT + "/releases/latest/download/EasyLanguage-installateur.exe",
             "softwareHelp": {"@type": "CreativeWork", "url": URL + "documentation/"}, "image": URL + "assets/partage.jpg",
             "author": {"@id": AUTEUR + "#person"}, "sameAs": [DEPOT, "https://apps.microsoft.com/detail/9PKF92TKK0R7"],
             "offers": {"@type": "Offer", "price": "0", "priceCurrency": "EUR"}},
        ]
    if chemin:
        graphe.append({"@type": "BreadcrumbList", "itemListElement": [
            {"@type": "ListItem", "position": 1, "name": "Easy Language", "item": URL},
            {"@type": "ListItem", "position": 2, "name": meta.get("court", meta["titre"]), "item": URL + chemin}]})
    questions = re.findall(r"<summary>(.+?)</summary>\s*<p>(.+?)</p>\s*</details>", corps, re.S)
    if questions:
        propre = lambda t: html.unescape(re.sub(r"<[^>]+>", "", t)).strip()
        graphe.append({"@type": "FAQPage", "@id": URL + chemin + "#faq", "inLanguage": langue, "mainEntity": [
            {"@type": "Question", "name": propre(q), "acceptedAnswer": {"@type": "Answer", "text": propre(r)}} for q, r in questions]})
    return json.dumps({"@context": "https://schema.org", "@graph": graphe}, ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/")


TEXTES = {
    "fr": dict(passer="Aller au contenu", essayer="Essayer", doc="Documentation", python="Face à Python", journal="Versions",
               telecharger="Télécharger", autre="English", lien_autre="en/", accueil="", licence="Licence et confidentialité",
               pied="Créé par", mention="Logiciel libre, licence MIT."),
    "en": dict(passer="Skip to content", essayer="Try it", doc="Documentation (French)", python="Against Python (French)", journal="Releases (French)",
               telecharger="Download", autre="Français", lien_autre="", accueil="en/", licence="Licence and privacy (French)",
               pied="Created by", mention="Free software, MIT licence."),
}


def page(chemin, meta, corps):
    langue = meta.get("langue", "fr")
    t = TEXTES[langue]
    base = "/easy-language/" if meta.get("absolu") else ("../" if chemin else "./")
    variables = {"base": base, "version": VERSION, "date": DATE_FR, "depot": DEPOT, "auteur": AUTEUR,
                 "telechargements": DEPOT + "/releases/latest/download/"}
    corps = re.sub(r"<elg>\n?(.*?)\n?</elg>", lambda m: f"<pre>{colorer(m.group(1))}</pre>", corps, flags=re.S)
    corps = corps.replace("{{barres}}", barres(langue)).replace("{{barres_court}}", barres(langue, 4))
    corps = corps.replace("« ", "«\u00a0").replace(" »", "\u00a0»")
    for cle, valeur in variables.items():
        corps = corps.replace("{{" + cle + "}}", valeur)
    if reste := re.search(r"\{\{\w+\}\}", corps):
        sys.exit(f"{chemin} : variable inconnue {reste.group()}")
    e = lambda v: html.escape(v, quote=True)
    langues = "".join(f'\n<link rel="alternate" hreflang="{l}" href="{URL}{c}">' for l, c in (("fr", ""), ("en", "en/"), ("x-default", ""))) if chemin in ("", "en/") else ""
    robots = '<meta name="robots" content="noindex">' if meta.get("absolu") else \
        f'<meta name="robots" content="index, follow, max-image-preview:large, max-snippet:-1">\n<link rel="canonical" href="{URL}{chemin}">'
    lien = lambda c, nom: f'<a href="{base}{c}"' + (' aria-current="page"' if c == chemin and c else "") + f">{nom}</a>"
    scripts = "".join(f'\n<script src="{base}assets/{s}" defer></script>' for s in meta.get("scripts", "").split())
    return f"""<!DOCTYPE html>
<html lang="{langue}">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{e(meta["titre"])}</title>
<meta name="description" content="{e(meta["description"])}">
{robots}{langues}
<meta name="author" content="Abiye Enzo">
<meta name="theme-color" content="#140923">
<meta property="og:type" content="website">
<meta property="og:site_name" content="Easy Language">
<meta property="og:locale" content="{"fr_FR" if langue == "fr" else "en_US"}">
<meta property="og:title" content="{e(meta["titre"])}">
<meta property="og:description" content="{e(meta["description"])}">
<meta property="og:url" content="{URL}{chemin}">
<meta property="og:image" content="{URL}assets/partage.jpg">
<meta property="og:image:width" content="1200">
<meta property="og:image:height" content="630">
<meta name="twitter:card" content="summary_large_image">
<link rel="icon" type="image/png" href="{base}assets/logo.png">
<link rel="apple-touch-icon" href="{base}assets/logo.png">
<link rel="preload" href="{base}assets/polices/instrument-sans.woff2" as="font" type="font/woff2" crossorigin>
<link rel="stylesheet" href="{base}assets/style.css">
<script type="application/ld+json">{donnees_structurees(meta, chemin, corps)}</script>{scripts}
</head>
<body class="{meta.get("classe", "page")}">
<a class="passer" href="#contenu">{t["passer"]}</a>
<header class="tete">
<a class="marque" href="{base}{t["accueil"]}"><img src="{base}assets/logo.png" alt="" width="32" height="32">Easy Language</a>
<nav aria-label="Navigation">
{lien("essayer/", t["essayer"])}
{lien("documentation/", t["doc"])}
{lien("python/", t["python"])}
{lien("versions/", t["journal"])}
<a href="{DEPOT}">GitHub</a>
<a class="fort" href="{base}{t["accueil"]}#telecharger">{t["telecharger"]}</a>
</nav>
</header>
<main id="contenu">
{corps}
</main>
<footer class="pied">
<p>{t["pied"]} <a href="{AUTEUR}">Abiye Enzo</a>, AE Corporation. {t["mention"]}</p>
<p><a href="{base}licence/">{t["licence"]}</a> <a href="{DEPOT}/issues">{"Signaler un problème" if langue == "fr" else "Report a problem"}</a> <a href="{base}{t["lien_autre"]}" hreflang="{"en" if langue == "fr" else "fr"}">{t["autre"]}</a></p>
</footer>
</body>
</html>
"""


def lire(fichier):
    tete, corps = fichier.read_text().split("\n---\n", 1)
    return dict(l.split(": ", 1) for l in tete.strip().split("\n")), corps


def main():
    shutil.rmtree(SORTIE, ignore_errors=True)
    SORTIE.mkdir()
    for dossier in ("assets", "essayer"):
        shutil.copytree(SITE / dossier, SORTIE / dossier)
    for jeu in ("briques", "galaxie"):
        shutil.copy(RACINE / "exemples/jeux" / f"{jeu}.elg", SORTIE / "essayer")
    guide = (RACINE / "GUIDE_UTILISATEUR.md").read_text()
    chemins = ["essayer/"]
    for fichier in sorted((SITE / "pages").glob("*.html")):
        meta, corps = lire(fichier)
        chemin = "" if fichier.stem == "accueil" else fichier.stem + "/"
        if fichier.stem == "documentation":
            contenu, titres = markdown(re.sub(r"\n1\. \[Installer\].*?\n\n", "\n", guide, flags=re.S))
            corps = corps.replace("{{guide}}", contenu).replace(
                "{{sommaire}}", "".join(f'<li><a href="#{a}">{en_ligne(re.sub(r"^[0-9]+[.] ", "", t))}</a></li>' for a, t in titres))
        if fichier.stem == "404":
            (SORTIE / "404.html").write_text(page("404.html", meta | {"absolu": "oui"}, corps))
            continue
        (SORTIE / chemin).mkdir(exist_ok=True)
        (SORTIE / chemin / "index.html").write_text(page(chemin, meta, corps))
        chemins.append(chemin)
    chemins.sort()
    (SORTIE / "sitemap.xml").write_text(
        '<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n'
        + "".join(f"<url><loc>{URL}{c}</loc><lastmod>{DATE}</lastmod></url>\n" for c in chemins) + "</urlset>\n")
    resume = (SITE / "llms.txt").read_text()
    tableau = "\n".join(f"- {p.replace('`', '')} : {el:.2f} s contre {py:.2f} s pour Python 3.14" for p, _, el, py in mesures())
    for cle, valeur in (("version", VERSION), ("date", DATE), ("url", URL), ("depot", DEPOT), ("mesures", tableau)):
        resume = resume.replace("{{" + cle + "}}", valeur)
    (SORTIE / "llms.txt").write_text(resume)
    (SORTIE / "llms-full.txt").write_text(resume + "\n---\n\n" + guide)
    print(f"{len(chemins)} pages, version {VERSION}")


main()
