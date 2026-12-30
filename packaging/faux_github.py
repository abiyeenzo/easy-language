"""Faux GitHub en HTTPS, pour verifier que l'editeur refuse une mise a jour truquee."""
import hashlib, http.server, json, ssl, sys, threading

certificat, cle, dossier = sys.argv[1:4]
NOM = "EasyLanguage-installateur.exe"
VRAI = b"MZ faux installateur" * 1000


def cas():
    return open(dossier + "/cas.txt").read().strip()


class Site(http.server.BaseHTTPRequestHandler):
    def envoyer(self, corps, code=200, annonce=None, **entetes):
        self.send_response(code)
        for nom, valeur in entetes.items():
            self.send_header(nom, valeur)
        self.send_header("Content-Length", str(annonce or len(corps)))
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(corps)

    def do_GET(self):
        c, h = cas(), hashlib.sha256(VRAI).hexdigest()
        with open(dossier + "/visites.txt", "a") as f:
            f.write(f"{c} {self.server.server_port} {self.path}\n")
        if self.path.endswith("/maj.json"):
            tag = {"ancienne": "v0.0.0", "etiquette": "v9.9.9/../../../autre/depot", "geante": "v99999999999999999999.1.1"}.get(c, "v9.9.9")
            piece = {"name": NOM, "digest": "sha256:" + h, "size": len(VRAI)}
            if c == "sans_empreinte":
                piece["digest"] = None
            if c == "empreinte_courte":
                piece["digest"] = "sha256:" + h[:20]
            pieces = [piece, {"name": "autre.exe", "digest": "sha256:" + hashlib.sha256(b"autre").hexdigest()}]
            corps = json.dumps({"tag_name": tag, "assets": pieces}, separators=(",", ":")).encode()
            if c == "page_geante":
                corps += b" " * (6 << 20)
            if c == "octets":
                corps = bytes(range(256)) * 40
            return self.envoyer(corps, annonce=len(corps) + 500 if c == "page_coupee" else None)
        if self.server.server_port == 80:
            return self.envoyer(VRAI)
        if c == "vers_http":
            return self.envoyer(b"", 302, Location="http://github.com/clair.exe")
        if c == "erreur":
            return self.envoyer(VRAI, 500)
        if c == "geant":
            return self.envoyer(b"M" * (70 << 20))
        if c == "coupe":
            return self.envoyer(VRAI[:900], annonce=len(VRAI))
        self.envoyer(VRAI if c in ("temoin", "faux_certificat") else VRAI + b"!")

    def log_message(self, *_):
        pass


s = http.server.ThreadingHTTPServer(("127.0.0.1", 443), Site)
contexte = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
contexte.load_cert_chain(certificat, cle)
s.socket = contexte.wrap_socket(s.socket, server_side=True)
threading.Thread(target=http.server.ThreadingHTTPServer(("127.0.0.1", 80), Site).serve_forever, daemon=True).start()
print("pret", flush=True)
s.serve_forever()
