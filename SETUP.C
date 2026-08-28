#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <conio.h>
#include <dos.h>
#include <direct.h>
#include "CONFIG.H"

#define INI_FILE "GAMES.INI"
#define BOOT_BEGIN "REM --- DOS GAME LAUNCHER START ---"
#define BOOT_END   "REM --- DOS GAME LAUNCHER END ---"

/* Keep this large structure off DOS's small runtime stack. */
static Config cfg;
static char launcher_dir[PATH_LEN];
static int original_start_on_boot;

static int same_text(const char *a, const char *b)
{
    while (*a && *b) {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == *b;
}

/* Add or remove only our marked section, leaving the rest of AUTOEXEC.BAT alone. */
static int update_autoexec(int enabled)
{
    FILE *in, *out;
    char autoexec[20], temporary[20], backup[20], line[256], check[256];
    char drive;
    int skipping = 0, had_autoexec;
    const char *comspec = getenv("COMSPEC");

    drive = (comspec && comspec[1] == ':') ? toupper(comspec[0]) : 'C';
    sprintf(autoexec, "%c:\\AUTOEXEC.BAT", drive);
    sprintf(temporary, "%c:\\DGLAUTO.$$$", drive);
    sprintf(backup, "%c:\\AUTOEXEC.DGL", drive);
    in = fopen(autoexec, "rt");
    had_autoexec = in != NULL;
    out = fopen(temporary, "wt");
    if (!out) { if (in) fclose(in); return 0; }

    if (in) {
        while (fgets(line, sizeof(line), in)) {
            strcpy(check, line); trim(check);
            if (same_text(check, BOOT_BEGIN)) { skipping = 1; continue; }
            if (skipping && same_text(check, BOOT_END)) { skipping = 0; continue; }
            if (!skipping) fputs(line, out);
        }
        fclose(in);
    }
    if (enabled) {
        char path_only[PATH_LEN];
        strcpy(path_only, launcher_dir);
        if (path_only[1] == ':') memmove(path_only, path_only + 2, strlen(path_only + 2) + 1);
        fprintf(out, "\n%s\n%c:\nCD %s\nCALL MENU.BAT\n%s\n",
                BOOT_BEGIN, toupper(launcher_dir[0]), path_only, BOOT_END);
    }
    if (fclose(out) != 0) { remove(temporary); return 0; }

    if (!enabled && !had_autoexec) {
        remove(temporary);
        return 1;
    }

    remove(backup);
    if (had_autoexec && rename(autoexec, backup) != 0) { remove(temporary); return 0; }
    if (rename(temporary, autoexec) != 0) {
        if (had_autoexec) rename(backup, autoexec);
        remove(temporary);
        return 0;
    }
    return 1;
}

#define MAX_BROWSER_ITEMS 128
#define BROWSER_ROWS 16

typedef struct {
    char name[13];
    int is_dir;
} BrowserItem;

static BrowserItem browser_items[MAX_BROWSER_ITEMS];

static int executable_name(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (!dot) return 0;
    return stricmp(dot, ".EXE") == 0 || stricmp(dot, ".COM") == 0;
}

static void swap_browser_items(BrowserItem *a, BrowserItem *b)
{
    BrowserItem t = *a; *a = *b; *b = t;
}

static int load_browser_items(void)
{
    struct find_t f;
    int count = 0, i, j;
    unsigned rc;
    rc = _dos_findfirst("*.*", _A_NORMAL | _A_RDONLY | _A_HIDDEN | _A_SYSTEM | _A_SUBDIR, &f);
    while (rc == 0 && count < MAX_BROWSER_ITEMS) {
        if (strcmp(f.name, ".") != 0 && strcmp(f.name, "..") != 0 &&
            ((f.attrib & _A_SUBDIR) || executable_name(f.name))) {
            strncpy(browser_items[count].name, f.name, 12);
            browser_items[count].name[12] = '\0';
            browser_items[count].is_dir = (f.attrib & _A_SUBDIR) != 0;
            count++;
        }
        rc = _dos_findnext(&f);
    }
    _dos_findclose(&f);
    for (i = 0; i < count - 1; i++) {
        for (j = i + 1; j < count; j++) {
            if (browser_items[j].is_dir > browser_items[i].is_dir ||
                (browser_items[j].is_dir == browser_items[i].is_dir &&
                 stricmp(browser_items[j].name, browser_items[i].name) < 0))
                swap_browser_items(&browser_items[i], &browser_items[j]);
        }
    }
    return count;
}

static void next_drive(void)
{
    int olddrive = _getdrive(), d;
    for (d = olddrive + 1; d <= olddrive + 26; d++) {
        int candidate = ((d - 1) % 26) + 1;
        if (_chdrive(candidate) == 0) return;
    }
    _chdrive(olddrive);
}

static void default_label(Game *g)
{
    char *dot;
    if (stricmp(g->label, "New Game") != 0 && g->label[0]) return;
    strncpy(g->label, g->exe, LABEL_LEN - 1); g->label[LABEL_LEN - 1] = '\0';
    dot = strrchr(g->label, '.'); if (dot) *dot = '\0';
}

static int browse_executable(Game *g)
{
    char original[PATH_LEN], chosen[PATH_LEN];
    int original_drive, count, selected, top, key, ext, i;
    int accepted = 0;
    original_drive = _getdrive();
    if (!_getcwd(original, sizeof(original))) strcpy(original, "\\");
    if (g->path[0]) {
        if (g->path[1] == ':') _chdrive(toupper(g->path[0]) - 'A' + 1);
        chdir(g->path);
    }
    selected = 0; top = 0;
    for (;;) {
        count = load_browser_items();
        if (selected >= count) selected = count ? count - 1 : 0;
        if (selected < top) top = selected;
        if (selected >= top + BROWSER_ROWS) top = selected - BROWSER_ROWS + 1;
        system("cls");
        if (!_getcwd(chosen, sizeof(chosen))) strcpy(chosen, "?");
        printf("SELECT A GAME PROGRAM\n=====================\n%s\n\n", chosen);
        printf("  [..] Parent directory\n");
        for (i = top; i < count && i < top + BROWSER_ROWS; i++)
            printf("%c %-12s %s\n", i == selected ? '>' : ' ',
                   browser_items[i].name, browser_items[i].is_dir ? "<DIR>" : "");
        if (!count) printf("  (No directories or EXE/COM files here)\n");
        printf("\nARROWS Move  ENTER Open/Select  BACKSPACE Parent  F2 Next Drive  ESC Cancel");
        key = getch();
        if (key == 0 || key == 224) {
            ext = getch();
            if (ext == 72 && selected > 0) selected--;
            else if (ext == 80 && selected + 1 < count) selected++;
            else if (ext == 73) { selected -= BROWSER_ROWS; if (selected < 0) selected = 0; }
            else if (ext == 81) { selected += BROWSER_ROWS; if (selected >= count) selected = count - 1; }
            else if (ext == 60) { next_drive(); selected = top = 0; }
        } else if (key == 8) {
            chdir(".."); selected = top = 0;
        } else if (key == 13 && count > 0) {
            if (browser_items[selected].is_dir) {
                chdir(browser_items[selected].name); selected = top = 0;
            } else {
                if (_getcwd(g->path, PATH_LEN)) {
                    strncpy(g->exe, browser_items[selected].name, EXE_LEN - 1);
                    g->exe[EXE_LEN - 1] = '\0';
                    default_label(g); accepted = 1; break;
                }
            }
        } else if (key == 27) break;
    }
    _chdrive(original_drive); chdir(original);
    return accepted;
}

static void read_line(const char *prompt, char *value, int size)
{
    char line[160];
    printf("%s [%s]: ", prompt, value);
    if (fgets(line, sizeof(line), stdin)) {
        trim(line);
        if (line[0]) { strncpy(value, line, size - 1); value[size - 1] = '\0'; }
    }
}

static int read_number(const char *prompt, int oldvalue, int low, int high)
{
    char line[20]; int n;
    printf("%s [%d]: ", prompt, oldvalue);
    if (!fgets(line, sizeof(line), stdin) || !line[0] || line[0] == '\n') return oldvalue;
    n = atoi(line); return (n >= low && n <= high) ? n : oldvalue;
}

static void list_games(const Config *cfg)
{
    int i;
    printf("\n  #  Label                           Executable\n");
    printf(" --- ------------------------------- --------------------\n");
    for (i = 0; i < cfg->count; i++)
        printf(" %3d %-31s %s\n", i + 1, cfg->games[i].label, cfg->games[i].exe);
    if (!cfg->count) printf("     (no games configured)\n");
}

static void edit_game(Game *g)
{
    int key;
    printf("\nB Browse for EXE/COM  M Enter paths manually  ESC Keep current\nChoice: ");
    key = toupper(getch()); printf("%c\n", key);
    if (key == 'B') {
        if (browse_executable(g)) printf("Selected %s\\%s\n", g->path, g->exe);
    } else if (key == 'M') {
        read_line("Working directory", g->path, PATH_LEN);
        read_line("Executable", g->exe, EXE_LEN);
    }
    read_line("Display label", g->label, LABEL_LEN);
    read_line("Arguments", g->args, ARGS_LEN);
}

static int choose_game(const Config *cfg)
{
    int n;
    if (!cfg->count) return -1;
    n = read_number("Game number", 1, 1, cfg->count);
    return n - 1;
}

static void settings(Config *cfg)
{
    read_line("Screen title", cfg->title, TITLE_LEN);
    read_line("BGI driver path", cfg->bgi_path, PATH_LEN);
    printf("Tile rows and columns are calculated automatically.\n");
    cfg->allow_exit = read_number("Allow Escape to exit (0/1)", cfg->allow_exit, 0, 1);
    cfg->music = read_number("Enable AdLib menu music (0/1)", cfg->music, 0, 1);
    read_line("External IMF music file", cfg->music_file, PATH_LEN);
    cfg->music_rate = read_number("IMF playback rate (560 or 700)", cfg->music_rate, 560, 700);
    if (cfg->music_rate != 700) cfg->music_rate = 560;
    cfg->saver_minutes = read_number("Screen saver delay in minutes (0 disables)",
                                     cfg->saver_minutes, 0, 60);
    cfg->start_on_boot = read_number("Start launcher when DOS boots (0/1)",
                                     cfg->start_on_boot, 0, 1);
}

int main(void)
{
    char line[20]; int choice, n, i, changed = 0;
    if (!_getcwd(launcher_dir, sizeof(launcher_dir))) strcpy(launcher_dir, "C:\\LAUNCHER");
    if (!config_load(INI_FILE, &cfg)) config_defaults(&cfg);
    original_start_on_boot = cfg.start_on_boot;
    for (;;) {
        system("cls");
        printf("486 GAME LAUNCHER SETUP\n=======================\n");
        list_games(&cfg);
        printf("\n1 Add  2 Edit  3 Delete  4 Move Up  5 Move Down\n");
        printf("6 Launcher Settings  7 Save and Exit  8 Exit Without Saving\n\nChoice: ");
        if (!fgets(line, sizeof(line), stdin)) break;
        choice = atoi(line);
        if (choice == 1 && cfg.count < MAX_GAMES) {
            Game *g = &cfg.games[cfg.count];
            memset(g, 0, sizeof(*g));
            strcpy(g->label, "New Game"); strcpy(g->path, "C:\\GAMES"); strcpy(g->exe, "GAME.EXE");
            edit_game(g); cfg.count++; changed = 1;
        } else if (choice == 2) {
            n = choose_game(&cfg); if (n >= 0) { edit_game(&cfg.games[n]); changed = 1; }
        } else if (choice == 3) {
            n = choose_game(&cfg);
            if (n >= 0) {
                printf("Delete %s? (Y/N): ", cfg.games[n].label);
                if (toupper(getch()) == 'Y') {
                    for (i = n; i < cfg.count - 1; i++) cfg.games[i] = cfg.games[i + 1];
                    cfg.count--; changed = 1;
                }
            }
        } else if (choice == 4) {
            n = choose_game(&cfg);
            if (n > 0) { Game t = cfg.games[n - 1]; cfg.games[n - 1] = cfg.games[n]; cfg.games[n] = t; changed = 1; }
        } else if (choice == 5) {
            n = choose_game(&cfg);
            if (n >= 0 && n < cfg.count - 1) { Game t = cfg.games[n + 1]; cfg.games[n + 1] = cfg.games[n]; cfg.games[n] = t; changed = 1; }
        } else if (choice == 6) { settings(&cfg); changed = 1; }
        else if (choice == 7) {
            if (config_save(INI_FILE, &cfg)) {
                printf("Saved %s.\n", INI_FILE);
                if ((cfg.start_on_boot || cfg.start_on_boot != original_start_on_boot) &&
                    !update_autoexec(cfg.start_on_boot)) {
                    printf("Could not update AUTOEXEC.BAT. Your game settings were saved.\nPress a key.");
                    getch();
                }
                return 0;
            }
            printf("Could not save %s. Press a key.\n", INI_FILE); getch();
        } else if (choice == 8) {
            if (!changed) return 0;
            printf("Discard changes? (Y/N): "); if (toupper(getch()) == 'Y') return 0;
        }
    }
    return 0;
}
