#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include "CONFIG.H"

void trim(char *s)
{
    char *p;
    int n;
    p = s;
    while (*p && isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) s[--n] = '\0';
}

static void copy_value(char *dst, int size, const char *src)
{
    strncpy(dst, src, size - 1);
    dst[size - 1] = '\0';
}

static int same(const char *a, const char *b)
{
    while (*a && *b) {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == *b;
}

void config_defaults(Config *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    copy_value(cfg->title, TITLE_LEN, "GAME LIBRARY");
    copy_value(cfg->bgi_path, PATH_LEN, ".");
    cfg->columns = 3;
    cfg->rows = 3;
    cfg->allow_exit = 1;
    cfg->music = 1;
    copy_value(cfg->music_file, PATH_LEN, "MENU.MID");
    cfg->music_rate = 560;
    cfg->saver_minutes = 3;
    cfg->start_on_boot = 0;
}

int config_load(const char *filename, Config *cfg)
{
    FILE *fp;
    char line[256], section[32], *eq, *key, *value;
    int current;
    config_defaults(cfg);
    fp = fopen(filename, "rt");
    if (!fp) return 0;
    section[0] = '\0';
    current = -1;
    while (fgets(line, sizeof(line), fp)) {
        trim(line);
        if (!line[0] || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            char *end = strchr(line, ']');
            if (!end) continue;
            *end = '\0';
            copy_value(section, sizeof(section), line + 1);
            current = -1;
            if (!same(section, "Launcher") && cfg->count < MAX_GAMES) {
                current = cfg->count++;
                memset(&cfg->games[current], 0, sizeof(Game));
            }
            continue;
        }
        eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0'; key = line; value = eq + 1; trim(key); trim(value);
        if (same(section, "Launcher")) {
            if (same(key, "Title")) copy_value(cfg->title, TITLE_LEN, value);
            else if (same(key, "BgiPath")) copy_value(cfg->bgi_path, PATH_LEN, value);
            else if (same(key, "Columns")) cfg->columns = atoi(value);
            else if (same(key, "Rows")) cfg->rows = atoi(value);
            else if (same(key, "AllowExit")) cfg->allow_exit = same(value, "Yes") || same(value, "True") || atoi(value) != 0;
            else if (same(key, "Music")) cfg->music = same(value, "Yes") || same(value, "True") || atoi(value) != 0;
            else if (same(key, "MusicFile")) copy_value(cfg->music_file, PATH_LEN, value);
            else if (same(key, "MusicRate")) cfg->music_rate = atoi(value);
            else if (same(key, "ScreenSaverMinutes")) cfg->saver_minutes = atoi(value);
            else if (same(key, "StartOnBoot")) cfg->start_on_boot = same(value, "Yes") || same(value, "True") || atoi(value) != 0;
        } else if (current >= 0) {
            if (same(key, "Label")) copy_value(cfg->games[current].label, LABEL_LEN, value);
            else if (same(key, "Path")) copy_value(cfg->games[current].path, PATH_LEN, value);
            else if (same(key, "Exe")) copy_value(cfg->games[current].exe, EXE_LEN, value);
            else if (same(key, "Args")) copy_value(cfg->games[current].args, ARGS_LEN, value);
        }
    }
    fclose(fp);
    if (cfg->columns < 1 || cfg->columns > 6) cfg->columns = 3;
    if (cfg->rows < 1 || cfg->rows > 5) cfg->rows = 3;
    if (cfg->music_rate != 700) cfg->music_rate = 560;
    if (cfg->saver_minutes < 0 || cfg->saver_minutes > 60) cfg->saver_minutes = 3;
    return 1;
}

int config_save(const char *filename, const Config *cfg)
{
    FILE *fp;
    int i;
    fp = fopen(filename, "wt");
    if (!fp) return 0;
    fprintf(fp, "; 486 Game Launcher configuration\n\n[Launcher]\n");
    fprintf(fp, "Title=%s\nBgiPath=%s\nColumns=%d\nRows=%d\nAllowExit=%s\nMusic=%s\nMusicFile=%s\nMusicRate=%d\nScreenSaverMinutes=%d\nStartOnBoot=%s\n",
            cfg->title, cfg->bgi_path, cfg->columns, cfg->rows,
            cfg->allow_exit ? "Yes" : "No", cfg->music ? "Yes" : "No",
            cfg->music_file, cfg->music_rate, cfg->saver_minutes,
            cfg->start_on_boot ? "Yes" : "No");
    for (i = 0; i < cfg->count; i++) {
        fprintf(fp, "\n[Game%d]\nLabel=%s\nPath=%s\nExe=%s\nArgs=%s\n",
                i + 1, cfg->games[i].label, cfg->games[i].path,
                cfg->games[i].exe, cfg->games[i].args);
    }
    if (fclose(fp) != 0) return 0;
    return 1;
}
