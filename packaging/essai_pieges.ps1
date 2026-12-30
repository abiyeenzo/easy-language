# Ouvre des fichiers pieges en serie dans l'editeur, sur un vrai Windows, avec
# le tas de Windows en mode controle : un acces hors limites l'arrete aussitot.
param([Parameter(Mandatory)][string]$Dossier, [string]$Garder = 'pieges', [int]$Secondes = 100, [int]$Graine = 1)

$ErrorActionPreference = 'Stop'
$OutputEncoding = [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

public static class Pieges {
    [StructLayout(LayoutKind.Sequential)] struct Copie { public IntPtr quoi; public int n; public IntPtr p; }
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindWindowW(string classe, string titre);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowTextW(IntPtr f, StringBuilder s, int n);
    [DllImport("user32.dll")] static extern IntPtr SendMessageTimeoutW(IntPtr f, uint m, IntPtr w, IntPtr l, uint o, uint ms, out IntPtr r);
    [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr f, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] static extern bool RedrawWindow(IntPtr f, IntPtr r, IntPtr g, uint o);
    [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr f, IntPtr apres, int x, int y, int l, int h, uint o);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr f, IntPtr p);
    [DllImport("kernel32.dll")] static extern IntPtr OpenThread(uint a, bool h, uint n);
    [DllImport("kernel32.dll")] static extern uint SuspendThread(IntPtr t);
    [DllImport("kernel32.dll")] static extern uint ResumeThread(IntPtr t);
    [DllImport("kernel32.dll")] static extern bool GetThreadContext(IntPtr t, IntPtr c);
    [DllImport("kernel32.dll")] static extern bool ReadProcessMemory(IntPtr p, IntPtr a, byte[] t, IntPtr n, out IntPtr lu);

    static Random R;
    static Process P;
    static IntPtr F;
    static string Exe, Journal, Travail, Garder;
    static List<byte[]> Modeles = new List<byte[]>();
    static readonly string[] Mots = { "si ", " alors:", "\"", "'", "f\"{", "}", "(", ")", "[", "]", "\n", "\r", "\r\n", "\t", "    ", "importe os\n", "os.", "math.", "fonction f(a b):\n", "classe A:\n", "#", "\\",
        "\u00e9", "e\u0301\u0301\u0301", "\U0001F600", "\u202e", "\u200b", "\u2028", "\u0007", "\u007f", "\u05d0\u05d1", "999999999999999999999", "((((((((((", "\ufeff" };

    static string Lire(string f) {
        if (!File.Exists(f)) return "";
        using (var s = new FileStream(f, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
        using (var r = new StreamReader(s, true)) return r.ReadToEnd();
    }

    static bool Envoyer(uint m, IntPtr w, IntPtr l, out IntPtr r) { return SendMessageTimeoutW(F, m, w, l, 0, 20000, out r) != IntPtr.Zero; }

    static bool Dessiner() { IntPtr r; RedrawWindow(F, IntPtr.Zero, IntPtr.Zero, 1); return Envoyer(0x0F, IntPtr.Zero, IntPtr.Zero, out r); }

    /* Ou en est l'editeur fige : adresses de son code presentes sur la pile. */
    static void Situer() {
        IntPtr t = OpenThread(0x4A, false, GetWindowThreadProcessId(F, IntPtr.Zero)), brut = Marshal.AllocHGlobal(1300), c = (IntPtr)(((long)brut + 15) & ~15L), lu;
        long bas = (long)P.MainModule.BaseAddress, haut = bas + P.MainModule.ModuleMemorySize;
        for (int essai = 0; essai < 3; essai++) {
            for (int i = 0; i < 1232; i += 4) Marshal.WriteInt32(c, i, 0);
            Marshal.WriteInt32(c, 0x30, 0x100003);
            SuspendThread(t);
            bool ok = GetThreadContext(t, c);
            long rip = Marshal.ReadInt64(c, 0xF8), rsp = Marshal.ReadInt64(c, 0x98);
            var pile = new byte[16384];
            ReadProcessMemory(P.Handle, (IntPtr)rsp, pile, (IntPtr)pile.Length, out lu);
            ResumeThread(t);
            var s = new StringBuilder("       pile " + ok + " base " + bas.ToString("x") + " rip " + (rip >= bas && rip < haut ? "+" + (rip - bas).ToString("x") : "hors") + " :");
            for (int i = 0, n = 0; i + 8 <= (int)lu && n < 40; i += 8) { long v = BitConverter.ToInt64(pile, i); if (v >= bas && v < haut) { s.Append(" +" + (v - bas).ToString("x")); n++; } }
            Console.WriteLine(s);
            System.Threading.Thread.Sleep(300);
        }
    }

    static void Demarrer() {
        if (P != null && !P.HasExited) { P.Kill(); if (!P.WaitForExit(20000)) throw new Exception("editeur impossible a arreter"); }
        P = Process.Start(new ProcessStartInfo(Exe) { UseShellExecute = false });
        F = IntPtr.Zero;
        for (int i = 0; i < 300 && F == IntPtr.Zero; i++) { System.Threading.Thread.Sleep(50); F = FindWindowW("EasyLanguageEditeur", null); }
        if (F == IntPtr.Zero) throw new Exception("l'editeur ne s'ouvre pas");
        IntPtr r;
        Envoyer(0, IntPtr.Zero, IntPtr.Zero, out r);
    }

    static byte[] Fabriquer(out string sorte) {
        var u = new UTF8Encoding(false);
        var s = new StringBuilder();
        int k = R.Next(100);
        if (k < 6) { sorte = "octets"; var b = new byte[R.Next(3000)]; R.NextBytes(b); if (R.Next(2) == 0) for (int i = 0; i < b.Length; i++) if (b[i] == 0) b[i] = 1; return b; }
        if (k < 9) { sorte = "ligne geante"; string m = Mots[R.Next(Mots.Length)]; for (int n = R.Next(1000, 100000); s.Length < n;) s.Append(m); return u.GetBytes(s.ToString()); }
        if (k < 12) { sorte = "lignes"; for (int n = R.Next(1000, 30000); n > 0; n--) s.Append(R.Next(3) == 0 ? "    x\n" : "\n"); return u.GetBytes(s.ToString()); }
        if (k < 15) { sorte = "imbrique"; for (int n = 0, max = R.Next(20, 400); n < max; n++) s.Append(' ', 4 * n).Append("si vrai alors:\n"); return u.GetBytes(s.ToString()); }
        if (k < 25) { sorte = "mots"; for (int n = R.Next(400); n > 0; n--) s.Append(Mots[R.Next(Mots.Length)]); return u.GetBytes(s.ToString()); }
        if (k < 28) { sorte = "utf-16"; for (int n = R.Next(200); n > 0; n--) s.Append(Mots[R.Next(Mots.Length)]); return Encoding.Unicode.GetPreamble().Length > 0 ? Encoding.Unicode.GetBytes("\ufeff" + s) : null; }
        sorte = "exemple abime";
        var o = new List<byte>(Modeles[R.Next(Modeles.Count)]);
        for (int n = R.Next(1, 12); n > 0; n--) {
            int p = R.Next(o.Count + 1);
            if (R.Next(3) > 0) o.InsertRange(p, u.GetBytes(Mots[R.Next(Mots.Length)]));
            else if (R.Next(2) == 0) o.RemoveRange(p, Math.Min(o.Count - p, R.Next(40)));
            else if (p < o.Count) o[p] = (byte)R.Next(1, 256);
        }
        return o.ToArray();
    }

    /* Touches sans danger seulement : jamais F5, jamais un bouton. */
    static void Agiter() {
        int[] touches = { 0x25, 0x26, 0x27, 0x28, 0x21, 0x22, 0x23, 0x24, 0x2E, 0x1B, 0x0D, 0x09, 0x08 };
        for (int i = R.Next(10, 50); i > 0; i--) {
            int k = R.Next(10);
            if (k < 4) { int t = touches[R.Next(touches.Length)]; PostMessageW(F, 0x100, (IntPtr)t, (IntPtr)1); if (t == 0x0D || t == 0x09 || t == 0x08) PostMessageW(F, 0x102, (IntPtr)t, (IntPtr)1); }
            else if (k < 8) foreach (char c in R.Next(2) == 0 ? Mots[R.Next(Mots.Length)] : ((char)R.Next(32, 65536)).ToString()) PostMessageW(F, 0x102, (IntPtr)c, (IntPtr)1);
            else if (k == 8) PostMessageW(F, 0x20A, (IntPtr)((long)(short)R.Next(-1200, 1200) << 16), (IntPtr)((300 << 16) | 500));
            else { int x = R.Next(420, 560), y = R.Next(200, 330); IntPtr l = (IntPtr)((y << 16) | x); PostMessageW(F, 0x201, (IntPtr)1, l); PostMessageW(F, 0x200, (IntPtr)1, (IntPtr)(((y + R.Next(-40, 40)) << 16) | (x + 30))); PostMessageW(F, 0x202, IntPtr.Zero, l); }
        }
        if (R.Next(6) == 0) SetWindowPos(F, IntPtr.Zero, 0, 0, R.Next(100, 1000), R.Next(100, 740), 0x4014);
    }

    static bool Ouvrir(string chemin, out bool accepte) {
        IntPtr p = Marshal.StringToHGlobalUni(chemin), c = Marshal.AllocHGlobal(Marshal.SizeOf(typeof(Copie))), r;
        Marshal.StructureToPtr(new Copie { quoi = (IntPtr)1, n = chemin.Length * 2, p = p }, c, false);
        bool ok = Envoyer(0x4A, IntPtr.Zero, c, out r);
        accepte = ok && r != IntPtr.Zero;
        Marshal.FreeHGlobal(c);
        Marshal.FreeHGlobal(p);
        return ok;
    }

    public static int Lancer(string exe, string exemples, string travail, string garder, string journal, int secondes, int graine) {
        Exe = exe; Journal = journal; Travail = travail; Garder = garder; R = new Random(graine);
        foreach (var f in Directory.GetFiles(exemples, "*.elg", SearchOption.AllDirectories)) if (new FileInfo(f).Length < 20000) Modeles.Add(File.ReadAllBytes(f));
        if (Modeles.Count == 0) throw new Exception("aucun exemple");
        Directory.CreateDirectory(travail);
        Directory.CreateDirectory(garder);
        if (File.Exists(journal)) File.Delete(journal);
        Demarrer();
        bool surveille = false, a;
        P.Refresh();
        foreach (ProcessModule m in P.Modules) surveille |= m.ModuleName.ToLowerInvariant() == "verifier.dll";
        Console.WriteLine("memoire surveillee : " + (surveille ? "oui" : "NON"));
        if (!surveille) return 1;

        int n = 0, acceptes = 0, affiches = 0, defauts = 0;
        double pire = 0; string lePire = "";
        var sortes = new SortedDictionary<string, int>();
        foreach (var c in new[] { "", "CON", "NUL", @"\\.\NUL", travail, @"C:\absent.elg", new string('a', 250), "a\"b.elg", "?*<>|" }) if (!Ouvrir(c, out a)) { Console.WriteLine("ECHEC  chemin " + c); defauts++; Demarrer(); }

        var montre = Stopwatch.StartNew();
        while (montre.Elapsed.TotalSeconds < secondes && defauts < 10) {
            string sorte, nom = "piege" + n + ".elg", chemin = Path.Combine(travail, nom);
            byte[] b = Fabriquer(out sorte);
            File.WriteAllBytes(chemin, b);
            var t = Stopwatch.StartNew();
            IntPtr r;
            bool vit = Ouvrir(chemin, out a);
            if (a) {
                acceptes++;
                int v; sortes.TryGetValue(sorte, out v); sortes[sorte] = v + 1;
                var titre = new StringBuilder(400);
                GetWindowTextW(F, titre, 400);
                if (titre.ToString().Contains(nom)) affiches++;
            }
            if (vit) {
                vit = Dessiner();
                if (vit && a) Agiter();
                vit = vit && Envoyer(0, IntPtr.Zero, IntPtr.Zero, out r) && Dessiner();
            }
            double ms = t.Elapsed.TotalMilliseconds;
            if (ms > pire) { pire = ms; lePire = sorte + ", " + b.Length + " octets"; File.Copy(chemin, Path.Combine(garder, "le_plus_lent.elg"), true); }
            bool plante = P.HasExited || Lire(journal).Contains("Plantage");
            if (plante || !vit) {
                defauts++;
                Console.WriteLine("ECHEC  " + (plante ? "plantage" : "bloque") + " : " + sorte + ", " + nom);
                File.Copy(chemin, Path.Combine(garder, nom), true);
                if (!plante) try { Situer(); } catch (Exception x) { Console.WriteLine("       " + x.Message); }
                foreach (var l in Lire(journal).Split('\n')) if (l.Contains("Plantage")) Console.WriteLine("       " + l.Trim());
                Demarrer();
                File.Delete(journal);
            } else if (n % 25 == 24) Demarrer();
            n++;
        }
        if (!P.HasExited) P.Kill();
        Console.WriteLine(n + " fichiers, " + acceptes + " acceptes, " + affiches + " affiches, " + defauts + " defauts");
        foreach (var x in sortes) Console.WriteLine("       " + x.Key + " : " + x.Value);
        Console.WriteLine("       le plus lent : " + (int)pire + " ms (" + lePire + ")");
        if (acceptes < n / 2 || affiches < acceptes * 0.99) { Console.WriteLine("ECHEC  trop peu de fichiers vraiment ouverts"); defauts++; }
        return defauts;
    }
}
'@

Get-Process easy_editeur -ErrorAction SilentlyContinue | Stop-Process -Force
$cle = 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Image File Execution Options\easy_editeur.exe'
New-Item -Force $cle | Out-Null
try {
    New-ItemProperty $cle GlobalFlag -PropertyType DWord -Value 0x02000000 -Force | Out-Null
    New-ItemProperty $cle PageHeapFlags -PropertyType DWord -Value 3 -Force | Out-Null
    Write-Host "graine : $Graine"
    $travail = Join-Path $env:USERPROFILE 'pieges_editeur'
    $defauts = [Pieges]::Lancer((Join-Path $Dossier 'easy_editeur.exe'), (Join-Path $PSScriptRoot '..\exemples'), $travail,
        [IO.Path]::GetFullPath($Garder, $PWD), "$env:APPDATA\EasyLanguage\editeur.log", $Secondes, $Graine)
} finally { Remove-Item -Recurse -Force $cle }
if ($defauts) { Write-Host "$defauts echec(s)"; exit 1 }
Write-Host 'Aucun plantage.'
