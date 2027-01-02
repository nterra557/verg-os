/* Bash loadable builtin: shows the rest of a predicted command in grey after
   the cursor. The text is painted just before readline waits for a key and
   wiped when the key arrives. rl_redisplay_function has to stay as it is:
   readline treats the terminal as a dumb one when it is replaced.

   Looking at what worked, at the folder and at packages, files and branches
   comes from AnduinOS's anduinos-bash-guess-command, with the kind permission
   of Anduin, who makes it. */
#define _GNU_SOURCE
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <poll.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

typedef int cmd_fn(int, int);
typedef struct { char *line, *timestamp; void *data; } HIST_ENTRY;
typedef struct word_desc { char *word; int flags; } WORD_DESC;
typedef struct word_list { struct word_list *next; WORD_DESC *word; } WORD_LIST;
struct builtin { char *name; int (*fn)(WORD_LIST *); int flags;
                 char *const *long_doc; const char *short_doc; char *handle; };

extern int (*rl_getc_function)(FILE *);
extern void (*rl_deprep_term_function)(void);
extern cmd_fn *rl_last_func, rl_complete, rl_forward_char, rl_end_of_line;
extern void *rl_attempted_completion_function;
extern char *rl_line_buffer;
extern int rl_point, rl_end, rl_visible_prompt_length, history_length, _rl_last_c_pos;
extern unsigned long rl_readline_state;
extern FILE *rl_outstream;
extern HIST_ENTRY **history_list(void);
extern int rl_insert_text(const char *);
extern int rl_add_defun(const char *, cmd_fn *, int);
extern int rl_bind_keyseq(const char *, cmd_fn *);
extern cmd_fn *rl_function_of_keyseq(const char *, void *, int *);
extern void rl_get_screen_size(int *, int *);
extern int last_command_exit_value;
extern void *find_alias(char *), *find_function(const char *);
extern void *builtin_address(char *);
extern int find_reserved_word(char *);
extern char *find_user_command(const char *);
extern char *get_string_value(const char *);

/* Searches, a numeric argument, a macro and completion. */
#define BUSY (0x80 | 0x100 | 0x200 | 0x400 | 0x800 | 0x4000)
#define MIDKEY 0x40

static int (*old_getc)(FILE *);
static void (*old_deprep)(void);
static cmd_fn *old_tab;
static char **common, colour[32] = "90";
static int shown, bound, ncommon;

static int usable(const char *s) {
    for (; *s; s++) if ((unsigned char)*s < 32 || *s == 127) return 0;
    return 1;
}

static const char *rest_of(const char *cand) {
    return !strncmp(cand, rl_line_buffer, rl_end) && cand[rl_end] && usable(cand)
        ? cand + rl_end : NULL;
}

/* What has been run in this terminal, newest last. Nothing is written down:
   it goes when the terminal closes. */
#define RAN 300
static struct ran { char *line; char *dir; int worked; } ran[RAN];
static int nran;

static HIST_ENTRY *newest(void) {
    HIST_ENTRY **h = history_list();
    return h && history_length > 0 ? h[history_length - 1] : NULL;
}

static void forget(void) {
    for (int i = 0; i < nran; i++) { free(ran[i].line); free(ran[i].dir); }
    nran = 0;
}

static void remember(const char *line, int status) {
    HIST_ENTRY *last = newest();
    if (!last) { forget(); return; }
    /* Only what bash itself keeps, so a line HISTCONTROL or HISTIGNORE
       leaves out is not kept here either. Above 128 it was stopped, by
       Ctrl+C more often than not, which says nothing about the command. */
    if (strcmp(last->line, line) || status > 128) return;
    char dir[PATH_MAX];
    if (!getcwd(dir, sizeof dir)) return;
    int worked = !status;
    for (int i = 0; i < nran; i++)
        if (!strcmp(ran[i].line, line)) worked |= ran[i].worked;
    if (nran == RAN) {
        free(ran[0].line); free(ran[0].dir);
        memmove(ran, ran + 1, --nran * sizeof *ran);
    }
    ran[nran++] = (struct ran){strdup(line), strdup(dir), worked};
}

/* A line that failed and never worked is a mistake. One in the history more
   than once is a habit, such as make while the code does not compile. */
static int mistake(const char *line) {
    int seen = 0, times = 0;
    for (int i = 0; i < nran; i++)
        if (!strcmp(ran[i].line, line)) { if (ran[i].worked) return 0; seen = 1; }
    if (!seen) return 0;
    HIST_ENTRY **h = history_list();
    for (int i = 0; h && i < history_length; i++)
        if (h[i] && !strcmp(h[i]->line, line) && ++times > 1) return 0;
    return 1;
}

static int kept(const char *line) {
    HIST_ENTRY **h = history_list();
    for (int i = h ? history_length - 1 : -1; i >= 0; i--)
        if (h[i] && !strcmp(h[i]->line, line)) return 1;
    return 0;
}

/* Folders on other computers can take seconds to answer, or never do, so
   they are told apart by name alone and left out. */
static char **far;
static int nfar;

static void find_far(void) {
    static time_t when;
    time_t now = time(NULL);
    if (when && now - when < 10) return;
    when = now;
    while (nfar) free(far[--nfar]);
    FILE *f = fopen("/proc/self/mounts", "r");
    if (!f) return;
    char *line = NULL; size_t cap = 0;
    while (getline(&line, &cap, f) > 0) {
        char at[PATH_MAX], type[64];
        if (sscanf(line, "%*s %4095s %63s", at, type) != 2) continue;
        if (strncmp(type, "nfs", 3) && strncmp(type, "fuse", 4) && strncmp(type, "smb", 3)
            && strcmp(type, "cifs") && strcmp(type, "autofs") && strcmp(type, "9p")
            && strcmp(type, "ceph") && strcmp(type, "davfs")) continue;
        char **m = realloc(far, (nfar + 1) * sizeof *m);
        if (!m) break;
        far = m;
        far[nfar++] = strdup(at);
    }
    free(line); fclose(f);
}

/* The full path of a word, or 0 when it is far away or not worth asking. */
static int place(const char *word, char *out) {
    char dir[PATH_MAX];
    const char *home;
    int n;
    if (*word == '/') n = snprintf(out, PATH_MAX, "%s", word);
    else if (*word == '~') {
        if ((word[1] && word[1] != '/') || !(home = get_string_value("HOME"))) return 0;
        n = snprintf(out, PATH_MAX, "%s%s", home, word + 1);
    } else {
        if (!getcwd(dir, sizeof dir)) return 0;
        n = snprintf(out, PATH_MAX, "%s/%s", dir, word);
    }
    if (n < 0 || n >= PATH_MAX) return 0;
    find_far();
    for (int i = 0; i < nfar; i++) {
        size_t l = strlen(far[i]);
        if (!strncmp(out, far[i], l) && (out[l] == '/' || !out[l] || l == 1)) return 0;
    }
    return 1;
}

/* Letters that mean nothing to the shell. */
static int plain(const char *s, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char c = s[i];
        if (c >= 128 || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
            || strchr("/._-+@%,:=", c)) continue;
        if (c == '~' && !i) continue;
        return 0;
    }
    return 1;
}

/* The words of the command being typed: after the last ; & or |, without
   sudo or VAR=value in front. Lines with quotes and the like give none. */
#define WORDS 32
static int split(const char *line, size_t len, char *buf, char **word) {
    if (len >= PATH_MAX) return 0;
    memcpy(buf, line, len); buf[len] = 0;
    char *from = buf;
    for (char *p = buf; *p; p++) if (strchr(";&|", *p)) from = p + 1;
    int n = 0;
    for (char *p = from; ; ) {
        while (*p == ' ') *p++ = 0;
        if (n == WORDS) return 0;
        word[n++] = p;
        while (*p && *p != ' ') p++;
        if (!*p) break;
    }
    int skip = 0;
    while (skip < n - 1 && (!strcmp(word[skip], "sudo")
           || (*word[skip] != '-' && strchr(word[skip], '=')))) skip++;
    memmove(word, word + skip, (n - skip) * sizeof *word);
    n -= skip;
    for (int i = 0; i < n; i++) if (!plain(word[i], strlen(word[i]))) return 0;
    return n;
}

static int one_of(const char *s, const char *list) {
    size_t n = strlen(s);
    for (const char *p = list; n && (p = strstr(p, s)); p += n)
        if ((p == list || p[-1] == ' ') && (!p[n] || p[n] == ' ')) return 1;
    return 0;
}

#define FOLDERS "cd pushd rmdir"
#define FILES "ls cat less more head tail nano vim vi nvim micro code source . bash sh python3 python " \
              "node cp mv chmod chown file stat du wc diff tar unzip xdg-open"

/* Whether bash would find the command a line starts with. */
static int exists(const char *line) {
    static struct { char *name; int is; } known[64];
    static int nknown;
    static time_t when;
    time_t now = time(NULL);
    char buf[PATH_MAX], *word[WORDS], full[PATH_MAX];
    /* Installing something makes its name real, so answers do not last. */
    if (now - when > 5) { while (nknown) free(known[--nknown].name); when = now; }
    size_t len = strcspn(line, ";&|");
    if (!split(line, len, buf, word) || !*word[0]) return 1;
    char *name = word[0];
    if (*name == '-') return 1;
    if (strchr(name, '/')) return !place(name, full) || !access(full, X_OK);
    for (int i = 0; i < nknown; i++) if (!strcmp(known[i].name, name)) return known[i].is;
    char *path = NULL;
    int is = find_alias(name) || find_function(name) || builtin_address(name)
        || find_reserved_word(name) >= 0 || (path = find_user_command(name));
    free(path);
    if (nknown < 64) { known[nknown].name = strdup(name); known[nknown++].is = is; }
    return is;
}

/* cd or cat of something that is not here leads nowhere. */
static int leads(const char *line) {
    char buf[PATH_MAX], *word[WORDS], full[PATH_MAX];
    if (line[strcspn(line, ";&|")]) return 1;
    int n = split(line, strlen(line), buf, word);
    if (n < 2 || !(one_of(word[0], FOLDERS) || one_of(word[0], FILES))) return 1;
    if (one_of(word[0], "chmod chown tar bash sh python python3 node")) return 1;
    int i = 1;
    while (i < n && *word[i] == '-') i++;
    return i == n || !*word[i] || strchr(word[i], ':') || !place(word[i], full) || !access(full, F_OK);
}

static int good(const char *line) { return exists(line) && !mistake(line) && leads(line); }

static char found[PATH_MAX];

/* The rest of a name, unless it is all there already. */
static const char *add(const char *name, const char *typed, const char *end) {
    snprintf(found, sizeof found, "%s%s", name + strlen(typed), end);
    return *found && usable(found) ? found : NULL;
}

/* Packages worth having, the most used first (data/popular-packages). */
static char **package, *list_file;
static int npackage, chosen;

static void read_packages(void) {
    FILE *f = list_file ? fopen(list_file, "r") : NULL;
    free(list_file); list_file = NULL;
    if (!f) return;
    char *line = NULL; size_t cap = 0; ssize_t n;
    while ((n = getline(&line, &cap, f)) > 0) {
        if (line[n - 1] == '\n') line[--n] = 0;
        if (!strcmp(line, "#")) chosen = npackage;
        if (!n || *line == '#') continue;
        char **m = realloc(package, (npackage + 1) * sizeof *m);
        if (!m) break;
        package = m;
        package[npackage++] = strdup(line);
    }
    free(line); fclose(f);
}

static int installed(const char *name) {
    char path[300];
    snprintf(path, sizeof path, "/var/lib/dpkg/info/%s.list", name);
    if (!access(path, F_OK)) return 1;
    snprintf(path, sizeof path, "/var/lib/dpkg/info/%s:amd64.list", name);
    return !access(path, F_OK);
}

static const char *find_package(char **word, int n) {
    int i = 1;
    while (i < n - 1 && *word[i] == '-') i++;
    const char *typed = word[n - 1];
    if (i >= n - 1 || !*typed || *typed == '-' || strchr(typed, '/')) return NULL;
    int removing = one_of(word[i], "remove purge");
    if (!removing && strcmp(word[i], "install")) return NULL;
    read_packages();
    /* Only programs people choose are offered for removal, never a part the
       system stands on. */
    for (int k = 0; k < (removing ? chosen : npackage); k++) {
        if (strncmp(package[k], typed, strlen(typed)) || installed(package[k]) != removing) continue;
        int twice = 0;
        for (int w = i + 1; w < n - 1; w++) twice |= !strcmp(word[w], package[k]);
        if (!twice) return add(package[k], typed, "");
    }
    return NULL;
}

/* The one file or folder that starts with what is typed, or as much as all
   of them share. */
#define MOST 4096
static const char *find_file(const char *typed, int folders) {
    const char *slash = strrchr(typed, '/'), *name = slash ? slash + 1 : typed;
    size_t len = strlen(name);
    char dir[PATH_MAX], full[PATH_MAX], both[NAME_MAX + 1] = "";
    if (!len || !strcmp(name, ".") || !strcmp(name, "..") || *typed == '-') return NULL;
    snprintf(dir, sizeof dir, "%.*s", slash ? (int)(slash - typed) + 1 : 1, slash ? typed : ".");
    if (!place(dir, full)) return NULL;
    DIR *d = opendir(full);
    if (!d) return NULL;
    int n = 0, seen = 0, folder = 0;
    for (struct dirent *e; (e = readdir(d)); ) {
        if (++seen > MOST) { n = 0; break; }
        if (strncmp(e->d_name, name, len) || (*e->d_name == '.' && *name != '.')
            || !strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        struct stat st;
        int is = e->d_type == DT_DIR;
        if (e->d_type == DT_LNK || e->d_type == DT_UNKNOWN)
            is = !fstatat(dirfd(d), e->d_name, &st, 0) && S_ISDIR(st.st_mode);
        if (folders && !is) continue;
        /* A name that would need quoting is left to Tab. */
        if (!plain(e->d_name, strlen(e->d_name))) { n = 0; break; }
        if (!n++) { strcpy(both, e->d_name); folder = is; }
        else for (size_t i = 0; ; i++) if (both[i] != e->d_name[i] || !both[i]) { both[i] = 0; break; }
    }
    closedir(d);
    if (!n) return NULL;
    /* Never half a letter. */
    if (n > 1) for (size_t l = strlen(both); l && (both[l - 1] & 0x80); l--) both[l - 1] = 0;
    return strlen(both) < len ? NULL : add(both, name, n == 1 && folder ? "/" : "");
}

struct branch { char name[256]; time_t when; };

static void newer(struct branch *best, const char *name, const char *typed, const char *not, time_t when) {
    if (strncmp(name, typed, strlen(typed)) || !strcmp(name, not) || strlen(name) > 255
        || !plain(name, strlen(name)) || (*best->name && when <= best->when)) return;
    strcpy(best->name, name); best->when = when;
}

static void loose(const char *dir, const char *under, const char *typed, const char *not,
                  struct branch *best, int *left) {
    DIR *d = opendir(dir);
    if (!d) return;
    for (struct dirent *e; (e = readdir(d)) && (*left)-- > 0; ) {
        char path[PATH_MAX], name[512];
        struct stat st;
        if (*e->d_name == '.' || strlen(under) + strlen(e->d_name) > 254) continue;
        if (snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= PATH_MAX || stat(path, &st)) continue;
        snprintf(name, sizeof name, "%s%s", under, e->d_name);
        if (S_ISDIR(st.st_mode)) { strcat(name, "/"); loose(path, name, typed, not, best, left); }
        else newer(best, name, typed, not, st.st_mtime);
    }
    closedir(d);
}

static int first_line(const char *path, char *out, size_t size) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    int ok = fgets(out, size, f) != NULL;
    fclose(f);
    if (ok) out[strcspn(out, "\n")] = 0;
    return ok;
}

/* The branch last worked on that starts with what is typed. Git's own files
   say, so git is not started. */
static const char *find_branch(char **word, int n) {
    char at[PATH_MAX], git[PATH_MAX + 32], path[PATH_MAX + 64], line[PATH_MAX], now[256] = "";
    struct stat st;
    const char *typed = word[n - 1], *what = word[1];
    int sending = n == 4 && one_of(what, "push pull") && !strcmp(word[2], "origin");
    if (!sending && !(n == 3 && one_of(what, "switch checkout merge rebase"))
        && !(n == 4 && !strcmp(what, "branch") && one_of(word[2], "-d -D"))) return NULL;
    if (*typed == '-' || (!*typed && !sending) || !place(".", at)) return NULL;
    at[strlen(at) - 2] = 0;
    for (;;) {
        snprintf(git, sizeof git, "%s/.git", at);
        if (!stat(git, &st)) break;
        char *up = strrchr(at, '/');
        if (!up) return NULL;
        *up = 0;
    }
    if (!S_ISDIR(st.st_mode)) {
        /* A worktree: a file that says where the rest is. */
        if (!first_line(git, line, sizeof line) || strncmp(line, "gitdir: /", 9)) return NULL;
        snprintf(git, sizeof git, "%s", line + 8);
    }
    snprintf(path, sizeof path, "%s/HEAD", git);
    if (first_line(path, line, sizeof line) && !strncmp(line, "ref: refs/heads/", 16))
        snprintf(now, sizeof now, "%s", line + 16);
    if (sending) return *now && plain(now, strlen(now)) && !strncmp(now, typed, strlen(typed)) ? add(now, typed, "") : NULL;
    snprintf(path, sizeof path, "%s/commondir", git);
    if (first_line(path, line, sizeof line)) {
        snprintf(path, sizeof path, "%s/%s", *line == '/' ? "" : git, line);
        snprintf(git, sizeof git, "%s", path);
    }
    struct branch best = {"", 0};
    int left = 2000;
    snprintf(path, sizeof path, "%s/packed-refs", git);
    FILE *f = fopen(path, "r");
    for (int k = 0; f && k < 20000 && fgets(line, sizeof line, f); k++) {
        char *ref = strstr(line, " refs/heads/");
        line[strcspn(line, "\n")] = 0;
        if (ref) newer(&best, ref + 12, typed, now, 0);
    }
    if (f) fclose(f);
    snprintf(path, sizeof path, "%s/refs/heads", git);
    loose(path, "", typed, now, &best, &left);
    return *best.name ? add(best.name, typed, "") : NULL;
}

/* Names that are really there: packages, branches, files. */
static const char *find_name(void) {
    char buf[PATH_MAX], *word[WORDS];
    int n = split(rl_line_buffer, rl_end, buf, word);
    if (n < 2) return NULL;
    if (one_of(word[0], "apt apt-get")) return find_package(word, n);
    if (!strcmp(word[0], "git")) return find_branch(word, n);
    int folders = one_of(word[0], FOLDERS);
    return folders || one_of(word[0], FILES) ? find_file(word[n - 1], folders) : NULL;
}

/* What worked in this folder, then the newest in the history that can still
   work, then names that are there, then common commands. */
static const char *look(void) {
    HIST_ENTRY **h = history_list();
    const char *r;
    char dir[PATH_MAX];
    if (getcwd(dir, sizeof dir))
        for (int i = nran - 1; i >= 0; i--)
            if (!strcmp(ran[i].dir, dir) && (r = rest_of(ran[i].line)) && good(ran[i].line)
                && kept(ran[i].line)) return r;
    int tries = 0;
    for (int i = h ? history_length - 1 : -1; i >= 0 && tries < 50; i--)
        if (h[i] && (r = rest_of(h[i]->line))) {
            /* The same line over and over needs asking about once. */
            if (i < history_length - 1 && h[i + 1] && !strcmp(h[i]->line, h[i + 1]->line)) continue;
            if (good(h[i]->line)) return r;
            tries++;
        }
    if ((r = find_name())) return r;
    for (int i = 0; i < ncommon; i++)
        if ((r = rest_of(common[i]))) return r;
    return NULL;
}

static const char *find(void) {
    /* read -e clears the completion function; answers to a script's question
       must not bring up old commands. */
    if (!rl_attempted_completion_function || (rl_readline_state & BUSY)
        || !rl_end || rl_point != rl_end) return NULL;
    return look();
}

static void draw(const char *s) {
    int rows, cols, width = 0;
    const char *p = s;
    mbstate_t st = {0};
    rl_get_screen_size(&rows, &cols);
    /* Stops one short of the edge, so the terminal never wraps the line. */
    int column = _rl_last_c_pos;
    /* Outside UTF-8 that counts the prompt's colour codes as well. */
    if (MB_CUR_MAX == 1 && cols > 0) column = (rl_visible_prompt_length + rl_end) % cols;
    int room = cols - column - 1;
    while (*p) {
        wchar_t w;
        size_t n = mbrtowc(&w, p, MB_CUR_MAX, &st);
        if (n == 0 || n > 16) break;
        int c = wcwidth(w);
        if (c < 0 || width + c > room) break;
        width += c; p += n;
    }
    if (!width) return;
    fprintf(rl_outstream, "\033[%sm%.*s\033[39m\033[%dD", colour, (int)(p - s), s, width);
    fflush(rl_outstream);
    shown = 1;
}

static void wipe(void) {
    if (shown) { fputs("\033[K", rl_outstream); shown = 0; }
}

/* The line that was entered, until its result is known at the next prompt. */
static char *entered;

/* Ctrl+C never comes back through getc_hook, but it does come here. */
static void deprep(void) {
    wipe();
    free(entered);
    entered = rl_attempted_completion_function && *rl_line_buffer ? strdup(rl_line_buffer) : NULL;
    fflush(rl_outstream);
    if (old_deprep) old_deprep();
}

static int accept(void) {
    const char *s = find();
    if (!s) return 0;
    rl_insert_text(s);
    return 1;
}

static int tab(int n, int k) {
    if (accept()) return 0;
    /* Completion lists the choices when the last key was completion too. */
    if (rl_last_func == tab) rl_last_func = old_tab;
    return old_tab(n, k);
}
static int right(int n, int k) { return accept() ? 0 : rl_forward_char(n, k); }
static int end(int n, int k) { return accept() ? 0 : rl_end_of_line(n, k); }

static void bind_all(const char *const *keys, cmd_fn *from, cmd_fn *to) {
    for (; *keys; keys++)
        if (rl_function_of_keyseq(*keys, NULL, NULL) == from) rl_bind_keyseq(*keys, to);
}

static int getc_hook(FILE *f) {
    /* The first key is read after inputrc, so a user's own keys are known. */
    if (!bound) {
        bound = 1;
        old_tab = rl_function_of_keyseq("\t", NULL, NULL);
        if (old_tab) rl_bind_keyseq("\\t", tab); else old_tab = rl_complete;
        bind_all((const char *const[]){"\033[C", "\033OC", NULL}, rl_forward_char, right);
        bind_all((const char *const[]){"\033[F", "\033OF", "\005", NULL}, rl_end_of_line, end);
    }
    if (entered && rl_attempted_completion_function) {
        remember(entered, last_command_exit_value);
        free(entered); entered = NULL;
    }
    /* With more keys waiting, the line on screen may be behind the buffer. */
    struct pollfd p = {fileno(f), POLLIN, 0};
    const char *s = rl_readline_state & MIDKEY ? NULL : find();
    if (s && poll(&p, 1, 0) == 0) draw(s);
    int c = old_getc(f);
    wipe();
    return c;
}

static int run(WORD_LIST *l) {
    if (!l) { fputs("usage: predict FILE [COLOUR [PACKAGES]]\n", stderr); return 2; }
    if (l->next) {
        const char *c = l->next->word->word;
        if (strlen(c) < sizeof colour && !c[strspn(c, "0123456789;")]) strcpy(colour, c);
        if (l->next->next) { free(list_file); list_file = strdup(l->next->next->word->word); }
    }
    FILE *f = fopen(l->word->word, "r");
    if (!f) { perror(l->word->word); return 1; }
    char *line = NULL; size_t cap = 0; ssize_t n;
    while ((n = getline(&line, &cap, f)) > 0) {
        if (line[n - 1] == '\n') line[--n] = 0;
        if (!n || *line == '#') continue;
        char **m = realloc(common, (ncommon + 1) * sizeof *m);
        if (!m) break;
        common = m;
        common[ncommon++] = strdup(line);
    }
    free(line); fclose(f);
    return 0;
}

int predict_builtin_load(char *name) {
    (void)name;
    old_getc = rl_getc_function; rl_getc_function = getc_hook;
    old_deprep = rl_deprep_term_function; rl_deprep_term_function = deprep;
    rl_add_defun("predict-or-complete", tab, -1);
    return 1;
}

static char *doc[] = {"Load common commands to predict from FILE. COLOUR is the number of a",
                    "terminal colour, such as 90 or 38;2;128;128;128. PACKAGES lists",
                    "packages to offer after apt install.", NULL};
struct builtin predict_struct = {"predict", run, 1, doc, "predict FILE [COLOUR [PACKAGES]]", 0};
