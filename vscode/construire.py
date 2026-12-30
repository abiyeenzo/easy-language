#!/usr/bin/env python3
"""Fabrique modules.json (d'apres bibliotheque/) et easy-language.vsix."""
import json
import re
import sys
import zipfile
from pathlib import Path

ici = Path(__file__).resolve().parent
index = (ici.parent / "c/bibliotheque_index.c").read_text(encoding="utf-8")
modules = {}
for nom, aide in re.findall(r'\{"(\w+)", "([^"]*)"\}', index):
    lignes = (ici.parent / f"bibliotheque/{nom}.elg").read_text(encoding="utf-8").splitlines()
    fonctions = []
    for i, ligne in enumerate(lignes):
        m = re.match(r"fonction (\w+)\((.*)\):", ligne)
        if m:
            note = []
            while i > 0 and lignes[i - 1].startswith("# "):
                i -= 1
                note.insert(0, lignes[i][2:])
            fonctions.append({"nom": m[1], "appel": f"{nom}.{m[1]}({m[2]})", "aide": " ".join(note)})
    modules[nom] = {"aide": aide, "fonctions": fonctions}
(ici / "modules.json").write_text(json.dumps(modules, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")

p = json.loads((ici / "package.json").read_text(encoding="utf-8"))
manifeste = f"""<?xml version="1.0" encoding="utf-8"?>
<PackageManifest Version="2.0.0" xmlns="http://schemas.microsoft.com/developer/vsx-schema/2011">
  <Metadata>
    <Identity Language="fr" Id="{p['name']}" Version="{p['version']}" Publisher="{p['publisher']}"/>
    <DisplayName>{p['displayName']}</DisplayName>
    <Description xml:space="preserve">{p['description']}</Description>
    <Categories>{','.join(p['categories'])}</Categories>
    <Tags>{','.join(p['keywords'])},__ext_elg</Tags>
    <GalleryFlags>Public</GalleryFlags>
    <Properties>
      <Property Id="Microsoft.VisualStudio.Code.Engine" Value="{p['engines']['vscode']}"/>
      <Property Id="Microsoft.VisualStudio.Services.Links.Source" Value="{p['repository']['url']}.git"/>
      <Property Id="Microsoft.VisualStudio.Services.Links.GitHub" Value="{p['repository']['url']}.git"/>
      <Property Id="Microsoft.VisualStudio.Services.Links.Learn" Value="{p['homepage']}"/>
      <Property Id="Microsoft.VisualStudio.Services.Links.Support" Value="{p['bugs']['url']}"/>
      <Property Id="Microsoft.VisualStudio.Services.GitHubFlavoredMarkdown" Value="true"/>
    </Properties>
    <License>extension/LICENSE.txt</License>
    <Icon>extension/icone.png</Icon>
  </Metadata>
  <Installation><InstallationTarget Id="Microsoft.VisualStudio.Code"/></Installation>
  <Dependencies/>
  <Assets>
    <Asset Type="Microsoft.VisualStudio.Code.Manifest" Path="extension/package.json" Addressable="true"/>
    <Asset Type="Microsoft.VisualStudio.Services.Content.Details" Path="extension/README.md" Addressable="true"/>
    <Asset Type="Microsoft.VisualStudio.Services.Content.License" Path="extension/LICENSE.txt" Addressable="true"/>
    <Asset Type="Microsoft.VisualStudio.Services.Icons.Default" Path="extension/icone.png" Addressable="true"/>
  </Assets>
</PackageManifest>
"""
types = """<?xml version="1.0" encoding="utf-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="json" ContentType="application/json"/><Default Extension="js" ContentType="application/javascript"/><Default Extension="png" ContentType="image/png"/><Default Extension="txt" ContentType="text/plain"/><Default Extension="md" ContentType="text/markdown"/><Default Extension="vsixmanifest" ContentType="text/xml"/></Types>
"""
sortie = Path(sys.argv[1]) if len(sys.argv) > 1 else ici / "easy-language.vsix"
with zipfile.ZipFile(sortie, "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("extension.vsixmanifest", manifeste)
    z.writestr("[Content_Types].xml", types)
    for f in ["package.json", "langage.json", "extraits.json", "modules.json", "extension.js", "icone.png", "README.md", "syntaxes/elg.json"]:
        z.write(ici / f, f"extension/{f}")
    z.write(ici.parent / "LICENSE", "extension/LICENSE.txt")
print(sortie)
