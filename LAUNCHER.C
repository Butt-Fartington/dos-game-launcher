#ifdef __WATCOMC__
#include <graph.h>
#include <direct.h>
#else
#include <graphics.h>
#include <dir.h>
#endif
#include <conio.h>
#include <dos.h>
#include <bios.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "CONFIG.H"

#define INI_FILE "GAMES.INI"
#define RUN_FILE "PLAYGAME.BAT"

static Config cfg;
static int selected = 0;
static char launcher_dir[PATH_LEN];
static int launcher_drive;
static int grid_cols, grid_rows, grid_gap;
static int grid_top, grid_bottom, grid_tilew, grid_tileh;
static int current_page, page_start, page_game_count, page_count;
static int selected_slot, more_selected;
static int music_available, music_muted;
static int song_position;
static long next_note_tick;
static FILE *imf_file;
static long imf_data_start, imf_data_end;
static unsigned long imf_next_time;
#define MAX_MIDI_TRACKS 8
#define OPL_VOICES 9
typedef struct {
    FILE *fp;
    long start, end;
    unsigned long next_tick;
    int running_status, ended;
} MidiTrack;
typedef struct {
    int active, midi_channel, note;
    unsigned long age;
} MidiVoice;
static MidiTrack midi_tracks[MAX_MIDI_TRACKS];
static MidiVoice midi_voices[OPL_VOICES];
static int midi_track_count, midi_division;
static unsigned long midi_tempo, midi_anchor_tick, midi_anchor_pit, midi_age;

typedef struct {
    unsigned char lead;
    unsigned char harmony;
    unsigned char bass;
    unsigned char ticks;
} SongNote;

/* Original progressive OPL2 loop. Note 0 is a rest; 1 is C. */
static SongNote menu_song[] = {
    /* C minor: climbing lead against a descending inner voice. */
    {13, 8, 1,2}, {16, 6, 1,2}, {20, 4, 8,2}, {25, 3, 1,2},
    {20, 4, 1,2}, {16, 6, 8,2}, {15, 8, 1,2}, {20,11, 8,3},
    /* A-flat major with a chromatic lift. */
    { 9,13, 9,2}, {13,16, 9,2}, {16,20, 4,2}, {20,21, 9,2},
    {21,20, 9,2}, {16,17, 4,2}, {13,16, 9,2}, {12,13, 8,3},
    /* F minor, with the counter-line moving independently. */
    {18,13, 6,2}, {21,12, 6,2}, {25,10, 1,2}, {28, 9, 6,2},
    {25,10, 6,2}, {21,12, 1,2}, {20,13, 6,2}, {16,15, 8,3},
    /* B-flat drive into a G dominant turnaround. */
    {11,15,11,2}, {15,18,11,2}, {18,20, 6,2}, {23,22,11,2},
    {20,18, 8,2}, {17,15, 3,2}, {14,11, 8,2}, {19,14, 8,3},
    /* Fast final ascent and suspended resolution. */
    {13, 9, 1,2}, {16,11, 8,2}, {20,13, 1,2}, {25,16, 8,2},
    {28,20, 1,2}, {25,21, 6,2}, {23,20, 8,2}, {20,16, 8,2},
    {18,15, 6,2}, {20,16, 8,2}, {24,18, 8,2}, {27,20, 8,2},
    {25,17, 1,5}, { 0, 0, 0,2}, {20,16, 8,2}, {13, 8, 1,5}
};

#define SONG_LENGTH (sizeof(menu_song) / sizeof(menu_song[0]))

static void adlib_write(int reg, int value)
{
    int i;
    outp(0x388, reg);
    for (i = 0; i < 6; i++) inp(0x388);
    outp(0x389, value);
    for (i = 0; i < 35; i++) inp(0x388);
}

static int adlib_detect(void)
{
    int first, second, i;
    adlib_write(4, 0x60); adlib_write(4, 0x80);
    first = inp(0x388);
    adlib_write(2, 0xFF); adlib_write(4, 0x21);
    for (i = 0; i < 200; i++) inp(0x388);
    second = inp(0x388);
    adlib_write(4, 0x60); adlib_write(4, 0x80);
    return (first & 0xE0) == 0 && (second & 0xE0) == 0xC0;
}

static long bios_ticks(void)
{
    long ticks;
    _bios_timeofday(_TIME_GETCLOCK, &ticks);
    return ticks;
}

static unsigned long pit_clock(void)
{
    long tick1, tick2;
    unsigned low, high, count;
    do {
        _bios_timeofday(_TIME_GETCLOCK, &tick1);
        outp(0x43, 0x00);
        low = inp(0x40); high = inp(0x40);
        _bios_timeofday(_TIME_GETCLOCK, &tick2);
    } while (tick1 != tick2);
    count = low | (high << 8);
    return ((unsigned long)tick1 << 16) + (65535UL - count);
}

static int imf_open(void)
{
    unsigned char lo, hi;
    unsigned length;
    long size;
    char *dot;
    if (!cfg.music_file[0]) return 0;
    dot = strrchr(cfg.music_file, '.');
    if (!dot || stricmp(dot, ".IMF") != 0) return 0;
    imf_file = fopen(cfg.music_file, "rb");
    if (!imf_file) return 0;
    fseek(imf_file, 0L, SEEK_END); size = ftell(imf_file); rewind(imf_file);
    if (size < 4) { fclose(imf_file); imf_file = NULL; return 0; }
    lo = fgetc(imf_file); hi = fgetc(imf_file); length = lo | ((unsigned)hi << 8);
    if (length > 0 && (long)length <= size - 2 && (length & 3) == 0) {
        imf_data_start = 2; imf_data_end = 2L + length;
    } else {
        imf_data_start = 0; imf_data_end = size;
    }
    fseek(imf_file, imf_data_start, SEEK_SET);
    imf_next_time = pit_clock();
    return 1;
}

static void imf_update(void)
{
    unsigned long now, delay_units, pit_delay;
    int reg, value, dlo, dhi, events = 0;
    if (!imf_file || music_muted) return;
    now = pit_clock();
    while ((long)(now - imf_next_time) >= 0 && events++ < 32) {
        if (ftell(imf_file) + 4 > imf_data_end) {
            fseek(imf_file, imf_data_start, SEEK_SET);
            imf_next_time = now;
        }
        reg = fgetc(imf_file); value = fgetc(imf_file);
        dlo = fgetc(imf_file); dhi = fgetc(imf_file);
        if (dhi == EOF) { fseek(imf_file, imf_data_start, SEEK_SET); continue; }
        adlib_write(reg, value);
        delay_units = (unsigned)(dlo | (dhi << 8));
        pit_delay = delay_units * (1193182UL / (unsigned long)cfg.music_rate);
        if (!pit_delay) pit_delay = 1;
        imf_next_time += pit_delay;
    }
}

static void music_key_off(void)
{
    int i;
    if (music_available) for (i = 0; i < OPL_VOICES; i++) adlib_write(0xB0 + i, 0);
}

static unsigned midi_be16(FILE *fp)
{
    unsigned a = fgetc(fp), b = fgetc(fp);
    return (a << 8) | b;
}

static unsigned long midi_be32(FILE *fp)
{
    unsigned long a = fgetc(fp), b = fgetc(fp), c = fgetc(fp), d = fgetc(fp);
    return (a << 24) | (b << 16) | (c << 8) | d;
}

static unsigned long midi_vlq(FILE *fp)
{
    unsigned long value = 0;
    int c, count = 0;
    do {
        c = fgetc(fp); if (c == EOF) return value;
        value = (value << 7) | (c & 0x7F);
    } while ((c & 0x80) && ++count < 4);
    return value;
}

static unsigned long midi_pit_per_tick(void)
{
    unsigned long scaled = midi_tempo / 1000UL;
    if (!scaled) scaled = 1;
    return (1193182UL * scaled / (unsigned long)midi_division) / 1000UL;
}

static unsigned long midi_target_time(unsigned long tick)
{
    return midi_anchor_pit + (tick - midi_anchor_tick) * midi_pit_per_tick();
}

static void midi_note_off(int channel, int note)
{
    int i;
    for (i = 0; i < OPL_VOICES; i++) {
        if (midi_voices[i].active && midi_voices[i].midi_channel == channel &&
            midi_voices[i].note == note) {
            adlib_write(0xB0 + i, 0); midi_voices[i].active = 0;
        }
    }
}

static void midi_note_on(int midi_channel, int note, int velocity)
{
    static int fnums[12] = {343,363,385,408,432,458,485,514,544,577,611,647};
    static int carriers[9] = {3,4,5,11,12,13,19,20,21};
    int i, voice = -1, block, fnum, level;
    unsigned long oldest = 0xFFFFFFFFUL;
    if (midi_channel == 9 || velocity == 0) { midi_note_off(midi_channel, note); return; }
    for (i = 0; i < OPL_VOICES; i++) {
        if (!midi_voices[i].active) { voice = i; break; }
        if (midi_voices[i].age < oldest) { oldest = midi_voices[i].age; voice = i; }
    }
    if (voice < 0) return;
    adlib_write(0xB0 + voice, 0);
    block = note / 12 - 1; if (block < 0) block = 0; if (block > 7) block = 7;
    fnum = fnums[note % 12];
    level = 8 + ((127 - velocity) * 38) / 127;
    adlib_write(0x40 + carriers[voice], level);
    adlib_write(0xA0 + voice, fnum & 0xFF);
    adlib_write(0xB0 + voice, 0x20 | (block << 2) | ((fnum >> 8) & 3));
    midi_voices[voice].active = 1;
    midi_voices[voice].midi_channel = midi_channel;
    midi_voices[voice].note = note;
    midi_voices[voice].age = ++midi_age;
}

static void midi_reset_tracks(void)
{
    int i;
    music_key_off(); memset(midi_voices, 0, sizeof(midi_voices));
    midi_tempo = 500000UL; midi_anchor_tick = 0;
    midi_anchor_pit = pit_clock(); midi_age = 0;
    for (i = 0; i < midi_track_count; i++) {
        fseek(midi_tracks[i].fp, midi_tracks[i].start, SEEK_SET);
        midi_tracks[i].running_status = 0; midi_tracks[i].ended = 0;
        midi_tracks[i].next_tick = midi_vlq(midi_tracks[i].fp);
    }
}

static int midi_open(void)
{
    FILE *scan, *trackfp;
    char id[5];
    unsigned format, tracks, division, i;
    unsigned long length; long start;
    if (!cfg.music_file[0]) return 0;
    scan = fopen(cfg.music_file, "rb"); if (!scan) return 0;
    id[4] = '\0';
    if (fread(id, 1, 4, scan) != 4 || strcmp(id, "MThd") != 0) { fclose(scan); return 0; }
    length = midi_be32(scan); if (length < 6) { fclose(scan); return 0; }
    format = midi_be16(scan); tracks = midi_be16(scan); division = midi_be16(scan);
    if (format > 1 || !tracks || (division & 0x8000)) { fclose(scan); return 0; }
    midi_division = division; midi_track_count = 0;
    fseek(scan, 8L + length, SEEK_SET);
    for (i = 0; i < tracks; i++) {
        if (fread(id, 1, 4, scan) != 4) break;
        length = midi_be32(scan); start = ftell(scan);
        if (memcmp(id, "MTrk", 4) == 0 && midi_track_count < MAX_MIDI_TRACKS) {
            trackfp = fopen(cfg.music_file, "rb");
            if (trackfp) {
                midi_tracks[midi_track_count].fp = trackfp;
                midi_tracks[midi_track_count].start = start;
                midi_tracks[midi_track_count].end = start + length;
                midi_track_count++;
            }
        }
        fseek(scan, start + length, SEEK_SET);
    }
    fclose(scan);
    if (!midi_track_count) return 0;
    midi_reset_tracks(); return 1;
}

static void midi_process_event(MidiTrack *t)
{
    int first, status, type, channel, d1, d2, meta;
    unsigned long length, new_tempo, event_tick = t->next_tick;
    if (ftell(t->fp) >= t->end) { t->ended = 1; return; }
    first = fgetc(t->fp); if (first == EOF) { t->ended = 1; return; }
    if (first & 0x80) { status = first; if (status < 0xF0) t->running_status = status; d1 = -1; }
    else { status = t->running_status; d1 = first; }
    if (!status) { t->ended = 1; return; }
    if (status == 0xFF) {
        meta = fgetc(t->fp); length = midi_vlq(t->fp);
        if (meta == 0x51 && length == 3) {
            new_tempo = ((unsigned long)fgetc(t->fp) << 16);
            new_tempo |= ((unsigned long)fgetc(t->fp) << 8); new_tempo |= fgetc(t->fp);
            midi_anchor_pit = midi_target_time(event_tick);
            midi_anchor_tick = event_tick; midi_tempo = new_tempo;
        } else {
            while (length--) fgetc(t->fp);
        }
        if (meta == 0x2F) t->ended = 1;
    } else if (status == 0xF0 || status == 0xF7) {
        length = midi_vlq(t->fp); while (length--) fgetc(t->fp);
    } else {
        type = status & 0xF0; channel = status & 0x0F;
        if (d1 < 0) d1 = fgetc(t->fp);
        if (type == 0xC0 || type == 0xD0) d2 = 0;
        else d2 = fgetc(t->fp);
        if (type == 0x90) midi_note_on(channel, d1, d2);
        else if (type == 0x80) midi_note_off(channel, d1);
    }
    if (!t->ended && ftell(t->fp) < t->end) t->next_tick += midi_vlq(t->fp);
    else t->ended = 1;
}

static void midi_update(void)
{
    int i, best, active, events = 0;
    unsigned long best_tick, now = pit_clock();
    while (events++ < 64) {
        best = -1; best_tick = 0xFFFFFFFFUL; active = 0;
        for (i = 0; i < midi_track_count; i++) if (!midi_tracks[i].ended) {
            active = 1;
            if (midi_tracks[i].next_tick < best_tick) { best_tick = midi_tracks[i].next_tick; best = i; }
        }
        if (!active) { midi_reset_tracks(); return; }
        if ((long)(now - midi_target_time(best_tick)) < 0) return;
        midi_process_event(&midi_tracks[best]);
    }
}

static void music_play_channel(int channel, int note, int base_block)
{
    static int fnums[12] = {343,363,385,408,432,458,485,514,544,577,611,647};
    int semitone, block, fnum;
    if (!note || music_muted) { adlib_write(0xB0 + channel, 0); return; }
    semitone = note - 1;
    block = base_block + semitone / 12;
    if (block > 7) block = 7;
    fnum = fnums[semitone % 12];
    adlib_write(0xB0 + channel, 0);
    adlib_write(0xA0 + channel, fnum & 0xFF);
    adlib_write(0xB0 + channel, 0x20 | (block << 2) | ((fnum >> 8) & 3));
}

static void music_init(void)
{
    static int operators[9] = {0,1,2,8,9,10,16,17,18};
    int reg, i, op;
    music_available = 0; music_muted = 0; song_position = 0;
    if (!cfg.music || !adlib_detect()) return;
    music_available = 1;
    for (reg = 1; reg < 0xF5; reg++) adlib_write(reg, 0);
    adlib_write(0x01, 0x20);
    adlib_write(0x20, 0x01); adlib_write(0x23, 0x01);
    adlib_write(0x40, 0x24); adlib_write(0x43, 0x08);
    adlib_write(0x60, 0xF2); adlib_write(0x63, 0xF3);
    adlib_write(0x80, 0x74); adlib_write(0x83, 0x64);
    adlib_write(0xC0, 0x06);
    /* Channel 1: round, percussive bass. */
    adlib_write(0x21, 0x01); adlib_write(0x24, 0x01);
    adlib_write(0x41, 0x18); adlib_write(0x44, 0x06);
    adlib_write(0x61, 0xF3); adlib_write(0x64, 0xF2);
    adlib_write(0x81, 0x56); adlib_write(0x84, 0x57);
    adlib_write(0xC1, 0x02);
    /* Channel 2: quieter bell-like harmony. */
    adlib_write(0x22, 0x11); adlib_write(0x25, 0x01);
    adlib_write(0x42, 0x2C); adlib_write(0x45, 0x12);
    adlib_write(0x62, 0xD3); adlib_write(0x65, 0xD4);
    adlib_write(0x82, 0x65); adlib_write(0x85, 0x65);
    adlib_write(0xC2, 0x08);
    for (i = 3; i < OPL_VOICES; i++) {
        op = operators[i];
        adlib_write(0x20 + op, 0x01); adlib_write(0x23 + op, 0x01);
        adlib_write(0x40 + op, 0x24); adlib_write(0x43 + op, 0x08);
        adlib_write(0x60 + op, 0xF2); adlib_write(0x63 + op, 0xF3);
        adlib_write(0x80 + op, 0x74); adlib_write(0x83 + op, 0x64);
        adlib_write(0xC0 + i, 0x06);
    }
    if (!midi_open() && !imf_open()) next_note_tick = bios_ticks();
}

static void music_update(void)
{
    long now;
    SongNote *n;
    if (!music_available || music_muted) return;
    if (midi_track_count) { midi_update(); return; }
    if (imf_file) { imf_update(); return; }
    now = bios_ticks();
    if (now < next_note_tick && next_note_tick - now < 1000L) return;
    n = &menu_song[song_position];
    if (!n->lead) music_key_off();
    else {
        music_play_channel(0, n->lead, 4);
        music_play_channel(1, n->bass, 2);
        music_play_channel(2, n->harmony, 3);
    }
    next_note_tick = now + n->ticks;
    song_position++; if (song_position >= SONG_LENGTH) song_position = 0;
}

static void music_toggle(void)
{
    if (!music_available) return;
    music_muted = !music_muted;
    if (music_muted) music_key_off();
    else {
        if (midi_track_count) {
            int i; unsigned long tick = 0xFFFFFFFFUL;
            for (i = 0; i < midi_track_count; i++)
                if (!midi_tracks[i].ended && midi_tracks[i].next_tick < tick)
                    tick = midi_tracks[i].next_tick;
            midi_anchor_tick = tick == 0xFFFFFFFFUL ? 0 : tick;
            midi_anchor_pit = pit_clock();
        } else if (imf_file) imf_next_time = pit_clock();
        else next_note_tick = bios_ticks();
    }
}

#ifdef __WATCOMC__
#define BLACK 0
#define BLUE 1
#define DARKGRAY 8
#define LIGHTGRAY 7
#define LIGHTBLUE 9
#define LIGHTGREEN 10
#define LIGHTCYAN 11
#define LIGHTRED 12
#define LIGHTMAGENTA 13
#define RED 4
#define YELLOW 14
#define WHITE 15
#define DEFAULT_FONT 0
#define HORIZ_DIR 0
#define SOLID_FILL 0
#define SOLID_LINE 0
#define NORM_WIDTH 1
#define THICK_WIDTH 3
static int current_color;
static int getmaxx(void) { return 639; }
static int getmaxy(void) { return 479; }
static int textwidth(char *s) { return _getgtextextent(s); }
static int textheight(char *s) { (void)s; return 8; }
static void outtextxy(int x, int y, char *s) { _moveto(x, y); _outgtext(s); }
static void setcolor(int c) { current_color = c; _setcolor(c); }
static void setbkcolor(int c) { _setbkcolor(c); }
static void cleardevice(void) { _clearscreen(_GCLEARSCREEN); }
static void settextstyle(int f, int d, int s) { (void)f; (void)d; (void)s; }
static void setfillstyle(int p, int c) { (void)p; setcolor(c); }
static void bar(int x1, int y1, int x2, int y2) { _rectangle(_GFILLINTERIOR, x1, y1, x2, y2); }
static void rectangle(int x1, int y1, int x2, int y2) { _rectangle(_GBORDER, x1, y1, x2, y2); }
static void draw_line(int x1, int y1, int x2, int y2) { _moveto(x1, y1); _lineto(x2, y2); }
static void plot_pixel(int x, int y, int c) { _setcolor(c); _setpixel(x, y); }
static void setlinestyle(int s, int p, int w) { (void)s; (void)p; (void)w; _setcolor(current_color); }
static void closegraph(void) { _setvideomode(_DEFAULTMODE); }
#define getdisk() (_getdrive() - 1)
#define setdisk(d) _chdrive((d) + 1)
#define getcwd _getcwd
#else
#define draw_line line
#define plot_pixel(x,y,c) putpixel((x),(y),(c))
#endif

static void center_text(int x1, int x2, int y, const char *text)
{
    int x = x1 + (x2 - x1 - textwidth((char *)text)) / 2;
    if (x < x1 + 2) x = x1 + 2;
    outtextxy(x, y, (char *)text);
}

static void calculate_layout(void)
{
    int sw = getmaxx() + 1;
    grid_cols = 3; grid_rows = 3; grid_gap = 18;
    grid_top = 59;
    grid_bottom = getmaxy() + 1 - 39;
    grid_tilew = (sw - grid_gap * (grid_cols + 1)) / grid_cols;
    grid_tileh = (grid_bottom - grid_top - grid_gap * (grid_rows - 1)) / grid_rows;
}

static void update_page(void)
{
    page_count = cfg.count > 8 ? (cfg.count + 7) / 8 : 1;
    if (current_page >= page_count) current_page = 0;
    page_start = cfg.count > 8 ? current_page * 8 : 0;
    page_game_count = cfg.count - page_start;
    if (page_game_count > (cfg.count > 8 ? 8 : 9))
        page_game_count = cfg.count > 8 ? 8 : 9;
    if (selected_slot >= page_game_count) selected_slot = page_game_count ? page_game_count - 1 : 0;
    selected = page_start + selected_slot;
    more_selected = 0;
}

static void tile_bounds(int slot, int *x1, int *y1, int *x2, int *y2)
{
    int row = slot / grid_cols, col = slot % grid_cols;
    *x1 = grid_gap + col * (grid_tilew + grid_gap);
    *y1 = grid_top + row * (grid_tileh + grid_gap);
    *x2 = *x1 + grid_tilew;
    *y2 = *y1 + grid_tileh;
}

static int wrap_label(const char *src, char lines[3][LABEL_LEN], int pixels)
{
    char work[LABEL_LEN], *word;
    int maxchars = pixels / 8, count = 0, needed;
    if (maxchars < 4) maxchars = 4;
    if (maxchars > LABEL_LEN - 1) maxchars = LABEL_LEN - 1;
    strncpy(work, src, LABEL_LEN - 1); work[LABEL_LEN - 1] = '\0';
    lines[0][0] = lines[1][0] = lines[2][0] = '\0';
    word = strtok(work, " ");
    while (word && count < 3) {
        needed = strlen(lines[count]) + strlen(word) + (lines[count][0] ? 1 : 0);
        if (needed <= maxchars) {
            if (lines[count][0]) strcat(lines[count], " ");
            strcat(lines[count], word);
            word = strtok(NULL, " ");
        } else if (lines[count][0]) count++;
        else {
            strncpy(lines[count], word, maxchars); lines[count][maxchars] = '\0';
            word = strtok(NULL, " "); count++;
        }
    }
    if (count < 3 && lines[count][0]) count++;
    if (word && count > 0) {
        int n = strlen(lines[count - 1]);
        if (n > 2) { lines[count - 1][n - 2] = '.'; lines[count - 1][n - 1] = '.'; }
    }
    return count ? count : 1;
}

static void draw_footer(void)
{
    int sw = getmaxx() + 1, sh = getmaxy() + 1;
    char status[160];
    setfillstyle(SOLID_FILL, DARKGRAY); bar(0, sh - 34, sw - 1, sh - 1);
    setcolor(WHITE);
    if (cfg.count && !more_selected) {
        sprintf(status, "%.18s  |  %.42s  |  GAME %d OF %d",
                cfg.games[selected].exe, cfg.games[selected].path,
                selected + 1, cfg.count);
    } else if (more_selected) {
        sprintf(status, "NEXT PAGE  |  PAGE %d OF %d", current_page + 1, page_count);
    } else strcpy(status, "No games configured - run SETUP.EXE");
    center_text(0, sw, sh - 27, status);
    setcolor(LIGHTCYAN);
    sprintf(status, "ARROWS: SELECT   ENTER: PLAY   M: MUSIC %s   F1: HELP   ESC: EXIT",
            (!music_available || music_muted) ? "OFF" : "ON");
    center_text(0, sw, sh - 14, status);
}

static void draw_tile(int index, int slot, int is_selected)
{
    int x1, y1, x2, y2, clear_gap, label_y, line_count, line;
    char lines[3][LABEL_LEN], number[8];
    static int tile_colors[6] = { LIGHTBLUE, LIGHTGREEN, LIGHTCYAN,
                                  LIGHTRED, LIGHTMAGENTA, YELLOW };
    tile_bounds(slot, &x1, &y1, &x2, &y2);
    clear_gap = grid_gap / 2;
    setfillstyle(SOLID_FILL, BLUE);
    bar(x1 - clear_gap, y1 - clear_gap, x2 + clear_gap, y2 + clear_gap);
    setfillstyle(SOLID_FILL, DARKGRAY); bar(x1 + 3, y1 + 3, x2 + 3, y2 + 3);
    setfillstyle(SOLID_FILL, is_selected ? WHITE : tile_colors[index % 6]);
    bar(x1, y1, x2, y2);
    if (grid_tileh >= 25) {
        setfillstyle(SOLID_FILL, tile_colors[index % 6]);
        bar(x1 + 2, y1 + 2, x2 - 2, y1 + 16);
    }
    setcolor(is_selected ? YELLOW : DARKGRAY); rectangle(x1, y1, x2, y2);
    if (is_selected && grid_gap >= 5) rectangle(x1 - 2, y1 - 2, x2 + 2, y2 + 2);
    setcolor(WHITE); draw_line(x1 + 1, y1 + 1, x2 - 1, y1 + 1);
    draw_line(x1 + 1, y1 + 1, x1 + 1, y2 - 1);
    setcolor(DARKGRAY); draw_line(x1 + 1, y2 - 1, x2 - 1, y2 - 1);
    draw_line(x2 - 1, y1 + 1, x2 - 1, y2 - 1);
    if (grid_tileh >= 25 && grid_tilew >= 30) {
        setcolor(BLACK); sprintf(number, "%d", index + 1);
        outtextxy(x1 + 5, y1 + 5, number);
    }
    line_count = wrap_label(cfg.games[index].label[0] ? cfg.games[index].label : "UNTITLED",
                            lines, grid_tilew - 12);
    label_y = y1 + (grid_tileh - line_count * 11) / 2;
    setcolor(BLACK);
    for (line = 0; line < line_count; line++)
        center_text(x1, x2, label_y + line * 11, lines[line]);
    if (is_selected && grid_tileh >= 58 && grid_tilew >= 150) {
        setcolor(LIGHTMAGENTA);
        center_text(x1, x2, y2 - 15, "< ENTER TO PLAY >");
    }
}

static void draw_more_tile(int is_selected)
{
    int x1, y1, x2, y2, clear_gap;
    char page_text[24];
    tile_bounds(8, &x1, &y1, &x2, &y2); clear_gap = grid_gap / 2;
    setfillstyle(SOLID_FILL, BLUE);
    bar(x1 - clear_gap, y1 - clear_gap, x2 + clear_gap, y2 + clear_gap);
    setfillstyle(SOLID_FILL, DARKGRAY); bar(x1 + 4, y1 + 4, x2 + 4, y2 + 4);
    setfillstyle(SOLID_FILL, WHITE); bar(x1, y1, x2, y2);
    setcolor(is_selected ? YELLOW : LIGHTGRAY); rectangle(x1, y1, x2, y2);
    if (is_selected) rectangle(x1 - 2, y1 - 2, x2 + 2, y2 + 2);
    setcolor(BLACK); center_text(x1, x2, y1 + 40, "MORE  >");
    sprintf(page_text, "PAGE %d / %d", current_page + 1, page_count);
    setcolor(DARKGRAY); center_text(x1, x2, y1 + 60, page_text);
}

static int start_graphics(void)
{
#ifdef __WATCOMC__
    if (!_setvideomode(_VRES16COLOR)) {
        printf("Unable to enter VGA 640x480 graphics mode.\n");
        return 0;
    }
    _setfont("t'courier'h8w8");
    return 1;
#else
    int gd = VGA, gm = VGAHI, error;
    initgraph(&gd, &gm, cfg.bgi_path);
    error = graphresult();
    if (error != grOk) {
        closegraph();
        printf("Graphics error: %s\n", grapherrormsg(error));
        printf("Check BgiPath in %s and ensure EGAVGA.BGI is present.\n", INI_FILE);
        return 0;
    }
    return 1;
#endif
}

static void draw_screen(void)
{
    int sw, sh, i, x1, y1;
    sw = getmaxx() + 1; sh = getmaxy() + 1;
    calculate_layout(); update_page();
    setbkcolor(BLUE); cleardevice();
    setfillstyle(SOLID_FILL, LIGHTBLUE);
    for (i = 0; i < 24; i++) {
        x1 = (i * 83 + 17) % sw;
        y1 = 54 + ((i * 47 + 9) % (sh - 95));
        bar(x1, y1, x1 + (i % 3), y1 + (i % 3));
    }
    setfillstyle(SOLID_FILL, DARKGRAY); bar(0, 0, sw - 1, 47);
    setfillstyle(SOLID_FILL, LIGHTMAGENTA); bar(0, 47, sw - 1, 48);
    setfillstyle(SOLID_FILL, LIGHTCYAN); bar(0, 49, sw - 1, 51);
    setcolor(LIGHTBLUE); rectangle(6, 6, sw - 7, 41);
    setcolor(LIGHTMAGENTA); rectangle(9, 9, sw - 10, 38);
    setcolor(YELLOW); settextstyle(DEFAULT_FONT, HORIZ_DIR, 2);
    center_text(0, sw, 15, cfg.title);
    settextstyle(DEFAULT_FONT, HORIZ_DIR, 1);
    for (i = 0; i < page_game_count; i++)
        draw_tile(page_start + i, i, !more_selected && i == selected_slot);
    if (cfg.count > 8) draw_more_tile(more_selected);
    setlinestyle(SOLID_LINE, 0, NORM_WIDTH);
    draw_footer();
}

typedef struct {
    int x, y, dx, dy, color;
} SaverStar;

static void saver_star(const SaverStar *s, int color)
{
    plot_pixel(s->x, s->y, color);
    plot_pixel(s->x - 1, s->y, color);
    plot_pixel(s->x + 1, s->y, color);
    plot_pixel(s->x, s->y - 1, color);
    plot_pixel(s->x, s->y + 1, color);
}

static void run_screen_saver(void)
{
    SaverStar stars[40];
    int i;
    long last_tick, now;
    setbkcolor(BLACK); cleardevice();
    for (i = 0; i < 40; i++) {
        stars[i].x = 3 + (i * 97 + 31) % 632;
        stars[i].y = 3 + (i * 53 + 17) % 472;
        stars[i].dx = (i & 1) ? 1 : -1;
        stars[i].dy = (i & 2) ? 1 : -1;
        stars[i].color = 9 + (i % 7);
        saver_star(&stars[i], stars[i].color);
    }
    last_tick = bios_ticks();
    while (!kbhit()) {
        music_update(); now = bios_ticks();
        if (now != last_tick) {
            last_tick = now;
            for (i = 0; i < 40; i++) {
                saver_star(&stars[i], BLACK);
                stars[i].x += stars[i].dx; stars[i].y += stars[i].dy;
                if (stars[i].x <= 2 || stars[i].x >= 637) stars[i].dx = -stars[i].dx;
                if (stars[i].y <= 2 || stars[i].y >= 477) stars[i].dy = -stars[i].dy;
                saver_star(&stars[i], stars[i].color);
            }
        }
    }
    getch();
    draw_screen();
}

static void show_message(const char *line1, const char *line2)
{
    int sw = getmaxx() + 1, sh = getmaxy() + 1;
    setfillstyle(SOLID_FILL, RED); bar(70, sh / 2 - 55, sw - 70, sh / 2 + 55);
    setcolor(WHITE); rectangle(70, sh / 2 - 55, sw - 70, sh / 2 + 55);
    center_text(70, sw - 70, sh / 2 - 22, line1);
    center_text(70, sw - 70, sh / 2 + 2, line2);
    while (!kbhit()) music_update();
    getch();
}

static int write_run_file(int index)
{
    Game *g = &cfg.games[index];
    FILE *fp;
    fp = fopen(RUN_FILE, "wt");
    if (!fp) return 0;
    fprintf(fp, "@ECHO OFF\n");
    if (g->path[1] == ':') fprintf(fp, "%c:\n", g->path[0]);
    fprintf(fp, "CD %s\n", g->path);
    fprintf(fp, "%s", g->exe);
    if (g->args[0]) fprintf(fp, " %s", g->args);
    fprintf(fp, "\n");
    fprintf(fp, "%c:\n", 'A' + launcher_drive);
    fprintf(fp, "CD %s\n", launcher_dir);
    if (fclose(fp) != 0) return 0;
    return 1;
}

static void help(void)
{
    show_message("ARROWS MOVE - ENTER SELECTS",
                 "MORE OR PAGE UP/DOWN CHANGES PAGE - PRESS A KEY");
}

int main(void)
{
    int key, ext, old_slot, old_more, target;
    long last_input, now;
    launcher_drive = getdisk();
    if (!getcwd(launcher_dir, sizeof(launcher_dir))) strcpy(launcher_dir, "\\");
    if (!config_load(INI_FILE, &cfg)) {
        printf("Cannot read %s. Run SETUP.EXE first.\n", INI_FILE);
        return 1;
    }
    if (!start_graphics()) return 1;
    music_init();
    draw_screen();
    last_input = bios_ticks();
    for (;;) {
        old_slot = selected_slot; old_more = more_selected;
        while (!kbhit()) {
            music_update();
            if (cfg.saver_minutes > 0) {
                now = bios_ticks();
                if ((now >= last_input && now - last_input >= (long)cfg.saver_minutes * 1092L) ||
                    (now < last_input && last_input - now > 1000L)) {
                    run_screen_saver(); last_input = bios_ticks();
                }
            }
        }
        key = getch();
        last_input = bios_ticks();
        if (key == 0 || key == 224) {
            ext = getch();
            if (ext == 75) {
                if (more_selected) { more_selected = 0; selected_slot = page_game_count - 1; }
                else if (selected_slot > 0) selected_slot--;
            } else if (ext == 77) {
                if (!more_selected && selected_slot + 1 < page_game_count) selected_slot++;
                else if (!more_selected && cfg.count > 8) more_selected = 1;
            } else if (ext == 72) {
                if (more_selected) {
                    target = 5; if (target >= page_game_count) target = page_game_count - 1;
                    if (target >= 0) { selected_slot = target; more_selected = 0; }
                } else if (selected_slot >= 3) selected_slot -= 3;
            } else if (ext == 80) {
                if (!more_selected && selected_slot + 3 < page_game_count) selected_slot += 3;
                else if (!more_selected && cfg.count > 8) more_selected = 1;
            } else if (ext == 73 && page_count > 1) {
                current_page--; if (current_page < 0) current_page = page_count - 1;
                selected_slot = 0; draw_screen(); continue;
            } else if (ext == 81 && page_count > 1) {
                current_page++; if (current_page >= page_count) current_page = 0;
                selected_slot = 0; draw_screen(); continue;
            } else if (ext == 71 && cfg.count) {
                current_page = 0; selected_slot = 0; draw_screen(); continue;
            } else if (ext == 79 && cfg.count) {
                if (cfg.count > 8) more_selected = 1;
                else selected_slot = page_game_count - 1;
            }
            else if (ext == 59) { help(); draw_screen(); }
        } else if (key == 13 && cfg.count > 0) {
            if (more_selected) {
                current_page++; if (current_page >= page_count) current_page = 0;
                selected_slot = 0; draw_screen(); continue;
            }
            selected = page_start + selected_slot;
            if (write_run_file(selected)) {
                music_key_off();
                closegraph();
                return 10;
            }
            show_message("CANNOT CREATE PLAYGAME.BAT", "CHECK DIRECTORY PERMISSIONS - PRESS A KEY");
            draw_screen();
        }
        else if (key == 'm' || key == 'M') { music_toggle(); draw_footer(); }
        else if (key == 27 && cfg.allow_exit) break;
        if (!more_selected && page_game_count) selected = page_start + selected_slot;
        if (selected_slot != old_slot || more_selected != old_more) {
            if (old_more) draw_more_tile(0);
            else draw_tile(page_start + old_slot, old_slot, 0);
            if (more_selected) draw_more_tile(1);
            else draw_tile(page_start + selected_slot, selected_slot, 1);
            draw_footer();
        }
    }
    music_key_off();
    closegraph();
    return 0;
}
