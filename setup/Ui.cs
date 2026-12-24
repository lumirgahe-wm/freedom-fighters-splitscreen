using System; using System.Collections.Generic; using System.ComponentModel; using System.Diagnostics; using System.Drawing; using System.Drawing.Drawing2D; using System.Drawing.Text; using System.IO; using System.Linq; using System.Reflection; using System.Windows.Forms;
[assembly: AssemblyTitle("Freedom Fighters Split Screen - Setup (unofficial mod)")] [assembly: AssemblyProduct("Freedom Fighters Split Screen")] [assembly: AssemblyVersion("0.2.1.0")] [assembly: AssemblyFileVersion("0.2.1.0")]

// Look (owner, 2026-12-23): like the game's own launcher, a red and orange paint band on white, big white bars with a round black sign and bold black text.
// Everything is drawn here; no picture, logo or file of the game is used.
class Bar : Button {                         // a white bar with a round black sign, as in the launcher
    public string Sign = "▶"; public bool Small;
    public Bar() { SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.SupportsTransparentBackColor, true); FlatStyle = FlatStyle.Flat; FlatAppearance.BorderSize = 0; Cursor = Cursors.Hand; }
    bool over; protected override void OnMouseEnter(EventArgs e) { over = true; Invalidate(); base.OnMouseEnter(e); } protected override void OnMouseLeave(EventArgs e) { over = false; Invalidate(); base.OnMouseLeave(e); }
    protected override void OnPaint(PaintEventArgs e) {
        var g = e.Graphics; g.SmoothingMode = SmoothingMode.AntiAlias; g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit; var r = ClientRectangle;
        g.Clear(Parent != null ? Color.Transparent : Color.White);
        using (var sh = new SolidBrush(Color.FromArgb(70, 0, 0, 0))) g.FillRectangle(sh, 4, 4, r.Width - 4, r.Height - 4);
        using (var b = new SolidBrush(!Enabled ? Color.FromArgb(205, 205, 205) : over || Focused ? Color.FromArgb(255, 236, 200) : Color.White)) g.FillRectangle(b, 0, 0, r.Width - 4, r.Height - 4);
        int d = r.Height - 4 - 10; using (var b = new SolidBrush(Enabled ? Color.Black : Color.Gray)) g.FillEllipse(b, 6, 5, d, d);
        using (var f = new Font("Segoe UI Symbol", d * 0.42f, FontStyle.Bold, GraphicsUnit.Pixel)) TextRenderer.DrawText(g, Sign, f, new Rectangle(6, 5, d, d), Color.White, TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
        float px = (r.Height - 4) * (Small ? 0.40f : 0.48f); var tr = new Rectangle(d + 16, 0, r.Width - d - 22, r.Height - 4); var tx = Text.ToUpperInvariant();
        for (; px > 8; px -= 1) using (var t = new Font("Impact", px, FontStyle.Regular, GraphicsUnit.Pixel)) if (TextRenderer.MeasureText(g, tx, t).Width <= tr.Width) break;     // shrink a long text until it fits
        using (var f = new Font("Impact", px, FontStyle.Regular, GraphicsUnit.Pixel)) TextRenderer.DrawText(g, tx, f, tr, Enabled ? Color.Black : Color.Gray, TextFormatFlags.Left | TextFormatFlags.VerticalCenter);
    }
}

class Ui : Form {
    readonly Core core = new Core(); readonly RadioButton inGame = new RadioButton(), copy = new RadioButton(); readonly TextBox game = new TextBox(), target = new TextBox(), log = new TextBox();
    readonly CheckBox saves = new CheckBox(), desk = new CheckBox(), steam = new CheckBox(); readonly Bar go = new Bar(), remove = new Bar(), close = new Bar(), b1 = new Bar(), b2 = new Bar(); readonly ProgressBar bar = new ProgressBar();
    readonly ComboBox lang = new ComboBox(), flag = new ComboBox(); readonly Label intro = new Label(), lGame = new Label(), lSteam = new Label(), lCopy = new Label(), lLang = new Label(), lFlag = new Label(); readonly Panel preview = new Panel();
    bool busy; float k = 1; int Z(int n) { return (int)Math.Round(n * k); }
    static string S(string en, string es) { return T.S(en, es); }
    void Put(Control c, int x, int y, int w, int h) { c.AutoSize = false; c.SetBounds(Z(x), Z(y), Z(w), Z(h)); Controls.Add(c); }
    static readonly Color Ink = Color.FromArgb(20, 20, 20);
    Ui() {
        SuspendLayout(); Font = new Font("Segoe UI", 9f); AutoScaleMode = AutoScaleMode.None; using (var gr = CreateGraphics()) k = gr.DpiX / 96f;
        ClientSize = new Size(Z(780), Z(640)); FormBorderStyle = FormBorderStyle.FixedSingle; MaximizeBox = false; StartPosition = FormStartPosition.CenterScreen; BackColor = Color.White; DoubleBuffered = true;
        try { var ico = Icon.ExtractAssociatedIcon(Application.ExecutablePath); if (ico != null) Icon = ico; } catch (Exception) { }
        // left column under the paint band
        Put(lLang, 24, 150, 120, 20); Put(lang, 150, 148, 160, 24); lang.DropDownStyle = ComboBoxStyle.DropDownList; lang.Items.AddRange(new object[] { "Español", "English" }); lang.SelectedIndex = T.Es ? 0 : 1;
        Put(intro, 24, 182, 450, 40);
        Put(lGame, 24, 228, 300, 18); Put(game, 24, 248, 360, 24); game.Text = core.FindGame() ?? ""; Put(b1, 392, 244, 120, 32); b1.Sign = "…"; b1.Small = true;
        Put(inGame, 24, 286, 470, 22); Put(lSteam, 42, 308, 470, 34);
        Put(copy, 24, 346, 470, 22); Put(lCopy, 42, 368, 470, 18);
        Put(target, 42, 390, 342, 24); target.Text = Core.DefaultCopyDir(); Put(b2, 392, 386, 120, 32); b2.Sign = "…"; b2.Small = true;
        Put(desk, 42, 420, 230, 22); Put(steam, 276, 420, 236, 22); Put(saves, 24, 446, 490, 22);
        Put(lFlag, 24, 478, 120, 20); Put(flag, 150, 476, 200, 24); flag.DropDownStyle = ComboBoxStyle.DropDownList; Put(preview, 360, 472, 60, 32);
        // right column: the launcher-like bars
        Put(go, 540, 240, 220, 48); go.Sign = "▶"; Put(remove, 540, 300, 220, 48); remove.Sign = "✖"; Put(close, 540, 360, 220, 48); close.Sign = "⏻";
        Put(bar, 24, 516, 736, 10); log.Multiline = true; log.ReadOnly = true; log.ScrollBars = ScrollBars.Vertical; log.BorderStyle = BorderStyle.FixedSingle; Put(log, 24, 534, 736, 92);
        foreach (Control c in new Control[] { intro, lGame, lSteam, lCopy, lLang, lFlag, inGame, copy, desk, steam, saves }) { c.BackColor = Color.Transparent; c.ForeColor = Ink; }
        foreach (Control c in new Control[] { lGame, lLang, lFlag, inGame, copy }) c.Font = new Font("Segoe UI Semibold", 9.5f);
        intro.Font = new Font("Segoe UI", 9.5f, FontStyle.Bold);
        preview.Paint += (s, e) => DrawFlag(e.Graphics, preview.ClientRectangle, Core.Flags[Math.Max(0, flag.SelectedIndex)]); flag.SelectedIndexChanged += delegate { preview.Invalidate(); };
        desk.Checked = true; if (core.IsCopy(target.Text)) copy.Checked = true; else inGame.Checked = true;
        b1.Click += delegate { Browse(game); }; b2.Click += delegate { Browse(target); }; close.Click += delegate { Close(); };
        inGame.CheckedChanged += delegate { State(); }; copy.CheckedChanged += delegate { State(); }; game.TextChanged += delegate { State(); PickSaved(); }; target.TextChanged += delegate { State(); PickSaved(); };
        lang.SelectedIndexChanged += delegate { T.Es = lang.SelectedIndex == 0; Texts(); };
        go.Click += delegate { Install(); }; remove.Click += delegate { Remove(); }; AcceptButton = go; CancelButton = close; FormClosing += (s, e) => { if (busy) e.Cancel = true; };
        core.Log = Say; core.Progress = n => BeginInvoke((Action)(() => bar.Value = Math.Max(0, Math.Min(100, n))));
        Texts(); PickSaved();
        Load += delegate { if (game.Text == "") Say(S("The game was not found in Steam. Choose its folder.", "No se ha encontrado el juego en Steam. Elige su carpeta.")); State(); }; ResumeLayout();
    }
    void Texts() {                            // every text, again when the language changes
        int f = Math.Max(0, flag.SelectedIndex); Text = Core.Name + " " + Core.Version;
        lLang.Text = S("Language", "Idioma"); lFlag.Text = S("Flag", "Bandera");
        intro.Text = S("Two-player split screen for Freedom Fighters (Steam). Unofficial mod; you need your own copy of the game.", "Pantalla dividida para dos jugadores en Freedom Fighters (Steam). Mod no oficial; necesitas tu propio juego.");
        lGame.Text = S("Game folder", "Carpeta del juego"); b1.Text = S("Browse", "Examinar"); b2.Text = S("Browse", "Examinar");
        inGame.Text = S("Install in the Steam game", "Instalar en el juego de Steam"); lSteam.Text = S("You play with Steam's Play button. If Steam verifies the files it removes the mod; run this setup again to put it back.", "Juegas con el botón Jugar de Steam. Si Steam verifica los archivos, quita el mod; abre otra vez este instalador para volver a ponerlo.");
        copy.Text = S("Make a separate copy (about 640 MB)", "Hacer una copia aparte (unos 640 MB)"); lCopy.Text = S("The Steam game stays exactly as it is.", "El juego de Steam se queda exactamente como está.");
        desk.Text = S("Desktop shortcut", "Acceso directo en el escritorio"); steam.Text = S("Add to my Steam library", "Añadir a mi biblioteca de Steam");
        saves.Text = S("Copy my normal saved games to the mod (the normal ones are not changed)", "Copiar mis partidas normales al mod (las normales no se cambian)");
        remove.Text = S("Uninstall", "Desinstalar"); close.Text = S("Close", "Cerrar");
        flag.Items.Clear(); flag.Items.AddRange(new object[] { S("United States (the game's)", "Estados Unidos (la del juego)"), "Colombia", "Argentina", S("Spain", "España"), S("Mexico", "México"), S("Peru", "Perú") }); flag.SelectedIndex = f;
        State(); Invalidate(true);
    }
    void PickSaved() { var d = Dir; if (string.IsNullOrEmpty(d)) return; var f = Core.ReadOption(d, "flag"); int i = f == null ? -1 : Array.IndexOf(Core.Flags, f); if (i >= 0) flag.SelectedIndex = i; else if (flag.SelectedIndex < 0) flag.SelectedIndex = 0; }
    // the paint band and the title, drawn
    protected override void OnPaint(PaintEventArgs e) {
        base.OnPaint(e); var g = e.Graphics; g.SmoothingMode = SmoothingMode.AntiAlias; g.TextRenderingHint = TextRenderingHint.AntiAlias; int W = ClientSize.Width;
        var rnd = new Random(1944);
        using (var red = new SolidBrush(Color.FromArgb(214, 52, 24))) using (var org = new SolidBrush(Color.FromArgb(238, 112, 26))) using (var yel = new SolidBrush(Color.FromArgb(246, 170, 40))) {
            g.FillRectangle(red, 0, Z(18), W, Z(112));
            for (int i = 0; i < 420; i++) { float x = (float)rnd.NextDouble() * W, y = Z(10) + (float)rnd.NextDouble() * Z(130), r = Z(2) + (float)Math.Pow(rnd.NextDouble(), 3) * Z(26);
                var b = i % 5 == 0 ? yel : i % 2 == 0 ? org : red; g.FillEllipse(b, x - r, y - r, 2 * r, 2 * r); }
            for (int i = 0; i < 90; i++) { float x = (float)rnd.NextDouble() * W, y = Z(4) + (float)rnd.NextDouble() * Z(150), r = Z(1) + (float)rnd.NextDouble() * Z(4); g.FillEllipse(i % 3 == 0 ? org : red, x - r, y - r, 2 * r, 2 * r); }
        }
        using (var white = new SolidBrush(Color.FromArgb(200, 255, 255, 255))) for (int i = 0; i < 60; i++) { float x = (float)rnd.NextDouble() * W, y = Z(20) + (float)rnd.NextDouble() * Z(108), r = Z(1) + (float)rnd.NextDouble() * Z(5); g.FillEllipse(white, x - r, y - r, 2 * r, 2 * r); }
        DrawTitle(g, "FREEDOM", new RectangleF(Z(330), Z(14), Z(430), Z(66)), Z(64)); DrawTitle(g, "FIGHTERS", new RectangleF(Z(420), Z(70), Z(340), Z(48)), Z(46));
        using (var blk = new SolidBrush(Ink)) { g.FillRectangle(blk, Z(24), Z(46), Z(250), Z(36)); }
        using (var f = new Font("Impact", Z(24), GraphicsUnit.Pixel)) TextRenderer.DrawText(g, S("SPLIT SCREEN MOD", "MOD 2 JUGADORES"), f, new Rectangle(Z(30), Z(46), Z(240), Z(36)), Color.White, TextFormatFlags.Left | TextFormatFlags.VerticalCenter);
        using (var f = new Font("Segoe UI", Z(11), FontStyle.Bold, GraphicsUnit.Pixel)) TextRenderer.DrawText(g, S("unofficial · ", "no oficial · ") + Core.Version, f, new Rectangle(Z(24), Z(86), Z(250), Z(18)), Color.White, TextFormatFlags.Left);
    }
    static void DrawTitle(Graphics g, string s, RectangleF r, float size) {   // white letters with a black edge, on the paint
        using (var p = new GraphicsPath()) using (var ff = new FontFamily("Impact")) {
            p.AddString(s, ff, 0, size, new PointF(r.X, r.Y), StringFormat.GenericTypographic);
            using (var pen = new Pen(Color.Black, size / 9f) { LineJoin = LineJoin.Round }) g.DrawPath(pen, p);
            using (var w = new SolidBrush(Color.FromArgb(250, 248, 240))) g.FillPath(w, p);
        }
    }
    public static void DrawFlag(Graphics g, Rectangle r, string c) {     // small preview of the chosen flag (the game gets the full picture from the mod)
        g.SmoothingMode = SmoothingMode.AntiAlias; Func<int, int, int, Brush> B = (a, b, d) => new SolidBrush(Color.FromArgb(a, b, d)); float x = r.X, y = r.Y, w = r.Width - 1, h = r.Height - 1;
        Action<Brush, float, float, float, float> F = (b, a1, b1, a2, b2) => { g.FillRectangle(b, x + a1 * w, y + b1 * h, (a2 - a1) * w, (b2 - b1) * h); b.Dispose(); };
        switch (c) {
            case "co": F(B(252, 209, 22), 0, 0, 1, .5f); F(B(0, 56, 147), 0, .5f, 1, .75f); F(B(206, 17, 38), 0, .75f, 1, 1); break;
            case "ar": F(B(116, 172, 223), 0, 0, 1, 1); F(B(255, 255, 255), 0, 1 / 3f, 1, 2 / 3f); using (var s = B(246, 180, 14)) g.FillEllipse(s, x + w / 2 - h * .1f, y + h / 2 - h * .1f, h * .2f, h * .2f); break;
            case "es": F(B(170, 21, 27), 0, 0, 1, 1); F(B(241, 191, 0), 0, .25f, 1, .75f); break;
            case "mx": F(B(0, 104, 71), 0, 0, 1 / 3f, 1); F(B(255, 255, 255), 1 / 3f, 0, 2 / 3f, 1); F(B(206, 17, 38), 2 / 3f, 0, 1, 1); using (var s = B(120, 80, 40)) g.FillEllipse(s, x + w / 2 - h * .13f, y + h / 2 - h * .13f, h * .26f, h * .26f); break;
            case "pe": F(B(217, 16, 35), 0, 0, 1, 1); F(B(255, 255, 255), 1 / 3f, 0, 2 / 3f, 1); break;
            default: for (int i = 0; i < 7; i++) F(B(i % 2 == 0 ? 178 : 255, i % 2 == 0 ? 34 : 255, i % 2 == 0 ? 52 : 255), 0, i / 7f, 1, (i + 1) / 7f); F(B(60, 59, 110), 0, 0, .42f, 4 / 7f); break;
        }
        using (var p = new Pen(Color.Black)) g.DrawRectangle(p, x, y, w, h);
    }
    string Dir { get { return (inGame.Checked ? game.Text : target.Text).Trim(); } }
    void Say(string s) { if (InvokeRequired) BeginInvoke((Action)(() => Say(s))); else log.AppendText(s + "\r\n"); }
    void Browse(TextBox t) { using (var d = new FolderBrowserDialog()) { d.SelectedPath = t.Text; if (d.ShowDialog(this) == DialogResult.OK) t.Text = d.SelectedPath; } }
    void State() {
        bool there = false; try { there = core.Installed(Dir); } catch (Exception x) { if (!(x is IOException || x is UnauthorizedAccessException || x is ArgumentException || x is NotSupportedException)) throw; }
        target.Enabled = b2.Enabled = desk.Enabled = steam.Enabled = copy.Checked && !busy; go.Text = there ? S("Update or repair", "Actualizar o reparar") : S("Install", "Instalar");
        foreach (Control c in new Control[] { go, close, game, b1, inGame, copy, saves, lang, flag }) c.Enabled = !busy; remove.Enabled = !busy && there; go.Invalidate(); remove.Invalidate();
    }
    void Work(Action a, string done) {
        busy = true; bar.Value = 0; State(); var w = new BackgroundWorker(); w.DoWork += delegate { a(); };
        w.RunWorkerCompleted += (s, e) => {
            busy = false; State(); if (e.Error == null) { Say(done); MessageBox.Show(this, done, Text, MessageBoxButtons.OK, MessageBoxIcon.Information); return; } Say(e.Error.Message);
            if (!(e.Error is UnauthorizedAccessException)) { MessageBox.Show(this, e.Error.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Warning); return; }
            if (MessageBox.Show(this, S("Windows does not allow writing in that folder. Start the setup again as administrator?", "Windows no deja escribir en esa carpeta. ¿Abrir otra vez el instalador como administrador?"), Text, MessageBoxButtons.YesNo, MessageBoxIcon.Warning) != DialogResult.Yes) return;
            try { Process.Start(new ProcessStartInfo(Application.ExecutablePath) { Verb = "runas" }); Close(); } catch (Win32Exception) { }
        };
        w.RunWorkerAsync();
    }
    void Install() {
        string g = game.Text.Trim(), t = target.Text.Trim(), fl = Core.Flags[Math.Max(0, flag.SelectedIndex)], la = T.Es ? "es" : "en"; bool sv = saves.Checked, dk = desk.Checked, st = steam.Checked;
        if (inGame.Checked) { Work(() => { core.InstallInGame(g, sv); core.WriteOptions(g, fl, la); }, S("Done. Press Play in Steam, then choose SPLIT SCREEN in the game's menu.", "Listo. Pulsa Jugar en Steam y elige 2 JUGADORES en el menú del juego.")); return; }
        if (st && core.SteamRunning() && MessageBox.Show(this, S("To add it to your library, Steam has to be closed (Steam > Exit). Close it now and press OK, or press Cancel to go back.", "Para añadirlo a tu biblioteca, Steam tiene que estar cerrado (Steam > Salir). Ciérralo ahora y pulsa Aceptar, o pulsa Cancelar para volver."), Text, MessageBoxButtons.OKCancel, MessageBoxIcon.Information) != DialogResult.OK) return;
        Work(() => { core.InstallCopy(g, t, sv); core.WriteOptions(t, fl, la); if (dk) core.DesktopLink(t); if (st) core.SteamLink(t, true); }, S("Done. Start it and choose SPLIT SCREEN in the game's menu.", "Listo. Ábrelo y elige 2 JUGADORES en el menú del juego."));
    }
    void Remove() {
        var d = Dir; bool cp = core.IsCopy(d); var r = MessageBox.Show(this, S("Keep the split screen saved games?", "¿Conservar las partidas de 2 jugadores?"), Text, MessageBoxButtons.YesNoCancel, MessageBoxIcon.Question); if (r == DialogResult.Cancel) return;
        Work(() => { core.Uninstall(d, r == DialogResult.No); if (cp) { core.RemoveDesktopLink(d); core.SteamLink(d, false); } }, S("Uninstalled.", "Desinstalado."));
    }
    [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool SetProcessDPIAware();
    [STAThread] static int Main(string[] a) {
        SetProcessDPIAware(); Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false);
        if (a.Length > 1 && a[0] == "/shot") { if (a.Length > 2) T.Es = a[2] == "es"; using (var u = new Ui()) { u.Show(); Application.DoEvents(); using (var b = new Bitmap(u.Width, u.Height)) { u.DrawToBitmap(b, new Rectangle(0, 0, u.Width, u.Height)); b.Save(a[1]); } } return 0; }
        if (a.Length > 0) return Cli(a); Application.Run(new Ui()); return 0;
    }
    // /install steam|copy, /uninstall, /game <dir>, /target <dir>, /saves, /steamlink, /deletesaves, /flag us|co|ar|es|mx|pe, /lang es|en, /log <file>. 0 = done, 1 = refused or failed.
    static int Cli(string[] a) {
        Func<string, string> arg = k => { int i = Array.IndexOf(a, k); return i >= 0 && i + 1 < a.Length ? a[i + 1] : null; }; Func<string, bool> has = k => a.Contains(k); var o = new List<string>(); var c = new Core(); c.Log = o.Add; int r = 0;
        try {
            var g = arg("/game") ?? c.FindGame(); var t = arg("/target") ?? Core.DefaultCopyDir(); var m = arg("/install"); o.Add("game: " + g);
            var fl = arg("/flag") ?? "us"; var la = arg("/lang") ?? "es"; if (Array.IndexOf(Core.Flags, fl) < 0 || (la != "es" && la != "en")) throw new Stop("bad /flag or /lang");
            if (m == "steam") { c.InstallInGame(g, has("/saves")); c.WriteOptions(g, fl, la); } else if (m == "copy") { c.InstallCopy(g, t, has("/saves")); c.WriteOptions(t, fl, la); if (has("/steamlink") && !c.SteamLink(t, true)) r = 1; }
            else if (has("/uninstall")) { var d = arg("/target") ?? g; bool cp = c.IsCopy(d); c.Uninstall(d, has("/deletesaves")); if (cp) { c.RemoveDesktopLink(d); c.SteamLink(d, false); } } else { o.Add("unknown command"); r = 1; }
        } catch (Exception x) { o.Add((x is Stop ? "STOP: " : "ERROR: ") + x.Message); r = 1; }
        if (arg("/log") != null) File.WriteAllLines(arg("/log"), o, new System.Text.UTF8Encoding(false)); return r;
    }
}
