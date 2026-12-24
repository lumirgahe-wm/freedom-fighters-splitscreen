// Freedom Fighters Split Screen setup: the work itself (no windows here). C# 5, .NET Framework 4.
using System; using System.Collections.Generic; using System.Diagnostics; using System.IO; using System.Linq; using System.Reflection; using System.Security.Cryptography; using System.Text; using System.Text.RegularExpressions; using Microsoft.Win32;

public class Stop : Exception { public Stop(string m) : base(m) { } }        // a problem explained in plain words

public static class T {
    public static bool Es = System.Globalization.CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "es";
    public static string S(string en, string es) { return Es ? es : en; }
}

public class Core {
    public const string Name = "Freedom Fighters Split Screen", Version = "0.2.0", AppId = "1347780";
    const string ExeHash = "b05ca73c44474320e1b7321c24be66270f1de2a0686b063b6cb18e9ed21de9c9", EaxHash = "e56ee2d67bfeebbbcaa154b61e0ef248b0a25d6a1e65450f0ed86231d1768e1c";
    const string Mark = "FF-SPLITSCREEN-MOD", CopyMark = "splitscreen_copy.txt";
    static readonly string[] GameFiles = { "Freedom.Exe", "Launcher.exe", "steam_api.dll", "steam_appid.txt", "streams.wav" };
    static readonly string[] ModFiles = { "eax_orig.dll", "splitscreen.log", "splitscreen_old.log", "coop_options.txt" }, SaveFiles = { "coop_player2.txt" };
    public Action<string> Log = delegate { }; public Action<int> Progress = delegate { };
    // Tests point these somewhere else; nothing outside the folders is written when NoSystem is set.
    public string SteamRoot = Environment.GetEnvironmentVariable("FFSETUP_STEAM_ROOT"); public bool NoSystem = Environment.GetEnvironmentVariable("FFSETUP_NO_SYSTEM") == "1";

    public static string Hash(string f) { using (var h = SHA256.Create()) using (var s = File.OpenRead(f)) return BitConverter.ToString(h.ComputeHash(s)).Replace("-", "").ToLowerInvariant(); }
    public static string DefaultCopyDir() { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs", Name); }
    static string P(string d, string f) { return Path.Combine(d, f); }
    static bool IsMod(string f) { return File.Exists(f) && new FileInfo(f).Length < 4000000 && Encoding.ASCII.GetString(File.ReadAllBytes(f)).Contains(Mark); }
    static bool IsOrig(string f) { return File.Exists(f) && Hash(f) == EaxHash; }
    static byte[] ModDll() { using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream("eax.dll")) { var b = new byte[s.Length]; int n = 0, r; while ((r = s.Read(b, n, b.Length - n)) > 0) n += r; return b; } }

    // ---- finding the game ----
    public string FindSteam() {
        if (!string.IsNullOrEmpty(SteamRoot)) return SteamRoot;
        var a = Registry.GetValue(@"HKEY_CURRENT_USER\Software\Valve\Steam", "SteamPath", null) as string; if (a != null && Directory.Exists(a)) return Path.GetFullPath(a);
        a = Registry.GetValue(@"HKEY_LOCAL_MACHINE\SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath", null) as string; return a != null && Directory.Exists(a) ? Path.GetFullPath(a) : null;
    }
    public string FindGame() {
        var st = FindSteam(); if (st == null) return null; var libs = new List<string> { st }; var v = Path.Combine(st, "steamapps", "libraryfolders.vdf");
        try { if (File.Exists(v)) foreach (Match m in Regex.Matches(File.ReadAllText(v), "\"path\"\\s+\"([^\"]+)\"")) libs.Add(m.Groups[1].Value.Replace(@"\\", @"\")); } catch (IOException) { }
        foreach (var l in libs) try {
            var acf = Path.Combine(l, "steamapps", "appmanifest_" + AppId + ".acf"); if (!File.Exists(acf)) continue;
            var m = Regex.Match(File.ReadAllText(acf), "\"installdir\"\\s+\"([^\"]+)\""); if (!m.Success) continue;
            var d = Path.Combine(l, "steamapps", "common", m.Groups[1].Value); if (File.Exists(P(d, "Freedom.Exe"))) return Path.GetFullPath(d);
        } catch (Exception e) { if (!(e is IOException || e is UnauthorizedAccessException || e is ArgumentException)) throw; }
        return null;
    }
    public bool Installed(string dir) { return !string.IsNullOrEmpty(dir) && IsMod(P(dir, "eax.dll")); }
    public bool IsCopy(string dir) { return !string.IsNullOrEmpty(dir) && File.Exists(P(dir, CopyMark)); }

    // ---- checks, all before the first change ----
    void NotRunning() { if (!NoSystem && Process.GetProcessesByName("Freedom").Length > 0) throw new Stop(T.S("Freedom Fighters is running. Close it and try again.", "Freedom Fighters está abierto. Ciérralo e inténtalo otra vez.")); }
    void CheckGame(string g) {
        if (string.IsNullOrWhiteSpace(g) || !File.Exists(P(g, "Freedom.Exe"))) throw new Stop(T.S("Freedom.Exe is not in that folder. Choose the folder where Steam installed Freedom Fighters.", "En esa carpeta no está Freedom.Exe. Elige la carpeta donde Steam instaló Freedom Fighters."));
        if (Hash(P(g, "Freedom.Exe")) != ExeHash) throw new Stop(OnSteam(g)
            ? T.S("This is another version of the game. The mod only works with the Steam version it was made for. In Steam: right click the game > Properties > Installed Files > Verify integrity, then try again. Nothing was changed.", "Es otra versión del juego. El mod solo funciona con la versión de Steam para la que se hizo. En Steam: clic derecho en el juego > Propiedades > Archivos instalados > Verificar integridad, y vuelve a intentarlo. No se ha cambiado nada.")
            : T.S("This version of the game is not supported: the mod only works with the Steam version of Freedom Fighters. Nothing was changed.", "Esta versión del juego no es compatible: el mod solo funciona con la versión de Steam de Freedom Fighters. No se ha cambiado nada."));
        OrigEax(g);
    }
    static bool OnSteam(string g) { return File.Exists(P(g, "steam_api.dll")) || File.Exists(P(g, "steam_appid.txt")) || g.IndexOf("steamapps", StringComparison.OrdinalIgnoreCase) >= 0; }
    string OrigEax(string g) {        // the game's own eax.dll, wherever it is now
        if (IsOrig(P(g, "eax.dll"))) return P(g, "eax.dll"); if (IsMod(P(g, "eax.dll")) && IsOrig(P(g, "eax_orig.dll"))) return P(g, "eax_orig.dll");
        throw new Stop(T.S("The game's eax.dll is missing or was replaced by something else (another mod?). Verify the game files in Steam and try again. Nothing was changed.", "El eax.dll del juego falta o lo ha cambiado otra cosa (¿otro mod?). Verifica los archivos del juego en Steam y vuelve a intentarlo. No se ha cambiado nada."));
    }

    // ---- install ----
    void PutMod(string dir) {         // works for a first install, an update and a repair; the game's file is safe before ours is written
        var eax = P(dir, "eax.dll"); var orig = P(dir, "eax_orig.dll"); var tmp = P(dir, "eax_new.tmp");
        if (!IsOrig(orig)) { File.Copy(OrigEax(dir), orig, true); if (!IsOrig(orig)) throw new Stop(T.S("The backup of eax.dll is not right. Nothing was changed.", "La copia de seguridad de eax.dll no es correcta. No se ha cambiado nada.")); }
        var b = ModDll(); File.WriteAllBytes(tmp, b); if (!File.ReadAllBytes(tmp).SequenceEqual(b)) { File.Delete(tmp); throw new Stop(T.S("The mod could not be written. An antivirus may have blocked it.", "No se pudo escribir el mod. Puede que lo haya bloqueado un antivirus.")); }
        if (File.Exists(eax)) { File.SetAttributes(eax, FileAttributes.Normal); File.Delete(eax); } File.Move(tmp, eax);
        if (!IsMod(eax)) { File.Copy(orig, eax, true); throw new Stop(T.S("The mod disappeared after it was written. An antivirus may have removed it. The game's own file was put back.", "El mod ha desaparecido al escribirlo. Puede que lo haya quitado un antivirus. He devuelto el archivo original del juego.")); }
        Log(T.S("Mod installed in ", "Mod instalado en ") + dir);
    }
    public void InstallInGame(string game, bool saves) {
        NotRunning(); CheckGame(game); if (IsCopy(game)) throw new Stop(T.S("That folder is a separate copy, not the Steam game.", "Esa carpeta es una copia aparte, no el juego de Steam."));
        PutMod(game); if (saves) TakeSaves(game); Progress(100);
    }
    static string Full(string d) { return Path.GetFullPath(d).TrimEnd('\\'); }
    public void InstallCopy(string game, string target, bool saves) {
        NotRunning(); CheckGame(game); if (string.IsNullOrWhiteSpace(target)) throw new Stop(T.S("Choose a folder for the copy.", "Elige una carpeta para la copia.")); game = Full(game); target = Full(target);
        if ((target + "\\").StartsWith(game + "\\", StringComparison.OrdinalIgnoreCase) || (game + "\\").StartsWith(target + "\\", StringComparison.OrdinalIgnoreCase)) throw new Stop(T.S("The copy needs a folder outside the game's.", "La copia tiene que ir en una carpeta fuera de la del juego."));
        if (Directory.Exists(target) && Directory.EnumerateFileSystemEntries(target).Any() && !IsCopy(target)) throw new Stop(T.S("That folder already has other things in it. Choose an empty or new one.", "Esa carpeta ya tiene otras cosas. Elige una vacía o nueva."));
        foreach (var f in GameFiles) if (!File.Exists(P(game, f))) throw new Stop(T.S("The game is missing a file: ", "Al juego le falta un archivo: ") + f);
        if (!Directory.Exists(P(game, "Scenes"))) throw new Stop(T.S("The game is missing a folder: ", "Al juego le falta una carpeta: ") + "Scenes");
        var list = GameFiles.ToList(); foreach (var f in Directory.GetFiles(P(game, "Scenes"), "*", SearchOption.AllDirectories)) list.Add(f.Substring(game.Length + 1));
        var todo = list.Where(f => { var d = new FileInfo(P(target, f)); var s = new FileInfo(P(game, f)); return !d.Exists || d.Length != s.Length || d.LastWriteTimeUtc != s.LastWriteTimeUtc; }).ToList();
        long total = todo.Sum(f => new FileInfo(P(game, f)).Length), done = 0; var free = new DriveInfo(Path.GetPathRoot(target)).AvailableFreeSpace;
        if (free < total + 200000000) throw new Stop(T.S("Not enough free space. Needed: ", "No hay espacio suficiente. Hace falta: ") + (total / 1000000 + 200) + " MB");
        Directory.CreateDirectory(target); File.WriteAllText(P(target, CopyMark), Name + " " + Version + "\r\n"); Log(T.S("Copying the game: ", "Copiando el juego: ") + total / 1000000 + " MB");
        foreach (var f in todo) { var d = P(target, f); Directory.CreateDirectory(Path.GetDirectoryName(d)); if (File.Exists(d)) File.SetAttributes(d, FileAttributes.Normal); File.Copy(P(game, f), d, true); done += new FileInfo(d).Length; Progress((int)(95 * done / Math.Max(1, total))); }
        if (Hash(P(target, "Freedom.Exe")) != ExeHash) throw new Stop(T.S("The copy is not right. Try again.", "La copia no ha salido bien. Inténtalo otra vez."));
        if (!IsOrig(P(target, "eax_orig.dll"))) File.Copy(OrigEax(game), P(target, "eax_orig.dll"), true);
        PutMod(target); if (saves) TakeSaves(target); Progress(100);
    }
    void TakeSaves(string dir) {      // only when the mod has none of its own; the normal ones are only read
        var from = Path.Combine(Environment.GetEnvironmentVariable("APPDATA") ?? "", "IO Interactive", "Freedom Fighters", "Profiles"); var to = Path.Combine(dir, "userdata", "IO Interactive", "Freedom Fighters", "Profiles");
        if (!Directory.Exists(from)) { Log(T.S("No saved games to copy.", "No hay partidas que copiar.")); return; }
        if (Directory.Exists(to) && Directory.EnumerateFileSystemEntries(to).Any()) { Log(T.S("The mod already has saved games: they were left as they are.", "El mod ya tiene partidas: se han dejado como están.")); return; }
        foreach (var f in Directory.GetFiles(from, "*", SearchOption.AllDirectories)) { var d = P(to, f.Substring(from.Length + 1)); Directory.CreateDirectory(Path.GetDirectoryName(d)); File.Copy(f, d, false); }
        Log(T.S("Saved games copied.", "Partidas copiadas."));
    }

    // ---- options the mod reads (coop_options.txt next to the game): flag=co|ar|es|mx|pe|us, lang=es|en; other lines are kept ----
    public static readonly string[] Flags = { "us", "co", "ar", "es", "mx", "pe" };
    public static string ReadOption(string dir, string key) { try { var f = P(dir, "coop_options.txt"); if (!File.Exists(f)) return null; foreach (var l in File.ReadAllLines(f)) if (l.StartsWith(key + "=")) return l.Substring(key.Length + 1).Trim(); } catch (IOException) { } return null; }
    public void WriteOptions(string dir, string flag, string lang) {
        var f = P(dir, "coop_options.txt"); var lines = File.Exists(f) ? File.ReadAllLines(f).Where(l => !l.StartsWith("flag=") && !l.StartsWith("lang=")).ToList() : new List<string>();
        lines.Insert(0, "lang=" + lang); lines.Insert(0, "flag=" + flag); File.WriteAllLines(f, lines); Log(T.S("Flag and language saved.", "Bandera e idioma guardados."));
    }

    // ---- uninstall ----
    static void Del(string f) { if (File.Exists(f)) { File.SetAttributes(f, FileAttributes.Normal); File.Delete(f); } }
    static void DelEmpty(string d) { if (Directory.Exists(d) && !Directory.EnumerateFileSystemEntries(d).Any()) Directory.Delete(d); }
    public void Uninstall(string dir, bool deleteSaves) {
        NotRunning(); bool copy = IsCopy(dir), mod = Installed(dir);
        if (!copy && !mod && !(IsOrig(P(dir, "eax.dll")) && IsOrig(P(dir, "eax_orig.dll")))) throw new Stop(T.S("The mod is not installed in that folder.", "El mod no está instalado en esa carpeta."));
        if (!copy && mod) {
            if (!IsOrig(P(dir, "eax_orig.dll"))) throw new Stop(T.S("The saved copy of the game's eax.dll is missing. Verify the game files in Steam: that removes the mod. Nothing was changed.", "Falta la copia guardada del eax.dll del juego. Verifica los archivos del juego en Steam: eso quita el mod. No se ha cambiado nada."));
            File.SetAttributes(P(dir, "eax.dll"), FileAttributes.Normal); File.Copy(P(dir, "eax_orig.dll"), P(dir, "eax.dll"), true);
            if (!IsOrig(P(dir, "eax.dll"))) throw new Stop(T.S("The game's eax.dll could not be put back. Verify the game files in Steam.", "No se pudo devolver el eax.dll del juego. Verifica los archivos del juego en Steam."));
        }
        foreach (var f in ModFiles) Del(P(dir, f)); Del(P(dir, "eax_new.tmp"));
        var cr = P(dir, "crash"); if (Directory.Exists(cr)) { foreach (var f in Directory.GetFiles(cr, "ff_*.dmp")) Del(f); DelEmpty(cr); }
        if (deleteSaves) { foreach (var f in SaveFiles) Del(P(dir, f)); var u = P(dir, "userdata"); if (Directory.Exists(u)) Directory.Delete(u, true); }
        if (copy) {                   // only what the setup put there, never the whole folder
            foreach (var f in GameFiles) Del(P(dir, f)); Del(P(dir, "eax.dll")); var sc = P(dir, "Scenes"); if (Directory.Exists(sc)) Directory.Delete(sc, true);
            if (!Directory.Exists(P(dir, "userdata"))) Del(P(dir, CopyMark)); DelEmpty(dir);
        }
        Progress(100); Log(copy ? T.S("The copy was removed.", "La copia se ha eliminado.") : T.S("The game is as it was before the mod.", "El juego está como antes del mod."));
        if (!deleteSaves && Directory.Exists(P(dir, "userdata"))) Log(T.S("The split screen saved games were kept in ", "Las partidas de split screen se han conservado en ") + dir);
    }

    // ---- shortcuts ----
    public static string LinkPath() { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), Name + ".lnk"); }
    public void DesktopLink(string dir) {
        if (NoSystem) { Log("(test) no desktop shortcut"); return; } dynamic sh = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell")); dynamic l = sh.CreateShortcut(LinkPath());
        l.TargetPath = P(dir, "Launcher.exe"); l.WorkingDirectory = dir; l.IconLocation = P(dir, "Freedom.Exe") + ",0"; l.Save(); Log(T.S("Desktop shortcut created.", "Acceso directo creado en el escritorio."));
    }
    public void RemoveDesktopLink(string dir) {
        if (NoSystem || !File.Exists(LinkPath())) return; dynamic sh = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell")); dynamic l = sh.CreateShortcut(LinkPath());
        if (string.Equals((string)l.TargetPath, P(dir, "Launcher.exe"), StringComparison.OrdinalIgnoreCase)) File.Delete(LinkPath());
    }
    public bool SteamRunning() { return !NoSystem && Process.GetProcessesByName("steam").Length > 0; }
    string ShortcutsFile() {          // of the Steam account used last
        var st = FindSteam(); if (st == null) return null; var lu = Path.Combine(st, "config", "loginusers.vdf"); if (!File.Exists(lu)) return null; ulong id = 0;
        foreach (Match m in Regex.Matches(File.ReadAllText(lu), "\"(7656\\d{13})\"\\s*\\{([^}]*)\\}")) if (Regex.IsMatch(m.Groups[2].Value, "\"MostRecent\"\\s+\"1\"", RegexOptions.IgnoreCase)) id = ulong.Parse(m.Groups[1].Value);
        if (id == 0) return null; var d = Path.Combine(st, "userdata", ((uint)(id & 0xffffffff)).ToString(), "config"); return Directory.Exists(d) ? Path.Combine(d, "shortcuts.vdf") : null;
    }
    // shortcuts.vdf: 00 "shortcuts" 00, entries (00 "<n>" 00, fields, 08), 08 08. Field: type, name 00, value (1 text 00, 2 four bytes, 0 nested until 08).
    static void Skip(byte[] b, ref int i) { while (b[i] != 0) i++; i++; }
    static void Fields(byte[] b, ref int i, Dictionary<string, string> v) {
        while (b[i] != 8) {
            int t = b[i++], s = i; Skip(b, ref i); var k = Encoding.UTF8.GetString(b, s, i - s - 1).ToLowerInvariant();
            if (t == 1) { s = i; Skip(b, ref i); if (v != null) v[k] = Encoding.UTF8.GetString(b, s, i - s - 1); } else if (t == 2) i += 4; else if (t == 0) Fields(b, ref i, null); else throw new InvalidDataException();
        }
        i++;
    }
    static List<KeyValuePair<byte[], Dictionary<string, string>>> ReadShortcuts(byte[] b) {
        var r = new List<KeyValuePair<byte[], Dictionary<string, string>>>(); int i = 0; if (b[i++] != 0) throw new InvalidDataException();
        int s = i; Skip(b, ref i); if (Encoding.ASCII.GetString(b, s, i - s - 1).ToLowerInvariant() != "shortcuts") throw new InvalidDataException();
        while (b[i] == 0) { i++; Skip(b, ref i); s = i; var v = new Dictionary<string, string>(); Fields(b, ref i, v); r.Add(new KeyValuePair<byte[], Dictionary<string, string>>(b.Skip(s).Take(i - s).ToArray(), v)); }
        if (b[i] != 8 || b[i + 1] != 8 || i + 2 != b.Length) throw new InvalidDataException(); return r;
    }
    static void Str(List<byte> o, string s) { o.AddRange(Encoding.UTF8.GetBytes(s)); o.Add(0); }
    static byte[] WriteShortcuts(IEnumerable<byte[]> e) { var o = new List<byte> { 0 }; Str(o, "shortcuts"); int n = 0; foreach (var x in e) { o.Add(0); Str(o, (n++).ToString()); o.AddRange(x); } o.Add(8); o.Add(8); return o.ToArray(); }
    static uint Crc(byte[] b) { uint c = 0xffffffff; foreach (var x in b) { c ^= x; for (int k = 0; k < 8; k++) c = (c & 1) != 0 ? (c >> 1) ^ 0xedb88320 : c >> 1; } return ~c; }
    static byte[] Entry(string dir) {
        var o = new List<byte>(); var exe = "\"" + P(dir, "Launcher.exe") + "\"";
        Action<string, string> t = (k, v) => { o.Add(1); Str(o, k); Str(o, v); }; Action<string, uint> n = (k, v) => { o.Add(2); Str(o, k); o.AddRange(BitConverter.GetBytes(v)); };
        n("appid", Crc(Encoding.UTF8.GetBytes(exe + Name)) | 0x80000000); t("AppName", Name); t("Exe", exe); t("StartDir", "\"" + dir + "\\\""); t("icon", P(dir, "Freedom.Exe")); t("ShortcutPath", ""); t("LaunchOptions", "");
        n("IsHidden", 0); n("AllowDesktopConfig", 1); n("AllowOverlay", 1); n("OpenVR", 0); n("Devkit", 0); t("DevkitGameID", ""); n("DevkitOverrideAppID", 0); n("LastPlayTime", 0); t("FlatpakAppID", ""); o.Add(0); Str(o, "tags"); o.Add(8); o.Add(8); return o.ToArray();
    }
    static bool Ours(Dictionary<string, string> v, string dir) { string e; return v.TryGetValue("exe", out e) && string.Equals(e.Trim('"'), P(dir, "Launcher.exe"), StringComparison.OrdinalIgnoreCase); }
    public bool SteamLink(string dir, bool add) {     // false = not done, with the reason in the log
        var byHand = add ? T.S(" You can add it yourself: Steam > Games > Add a Non-Steam Game, and choose ", " Puedes añadirlo a mano: Steam > Juegos > Añadir un juego que no es de Steam, y elige ") + P(dir, "Launcher.exe") : T.S(" If it is still in your Steam library, remove it there.", " Si sigue en tu biblioteca de Steam, quítalo desde allí.");
        if (SteamRunning()) { Log(T.S("Steam is open, so its library was not changed.", "Steam está abierto, así que no se ha cambiado su biblioteca.") + byHand); return false; }
        var f = ShortcutsFile(); if (f == null) { if (add) Log(T.S("Your Steam account was not found.", "No se ha encontrado tu cuenta de Steam.") + byHand); return false; }
        try {
            var old = File.Exists(f) ? ReadShortcuts(File.ReadAllBytes(f)) : new List<KeyValuePair<byte[], Dictionary<string, string>>>(); bool there = old.Any(x => Ours(x.Value, dir)); if (there == add) return true;
            var e = old.Where(x => !Ours(x.Value, dir)).Select(x => x.Key).ToList(); if (add) e.Add(Entry(dir)); var b = WriteShortcuts(e); ReadShortcuts(b);
            File.WriteAllBytes(f + ".tmp", b); if (File.Exists(f)) File.Replace(f + ".tmp", f, f + ".before_splitscreen"); else File.Move(f + ".tmp", f);
            Log(add ? T.S("Added to your Steam library.", "Añadido a tu biblioteca de Steam.") : T.S("Removed from your Steam library.", "Quitado de tu biblioteca de Steam.")); return true;
        } catch (Exception x) {
            if (!(x is InvalidDataException || x is IndexOutOfRangeException || x is IOException || x is UnauthorizedAccessException)) throw;
            Log(T.S("The Steam library file could not be read or written; it was left alone.", "No se pudo leer o escribir el archivo de la biblioteca de Steam; no se ha tocado.") + byHand); return false;
        }
    }
}
