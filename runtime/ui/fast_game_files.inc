// fast_launcher.mm (inside its namespace): the game files of the start screen - choosing them (an .nsp dump, unpacked
// with the user's own prod.keys by hactool, or a folder that already has exefs and romfs), checking that they are a
// supported FAST RMX, and remembering the choice in <data root>/fast_game_path.txt (line 1 game folder, line 2 keys,
// line 3 the game file last unpacked, line 4 the update file applied over it, if any).
enum { G_NONE, G_BAD, G_WRONG, G_OK };
int g_game_state = G_NONE;
std::string g_game_msg = "No game selected", g_keys;
// An update .nsp (FAST RMX 1.2 / 1.3: user 2026-12-08, "add support for any other versions"): applied over the base
// game when the game file is unpacked. Its RomFS is a patch of the base one, so it needs the base .nsp / .xci too.
std::string g_update;

enum { PICK_FOLDER = 1, PICK_NSP, PICK_KEYS, PICK_UPDATE };
std::mutex g_pick_mu;
std::string g_pick;
int g_pick_kind;

enum { IMP_IDLE, IMP_RUNNING, IMP_DONE, IMP_FAILED };
std::atomic<int> g_import_state{IMP_IDLE};
std::mutex g_import_mu;
std::string g_import_msg, g_import_out, g_last_file;  // g_last_file: the game file last picked (unpacked again with an update)
std::thread g_import_thread;

// The game code (runtime/gamelib.h): no release holds it. It is built once on this machine from the chosen game
// files (runtime/gamebuild.c: the bundled generator and compiler), into the game folder, a few minutes.
enum { BLD_IDLE, BLD_RUNNING, BLD_FAILED };
std::atomic<int> g_build_state{BLD_IDLE};
std::atomic<int> g_build_pct{0};
std::atomic<bool> g_build_cancel{false};
std::mutex g_build_mu;
std::string g_build_step, g_build_why, g_build_root;  // (g_build_mu) g_build_root: the folder the last build was for
std::thread g_build_thread;
bool g_code_ready;  // the game code for g_root is there (checked when the folder changes and when a build ends)

void code_check() { g_code_ready = g_game_state == G_OK && gamelib_present(g_root.c_str()); }
void build_progress_cb(double f, const char *step) {
    g_build_pct = (int)(f * 100);
    std::lock_guard<std::mutex> l(g_build_mu);
    g_build_step = step ? step : "";
}
bool build_cancelled_cb(void) { return g_build_cancel.load(); }
// Compiles at once: every logical core. One compile of the game code takes ~150 MB (measured: 12 at once ~1.8 GB), so
// the old limit of one per GB of RAM (12 on a 16 GB PC with 16 threads) left cores idle; 3 per GB keeps a margin.
int build_jobs() {
    int cores = SDL_GetNumLogicalCPUCores(), ram_gb = SDL_GetSystemRAM() / 1024, by_ram = (ram_gb - 2) * 3;
    int j = cores < by_ram ? cores : by_ram;
    return j < 1 ? 1 : j > 64 ? 64 : j;
}
// Time left of the game code build (user 2026-12-08: an estimate). The last build's time on this PC (the cache
// folder's build_seconds.txt), else a guess from the cores; once a quarter is done, blended with the rate so far. It
// counts down smoothly instead of jumping with each file.
std::atomic<Uint64> g_build_t0{0};  // (now_ms() when the build started; 0: none running)
Uint64 now_ms() {  // (not SDL_GetTicks: 0 before SDL_Init, as in --prepare)
    return (Uint64)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() + 1;
}
std::string build_seconds_path() { return std::string(rt_data_root()) + "/cache/build_seconds.txt"; }
double build_seconds_saved() {
    double s = 0;
    if (FILE *f = fopen(build_seconds_path().c_str(), "rb")) {
        if (fscanf(f, "%lf", &s) != 1) s = 0;
        fclose(f);
    }
    return s > 5 && s < 7200 ? s : 0;
}
void build_seconds_save() {
    Uint64 t0 = g_build_t0.exchange(0);
    if (!t0) return;
    std::string d = std::string(rt_data_root()) + "/cache";
    SDL_CreateDirectory(d.c_str());
    if (FILE *f = fopen(build_seconds_path().c_str(), "wb")) fprintf(f, "%.0f\n", (now_ms() - t0) / 1000.0), fclose(f);
}
std::string build_eta(double f) {
    static Uint64 seen_t0, last;
    static double shown, saved;
    static std::string text;
    Uint64 t0 = g_build_t0, now = now_ms();
    if (!t0) return "";
    if (t0 != seen_t0) seen_t0 = t0, last = 0, saved = build_seconds_saved();
    if (last && now - last < 250) return text;  // (several callers a frame: one estimate)
    double el = (now - t0) / 1000.0;
    double guess = (saved > 0 ? saved : 10 + 1100.0 / build_jobs()) - el;
    double rate = f > 0.25 && f < 1 ? el * (1 - f) / f : -1;
    double rem = rate < 0 ? guess : f < 0.6 && guess > 0 ? 0.5 * guess + 0.5 * rate : rate;
    if (!last) shown = rem;
    else shown -= (now - last) / 1000.0, shown += (rem - shown) * 0.1;
    last = now;
    int s = ((int)shown + 9) / 10 * 10;
    char b[48];
    if (shown < 8) snprintf(b, sizeof b, "almost done");
    else if (s < 60) snprintf(b, sizeof b, "about %d s left", s);
    else snprintf(b, sizeof b, "about %d min %02d s left", s / 60, s % 60);
    return text = b;
}
void build_run(std::string root) {
    GameBuildOpts o = {build_progress_cb, build_jobs(), build_cancelled_cb};
    char why[256] = "";
    bool ok = gamebuild_run(root.c_str(), &o, why, sizeof why);
    fprintf(stderr, "[launcher] game code: %s%s (%.0f s)\n", ok ? "built" : "failed: ", ok ? "" : why, (now_ms() - g_build_t0) / 1000.0);
    if (ok) build_seconds_save();
    else g_build_t0 = 0;
    { std::lock_guard<std::mutex> l(g_build_mu); g_build_why = ok ? "" : why; }
    g_build_state = ok ? BLD_IDLE : BLD_FAILED;
}
void build_start() {
    if (g_build_state == BLD_RUNNING) return;
    if (g_build_thread.joinable()) g_build_thread.join();
    g_build_cancel = false;
    g_build_pct = 0;
    { std::lock_guard<std::mutex> l(g_build_mu); g_build_step = "Starting"; g_build_why.clear(); g_build_root = g_root; }
    g_build_state = BLD_RUNNING;
    g_build_t0 = now_ms();
    g_build_thread = std::thread(build_run, g_root);
}
// the window closes: a running build stops (its finished parts are kept and reused)
void build_stop() {
    g_build_cancel = true;
    if (g_build_thread.joinable()) g_build_thread.join();
}

namespace fs = std::filesystem;
fs::path u8p(const std::string &s) { return fs::u8path(s); }
std::string slashes(std::string s) { for (char &c : s) if (c == '\\') c = '/'; return s; }
bool is_file(const std::string &p) { std::error_code ec; return fs::is_regular_file(u8p(p), ec); }
bool is_folder(const std::string &p) { std::error_code ec; return fs::is_directory(u8p(p), ec); }

std::string game_path_file() { return std::string(rt_data_root()) + "/fast_game_path.txt"; }
void game_path_save() {
    if (FILE *f = fopen(game_path_file().c_str(), "wb")) {
        fprintf(f, "%s\n%s\n%s\n%s\n", g_root.c_str(), g_keys.c_str(), g_last_file.c_str(), g_update.c_str());
        fclose(f);
    }
}
// (also the game file and update chosen before, into g_last_file and g_update)
void game_path_load(std::string *game, std::string *keys) {
    FILE *f = fopen(game_path_file().c_str(), "rb");
    if (!f) return;
    char line[2048];
    std::string *to[4] = {game, keys, &g_last_file, &g_update};
    for (int i = 0; i < 4 && fgets(line, sizeof line, f); i++) {
        line[strcspn(line, "\r\n")] = 0;
        *to[i] = line;
    }
    fclose(f);
}

// The marker setup leaves in the folder it unpacked into: "2" from v0.2.9 on. Up to v0.2.8 an update was applied
// with hactool's --baseromfs, which damaged most files and stopped partway (issue #3), and those folders have no
// marker. A folder of the update unpacked by such a version (an update recorded, the updated program, no marker) is
// unpacked again from the same files. An updated game the player extracted themselves (no update recorded) is not.
const char *const UNPACK_MARKER = "/unpacked.txt";
bool update_unpack_stale(const GameVersion *gv) {
    if (g_update.empty() || !gv || strcmp(gv->key, "fast_other")) return false;
    int v = 0;
    std::ifstream f(u8p(g_root + UNPACK_MARKER));
    if (!(f >> v)) v = 0;
    return v < 2;
}

void check_game() {
    g_code_ready = false;
    bool m = is_file(g_root + "/exefs/main"), r = is_folder(g_root + "/romfs");
    if (g_root.empty() || (!m && !r)) { g_game_state = G_NONE; g_game_msg = "No game selected"; return; }
    if (!m || !r) { g_game_state = G_BAD; g_game_msg = "Incomplete (exefs/main or romfs missing)"; return; }
    const GameVersion *gv = game_version_of(g_root.c_str());
    if (!gv || strncmp(gv->key, "fast_", 5)) { g_game_state = G_WRONG; g_game_msg = "Not FAST RMX"; return; }
    if (update_unpack_stale(gv)) {  // (game_files_poll unpacks it again)
        g_game_state = G_BAD;
        g_game_msg = "The update was unpacked wrongly by an older version: it needs unpacking again";
        return;
    }
    g_game_state = G_OK;
    g_game_msg = std::string("Verified - ") + gv->label;
    code_check();
}

void set_game_folder(std::string p) {
    p = slashes(p);
    while (!p.empty() && p.back() == '/') p.pop_back();
    if (!is_file(p + "/exefs/main") && is_file(p + "/extracted/exefs/main")) p += "/extracted";  // (its parent was picked)
    g_root = p;
    check_game();
    if (g_game_state == G_OK) game_path_save();
}

void SDLCALL pick_done(void *kind, const char *const *list, int) {
    if (!list || !list[0]) return;  // (cancelled, or an error)
    std::lock_guard<std::mutex> l(g_pick_mu);
    g_pick = list[0];
    g_pick_kind = (int)(intptr_t)kind;
}

void import_say(const std::string &s) { std::lock_guard<std::mutex> l(g_import_mu); g_import_msg = s; }
std::string import_msg() { std::lock_guard<std::mutex> l(g_import_mu); return g_import_msg; }

#ifdef _WIN32
std::wstring widen(const std::string &s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, NULL, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}
// runs a command line without a console window; true: it exited with 0. home: if not empty, the program's HOME
// (hactool's title.keys is read from $HOME/.switch), everything else in the environment kept.
bool run_hidden(const std::string &cmd, const std::string &home = "") {
    std::wstring w = widen(cmd), env;
    if (!home.empty()) {
        if (wchar_t *block = GetEnvironmentStringsW()) {
            for (const wchar_t *e = block; *e; e += wcslen(e) + 1)
                if (_wcsnicmp(e, L"HOME=", 5)) env.append(e).push_back(L'\0');
            FreeEnvironmentStringsW(block);
        }
        env.append(L"HOME=" + widen(home)).push_back(L'\0');
        env.push_back(L'\0');
    }
    STARTUPINFOW si = {};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(NULL, &w[0], NULL, NULL, FALSE, CREATE_NO_WINDOW | (env.empty() ? 0 : CREATE_UNICODE_ENVIRONMENT),
                        env.empty() ? NULL : &env[0], NULL, &si, &pi))
        return false;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code == 0;
}
FILE *fopen_u8(const std::string &p, const wchar_t *mode) { return _wfopen(widen(p).c_str(), mode); }

std::string find_hactool() {
    char p[1100];
    if (rt_resource("hactool.exe", "tools/hactool/hactool.exe", p, sizeof p)) return p;
    const char *e = getenv("LARECOMP_HACTOOL");
    return e && is_file(e) ? e : "";
}
std::string find_keys() {
    if (!g_keys.empty() && is_file(g_keys)) return g_keys;
    std::vector<std::string> c = {std::string(rt_data_root()) + "/prod.keys"};
    if (const char *a = getenv("APPDATA"))
        for (const char *d : {"eden/keys", "Ryujinx/system", "yuzu/keys", "suyu/keys", "sudachi/keys", "citron/keys"})
            c.push_back(std::string(a) + "/" + d + "/prod.keys");
    if (const char *h = getenv("USERPROFILE")) c.push_back(std::string(h) + "/.switch/prod.keys");
    for (const std::string &k : c) if (is_file(k)) return slashes(k);
    return "";
}

// The .nca and .tik files of an NSP (a PFS0 container) into dir; false: not an NSP, or a write failed
bool nsp_unpack(const std::string &nsp, const std::string &dir, std::vector<std::string> *ncas, std::string *tik) {
    FILE *f = fopen_u8(nsp, L"rb");
    if (!f) return false;
    struct { char magic[4]; uint32_t n, strsize, pad; } h;
    bool ok = fread(&h, sizeof h, 1, f) == 1 && !memcmp(h.magic, "PFS0", 4) && h.n > 0 && h.n < 4096 && h.strsize < (1u << 20);
    struct Ent { uint64_t off, size; uint32_t name, pad; };
    std::vector<Ent> ents(ok ? h.n : 0);
    std::vector<char> names(ok ? h.strsize + 1 : 1, 0);
    ok = ok && fread(ents.data(), sizeof(Ent), h.n, f) == h.n && fread(names.data(), 1, h.strsize, f) == h.strsize;
    uint64_t base = ok ? 0x10 + (uint64_t)h.n * 0x18 + h.strsize : 0;
    std::vector<char> buf(8 << 20);
    for (uint32_t i = 0; ok && i < h.n; i++) {
        if (ents[i].name >= h.strsize) { ok = false; break; }
        std::string name = names.data() + ents[i].name;
        bool nca = name.size() > 4 && name.compare(name.size() - 4, 4, ".nca") == 0 && name.find("cnmt") == std::string::npos;
        bool tk = name.size() > 4 && name.compare(name.size() - 4, 4, ".tik") == 0;
        if ((!nca && !tk) || name.find_first_of("/\\:") != std::string::npos) continue;
        std::string out = dir + "/" + name;
        FILE *o = fopen_u8(out, L"wb");
        if (!o || _fseeki64(f, (long long)(base + ents[i].off), SEEK_SET)) { if (o) fclose(o); ok = false; break; }
        for (uint64_t left = ents[i].size; ok && left;) {
            size_t n = (size_t)(left < buf.size() ? left : buf.size());
            ok = fread(buf.data(), 1, n, f) == n && fwrite(buf.data(), 1, n, o) == n;
            left -= n;
        }
        fclose(o);
        if (nca) ncas->push_back(out); else *tik = out;
    }
    fclose(f);
    return ok && !ncas->empty();
}

// the title key in a ticket (16 bytes at 0x180), as hex; "" if none
std::string ticket_key(const std::string &tik) {
    std::string tk;
    if (!tik.empty())
        if (FILE *t = fopen_u8(tik, L"rb")) {
            unsigned char k[16];
            if (!fseek(t, 0x180, SEEK_SET) && fread(k, 1, 16, t) == 16) {
                char hex[33];
                for (int i = 0; i < 16; i++) snprintf(hex + i * 2, 3, "%02x", k[i]);
                tk = hex;
            }
            fclose(t);
        }
    return tk;
}
// <home>/.switch/title.keys with each ticket's rights ID (16 bytes at 0x2a0) and title key; false if none was written
bool write_title_keys(const std::string &home, const std::vector<std::string> &tiks) {
    std::string lines;
    for (const std::string &tik : tiks) {
        std::string tk = ticket_key(tik), rid;
        if (tk.empty()) continue;
        if (FILE *t = fopen_u8(tik, L"rb")) {
            unsigned char r[16];
            if (!fseek(t, 0x2a0, SEEK_SET) && fread(r, 1, 16, t) == 16) {
                char hex[33];
                for (int i = 0; i < 16; i++) snprintf(hex + i * 2, 3, "%02x", r[i]);
                rid = hex;
            }
            fclose(t);
        }
        if (!rid.empty()) lines += rid + " = " + tk + "\n";
    }
    if (lines.empty()) return false;
    std::error_code ec;
    fs::create_directories(u8p(home + "/.switch"), ec);
    FILE *f = fopen_u8(home + "/.switch/title.keys", L"wb");
    if (!f) return false;
    bool ok = fwrite(lines.data(), 1, lines.size(), f) == lines.size();
    return fclose(f) == 0 && ok;
}
bool has_files(const std::string &dir) {
    std::error_code ec;
    return is_folder(dir) && fs::directory_iterator(u8p(dir), ec) != fs::directory_iterator();
}
void by_size(std::vector<std::string> &v) {  // (largest first: the program)
    std::sort(v.begin(), v.end(), [&](const std::string &a, const std::string &b) {
        std::error_code e1, e2;
        return fs::file_size(u8p(a), e1) > fs::file_size(u8p(b), e2);
    });
}

void import_nsp(std::string nsp) {
    std::error_code ec;
    std::string tool = find_hactool(), keys = find_keys();
    if (tool.empty()) { import_say("hactool.exe is missing beside the program"); g_import_state = IMP_FAILED; return; }
    if (keys.empty()) { import_say("prod.keys not found - select your keys file"); g_import_state = IMP_FAILED; return; }
    std::string out = slashes(std::string(rt_data_root())) + "/extracted", tmp = out + "/nsp_tmp";
    fs::remove_all(u8p(tmp), ec);
    fs::create_directories(u8p(tmp), ec);
    import_say("Unpacking the game file...");
    std::vector<std::string> ncas;
    std::string tik, tk;
    bool xci = false;  // (a cartridge dump: "HEAD" at 0x100; its secure partition holds the .nca files, no ticket)
    if (FILE *x = fopen_u8(nsp, L"rb")) {
        char m[4] = {};
        xci = !_fseeki64(x, 0x100, SEEK_SET) && fread(m, 1, 4, x) == 4 && !memcmp(m, "HEAD", 4);
        fclose(x);
    }
    if (xci) {
        run_hidden("\"" + tool + "\" -k \"" + keys + "\" -t xci \"--securedir=" + tmp + "\" \"" + nsp + "\"");
        for (const auto &e : fs::directory_iterator(u8p(tmp), ec)) {
            std::string name = e.path().filename().u8string();
            if (name.size() > 4 && name.compare(name.size() - 4, 4, ".nca") == 0 && name.find("cnmt") == std::string::npos)
                ncas.push_back(tmp + "/" + name);
        }
    }
    if (xci ? ncas.empty() : !nsp_unpack(nsp, tmp, &ncas, &tik)) {
        fs::remove_all(u8p(tmp), ec);
        import_say(xci ? "Could not read that .xci with these keys" : "That file is not a readable .nsp or .xci");
        g_import_state = IMP_FAILED;
        return;
    }
    tk = ticket_key(tik);
    by_size(ncas);
    // With an update: the base RomFS as one image (the update's RomFS is a patch over it), then the update's program
    // over it into exefs and romfs.
    std::string upd = g_update, base_romfs = tmp + "/base.romfs";
    bool with_upd = !upd.empty() && is_file(upd);
    import_say("Decrypting and extracting the game (about a minute)...");
    fs::remove_all(u8p(out + "/exefs"), ec);
    fs::remove_all(u8p(out + "/romfs"), ec);
    std::string base_nca;  // (the base game's program, read again under the update)
    for (const std::string &nca : ncas) {  // (the program is the largest one: the others have no exefs)
        std::string cmd = "\"" + tool + "\" -k \"" + keys + "\"" + (tk.empty() ? "" : " --titlekey=" + tk) + " \"--exefsdir=" + out +
                          "/exefs\" " + (with_upd ? "\"--romfs=" + base_romfs + "\"" : "\"--romfsdir=" + out + "/romfs\"") + " \"" + nca + "\"";
        run_hidden(cmd);
        if (is_file(out + "/exefs/main")) { base_nca = nca; break; }
    }
    if (is_file(out + "/exefs/main") && !(with_upd ? is_file(base_romfs) : has_files(out + "/romfs"))) {
        // a program with no RomFS of its own: an update picked as the game file
        fs::remove_all(u8p(tmp), ec);
        fs::remove_all(u8p(out + "/exefs"), ec);
        fs::remove_all(u8p(out + "/romfs"), ec);
        import_say("That file is an update. Select it with Add update, and the base game (1.0.0) as the game file");
        g_import_state = IMP_FAILED;
        return;
    }
    if (is_file(out + "/exefs/main") && with_upd) {
        import_say("Applying the update...");
        std::string ut = out + "/update_tmp", utik;
        std::vector<std::string> uncas;
        fs::remove_all(u8p(ut), ec);
        fs::create_directories(u8p(ut), ec);
        bool read = nsp_unpack(upd, ut, &uncas, &utik);
        std::string utk = ticket_key(utik);
        by_size(uncas);
        fs::remove_all(u8p(out + "/exefs"), ec);
        fs::remove_all(u8p(out + "/romfs"), ec);
        // The update's RomFS is read through the base game's program NCA (--basenca), not the base RomFS image:
        // hactool's --baseromfs reads that image at the wrong offsets, so most files came out as garbage and it
        // stopped partway at tracks/0_7.w3d (2921 of 3015 files: the endless loading screen of issue #3). The two
        // NCAs have different title keys and hactool's --titlekey would be used for both, so they go in a
        // title.keys of its own (hactool reads $HOME/.switch/title.keys).
        bool keyed = write_title_keys(ut, {tik, utik});
        bool applied = false;
        for (const std::string &nca : uncas) {
            std::string cmd = "\"" + tool + "\" -k \"" + keys + "\"" + (keyed || utk.empty() ? "" : " --titlekey=" + utk) +
                              " \"--basenca=" + base_nca + "\" \"--exefsdir=" + out + "/exefs\" \"--romfsdir=" + out + "/romfs\" \"" + nca + "\"";
            applied = run_hidden(cmd, keyed ? ut : "");
            if (is_file(out + "/exefs/main") && has_files(out + "/romfs")) break;
        }
        fs::remove_all(u8p(ut), ec);
        if (!read || !applied || !is_file(out + "/exefs/main") || !has_files(out + "/romfs")) {
            fs::remove_all(u8p(tmp), ec);
            fs::remove_all(u8p(out + "/exefs"), ec);
            fs::remove_all(u8p(out + "/romfs"), ec);
            import_say(read ? "Could not apply the update file (is it FAST RMX's update?)" : "The update file is not a readable .nsp");
            g_import_state = IMP_FAILED;
            return;
        }
    }
    fs::remove_all(u8p(tmp), ec);
    if (!is_file(out + "/exefs/main") || !has_files(out + "/romfs")) {
        import_say("Could not decrypt the game file with these keys");
        g_import_state = IMP_FAILED;
        return;
    }
    if (FILE *m = fopen_u8(out + UNPACK_MARKER, L"wb")) fputs("2\n", m), fclose(m);  // (update_unpack_stale)
    { std::lock_guard<std::mutex> l(g_import_mu); g_import_out = out; g_import_msg = "Done"; }
    g_import_state = IMP_DONE;
}
#else
void import_nsp(std::string) { import_say("Game files are only unpacked in the Windows build - select an extracted folder"); g_import_state = IMP_FAILED; }
#endif

void import_start(const std::string &nsp) {
    if (g_import_state == IMP_RUNNING) return;
    if (g_import_thread.joinable()) g_import_thread.join();
    g_import_state = IMP_RUNNING;
    import_say("Starting...");
    g_import_thread = std::thread(import_nsp, nsp);
}

// once per frame: a dialog's answer, a finished import
void game_files_poll() {
    std::string pick;
    int kind = 0;
    { std::lock_guard<std::mutex> l(g_pick_mu); pick.swap(g_pick); kind = g_pick_kind; g_pick_kind = 0; }
    if (!pick.empty() && g_import_state != IMP_RUNNING) {
        if (kind == PICK_FOLDER) set_game_folder(pick), g_import_state = IMP_IDLE;
        else if (kind == PICK_NSP) g_last_file = slashes(pick), import_start(g_last_file);
        else if (kind == PICK_UPDATE) {  // (unpacked again with it, if the game file is known)
            g_update = slashes(pick);
            game_path_save();
            if (!g_last_file.empty() && is_file(g_last_file)) import_start(g_last_file);
            else g_import_state = IMP_IDLE, import_say("");
        }
        else if (kind == PICK_KEYS) {  // (the keys were what was missing: the same game file again, now with them)
            g_keys = slashes(pick); game_path_save(); g_import_state = IMP_IDLE; import_say("");
            if (!g_last_file.empty()) import_start(g_last_file);
        }
    }
    // An update unpacked wrongly by an older version (update_unpack_stale): once, from the game and update files
    // recorded at the time, or the player is asked to add them again if they have moved.
    static bool restaled;
    if (!restaled && g_game_state == G_BAD && g_import_state == IMP_IDLE && update_unpack_stale(game_version_of(g_root.c_str()))) {
        restaled = true;
        if (!g_last_file.empty() && is_file(g_last_file) && is_file(g_update)) import_start(g_last_file);
        else g_game_msg = "The update was unpacked wrongly by an older version: select your game file and add the update again";
    }
    static int was_building;
    int bs = g_build_state;
    if (was_building == BLD_RUNNING && bs != BLD_RUNNING) code_check();  // (a build ended)
    was_building = bs;
    if (g_game_state == G_OK && !g_code_ready && bs != BLD_RUNNING && g_import_state != IMP_RUNNING && gamebuild_available()) {
        std::string last;
        { std::lock_guard<std::mutex> l(g_build_mu); last = g_build_root; }
        if (bs == BLD_IDLE || last != g_root) build_start();  // (after a failure: only by the Retry button, or for another folder)
    }
    if (g_import_state == IMP_DONE) {
        if (g_import_thread.joinable()) g_import_thread.join();
        std::string out;
        { std::lock_guard<std::mutex> l(g_import_mu); out = g_import_out; }
        set_game_folder(out);
        g_import_state = IMP_IDLE;
    }
}

const SDL_DialogFileFilter k_game_f[] = {{"Switch game file (*.nsp, *.xci)", "nsp;xci"}}, k_key_f[] = {{"Keys file (*.keys)", "keys"}},
                           k_upd_f[] = {{"Switch update file (*.nsp)", "nsp"}};
void pick_game_file(SDL_Window *win) { SDL_ShowOpenFileDialog(pick_done, (void *)(intptr_t)PICK_NSP, win, k_game_f, 1, NULL, false); }
void pick_game_folder(SDL_Window *win) { SDL_ShowOpenFolderDialog(pick_done, (void *)(intptr_t)PICK_FOLDER, win, g_root.empty() ? NULL : g_root.c_str(), false); }
void pick_keys(SDL_Window *win) { SDL_ShowOpenFileDialog(pick_done, (void *)(intptr_t)PICK_KEYS, win, k_key_f, 1, NULL, false); }
void pick_update(SDL_Window *win) { SDL_ShowOpenFileDialog(pick_done, (void *)(intptr_t)PICK_UPDATE, win, k_upd_f, 1, NULL, false); }
std::string file_name(const std::string &p) { size_t k = p.find_last_of('/'); return k == std::string::npos ? p : p.substr(k + 1); }

// the rows of the PLAY page
void rows_game_files(SDL_Window *win, float cw) {
    const ImU32 good = IM_COL32(110, 230, 150, 255), bad = IM_COL32(255, 110, 110, 255), busy = IM_COL32(255, 200, 90, 255);
    int imp = g_import_state;
    if (imp == IMP_RUNNING) info_row("Game", import_msg().c_str(), busy);
    else if (imp == IMP_FAILED) info_row("Game", import_msg().c_str(), bad);
    else info_row("Game", g_game_msg.c_str(), g_game_state == G_OK ? good : bad);
    if (!g_root.empty() && imp != IMP_RUNNING) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushFont(F_small);
        ImGui::PushStyleColor(ImGuiCol_Text, C_DIM);
        ImGui::SetCursorScreenPos(ImVec2(p.x + 14 * S, p.y + 4 * S));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + cw - 28 * S);
        ImGui::TextUnformatted(g_root.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(0, 6 * S));
    }
    if (g_game_state == G_OK && imp != IMP_RUNNING) {
        int bs = g_build_state;
        std::string step, why;
        { std::lock_guard<std::mutex> l(g_build_mu); step = g_build_step; why = g_build_why; }
        char line[400];
        if (bs == BLD_RUNNING) {
            snprintf(line, sizeof line, "Building %d%% - %s (%s)", g_build_pct.load(), step.c_str(), build_eta(g_build_pct.load() / 100.0).c_str());
            info_row("Game code", line, busy);
            ImVec2 p = ImGui::GetCursorScreenPos();
            float bw = cw - 28 * S;
            ImDrawList *dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(ImVec2(p.x + 14 * S, p.y + 2 * S), ImVec2(p.x + 14 * S + bw, p.y + 8 * S), IM_COL32(255, 255, 255, 30));
            dl->AddRectFilled(ImVec2(p.x + 14 * S, p.y + 2 * S), ImVec2(p.x + 14 * S + bw * g_build_pct.load() / 100.0f, p.y + 8 * S), IM_COL32(255, 20, 120, 255));
            ImGui::Dummy(ImVec2(0, 14 * S));
            g_hint = "One-time step: the game's program is rebuilt for this PC from your own game files. It takes a few minutes and is kept afterwards.";
            return;
        }
        if (g_code_ready) info_row("Game code", "Ready", good);
        else if (bs == BLD_FAILED) {
            info_row("Game code", why.empty() ? "Build failed" : why.c_str(), bad);
            if (button_row("Build again", "Try the one-time build of the game code again. The log file beside the program has the details.", "Retry")) build_start();
        } else if (!gamebuild_available()) info_row("Game code", "Builder missing from this copy", bad);
    }
    if (imp == IMP_RUNNING) return;
    if (button_row("Game file  (.nsp / .xci)", "Pick your own FAST RMX dump: an .nsp or .xci file. It is unpacked with your prod.keys into the data folder (about 1.7 GB).", "Select game file")) pick_game_file(win);
    if (button_row("Extracted folder", "Pick a folder that already holds the extracted game (exefs and romfs).", "Select folder")) pick_game_folder(win);
    std::string uh = "Optional: FAST RMX's update (.nsp, version 1.2 or 1.3: Time Attack and six more tracks). It is applied over the base game file, which is unpacked again.";
    if (!g_update.empty()) uh += " Now: " + file_name(g_update);
    if (button_row("Game update  (.nsp)", uh.c_str(), g_update.empty() ? "Add update" : "Change update")) pick_update(win);
    if (!g_update.empty() && button_row("Remove update", "Unpack the game file again without the update (base game 1.0.0).", "Remove")) {
        g_update.clear();
        game_path_save();
        if (!g_last_file.empty() && is_file(g_last_file)) import_start(g_last_file);
    }
}

// First-time setup: a box over the whole start screen while the game is not ready to play. Nothing behind it can be
// used until both steps are done (user 2026-12-08). Step 1 the player's game file, step 2 unpacking it and building
// the game code, with one progress bar.
void setup_popup(SDL_Window *win, bool ready) {
    const char *id = "##setup";
    if (ready) return;
    if (!ImGui::IsPopupOpen(id)) ImGui::OpenPopup(id);
    ImVec2 ds = ImGui::GetIO().DisplaySize, sz(1060 * S, 640 * S);
    ImGui::SetNextWindowPos(ImVec2((ds.x - sz.x) * 0.5f, (ds.y - sz.y) * 0.5f));
    ImGui::SetNextWindowSize(sz);
    ImGui::PushStyleColor(ImGuiCol_PopupBg, IM_COL32(16, 17, 24, 255));
    ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, IM_COL32(0, 0, 0, 190));
    ImGui::PushStyleColor(ImGuiCol_Border, C_ACC);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 2.0f);
    bool open = ImGui::BeginPopupModal(id, NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    if (!open) return;
    const ImU32 good = IM_COL32(110, 230, 150, 255), bad = IM_COL32(255, 110, 110, 255), busy = IM_COL32(255, 200, 90, 255);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetWindowPos();
    float x = p.x + 50 * S, W = sz.x - 100 * S, y = p.y + 34 * S;
    int imp = g_import_state, bs = g_build_state;
    bool have = g_game_state == G_OK, working = imp == IMP_RUNNING || bs == BLD_RUNNING;
    std::string step, why;
    { std::lock_guard<std::mutex> l(g_build_mu); step = g_build_step; why = g_build_why; }
    text(F_nav, C_TEXT, ImVec2(x, y), "FIRST-TIME SETUP");
    text(F_small, C_DIM, ImVec2(x, y + 44 * S), "Two steps, done once. After that the game starts straight away.");
    y += 96 * S;
    auto head = [&](int n, const char *title, const char *state, ImU32 scol, bool active) {
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + 46 * S, y + 46 * S), active ? C_ACC : IM_COL32(255, 255, 255, 28));
        char num[4];
        snprintf(num, sizeof num, "%d", n);
        text(F_nav, IM_COL32(255, 255, 255, active ? 255 : 150), ImVec2(x + (46 * S - text_w(F_nav, num)) * 0.5f, y + (46 * S - F_nav->FontSize) * 0.5f), num);
        text(F_small, C_DIM, ImVec2(x + 64 * S, y - 2 * S), n == 1 ? "STEP 1" : "STEP 2");
        text(F_body, active ? C_TEXT : IM_COL32(190, 194, 205, 255), ImVec2(x + 64 * S, y + 20 * S), title);
        text(F_body, scol, ImVec2(x + W - text_w(F_body, state), y + 10 * S), state);
        y += 62 * S;
    };
    // step 1
    bool s1 = !have && imp != IMP_RUNNING;
    head(1, "Select your game file", have || imp == IMP_RUNNING ? "Selected" : "Waiting for you", have || imp == IMP_RUNNING ? good : busy, s1);
    text(F_small, C_DIM, ImVec2(x + 64 * S, y), "Your own FAST RMX dump:  .nsp  or  .xci  file, or an extracted folder. Have its update? Add it first.");
    y += 34 * S;
    if (working) ImGui::BeginDisabled();
    if (s1 ? pink_button("gf", "SELECT GAME FILE", F_body, ImVec2(x + 64 * S, y), ImVec2(330 * S, 54 * S)) : flat_button("Change game file", ImVec2(x + 64 * S, y + 2 * S), ImVec2(330 * S, 50 * S))) pick_game_file(win);
    if (flat_button("Select folder", ImVec2(x + 410 * S, y + 2 * S), ImVec2(220 * S, 50 * S))) pick_game_folder(win);
    bool need_keys = imp == IMP_FAILED && import_msg().find("keys") != std::string::npos;
    if (need_keys && flat_button("Select prod.keys", ImVec2(x + 646 * S, y + 2 * S), ImVec2(250 * S, 50 * S))) pick_keys(win);
    if (!need_keys && flat_button(g_update.empty() ? "Add update" : "Change update", ImVec2(x + 646 * S, y + 2 * S), ImVec2(250 * S, 50 * S))) pick_update(win);
    if (working) ImGui::EndDisabled();
    y += 66 * S;
    std::string note = imp == IMP_FAILED ? import_msg() : g_game_state == G_BAD || g_game_state == G_WRONG ? g_game_msg : "";
    if (need_keys) note += ". It is the keys file dumped from your own console.";
    if (!note.empty()) text(F_small, bad, ImVec2(x + 64 * S, y), note.c_str());
    else if (!g_update.empty()) text(F_small, C_DIM, ImVec2(x + 64 * S, y), ("Update: " + file_name(g_update) + "  (applied over the game file)").c_str());
    y += 46 * S;
    dl->AddLine(ImVec2(x, y), ImVec2(x + W, y), C_LINE);
    y += 26 * S;
    // step 2
    bool s2 = imp == IMP_RUNNING || have;
    bool failed = have && !working && (bs == BLD_FAILED || !gamebuild_available());
    int pct = imp == IMP_RUNNING ? 3 + (int)(SDL_GetTicks() / 900 % 10) : bs == BLD_RUNNING ? 15 + g_build_pct.load() * 85 / 100 : 0;
    char st[24] = "After step 1";
    if (working) snprintf(st, sizeof st, "%d%%", pct);
    else if (failed) snprintf(st, sizeof st, "Failed");
    head(2, "Prepare the game for this PC", st, failed ? bad : working ? busy : C_DIM, s2);
    text(F_small, C_DIM, ImVec2(x + 64 * S, y), "Unpacks your file and builds the game's program on this PC. About 1 to 3 minutes, only once.");
    y += 40 * S;
    float bx = x + 64 * S, bw = W - 64 * S;
    dl->AddRectFilled(ImVec2(bx, y), ImVec2(bx + bw, y + 16 * S), IM_COL32(255, 255, 255, 30));
    if (working) dl->AddRectFilled(ImVec2(bx, y), ImVec2(bx + bw * pct / 100.0f, y + 16 * S), C_ACC);
    y += 30 * S;
    std::string line = imp == IMP_RUNNING ? import_msg() : bs == BLD_RUNNING ? step + "   -   " + build_eta(g_build_pct.load() / 100.0) : failed ? (!gamebuild_available() ? std::string("The builder is missing from this copy. Download the release again.") : why.empty() ? std::string("The build failed") : why) : "";
    text(F_small, failed ? bad : C_TEXT, ImVec2(bx, y), line.c_str());
    if (failed && gamebuild_available() && flat_button("Try again", ImVec2(x + W - 200 * S, y + 30 * S), ImVec2(200 * S, 50 * S))) build_start();
    if (working) text(F_small, C_DIM, ImVec2(bx, p.y + sz.y - 50 * S), "Please keep this window open. You can keep using your PC meanwhile.");
    ImGui::EndPopup();
}
