#ifndef CONFIG_H
#define CONFIG_H

#define MAX_GAMES 100
#define LABEL_LEN 32
#define PATH_LEN 80
#define EXE_LEN 40
#define ARGS_LEN 128
#define TITLE_LEN 48

typedef struct {
    char label[LABEL_LEN];
    char path[PATH_LEN];
    char exe[EXE_LEN];
    char args[ARGS_LEN];
} Game;

typedef struct {
    char title[TITLE_LEN];
    char bgi_path[PATH_LEN];
    int columns;
    int rows;
    int allow_exit;
    int music;
    char music_file[PATH_LEN];
    int music_rate;
    int saver_minutes;
    int start_on_boot;
    int count;
    Game games[MAX_GAMES];
} Config;

void config_defaults(Config *cfg);
int config_load(const char *filename, Config *cfg);
int config_save(const char *filename, const Config *cfg);
void trim(char *s);

#endif
