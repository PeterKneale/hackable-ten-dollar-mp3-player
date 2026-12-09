/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Host tests: the player's FAT32, config, tag, cover and playback code,
 * compiled for the PC and run against card images that tests/mkcard.py
 * generates. The SD card, LCD and audio output are replaced by the stubs
 * below, so everything above them runs unchanged.
 *
 *   make test     (builds this, makes the images, runs it)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "audio.h"
#include "config.h"
#include "fat.h"
#include "fmt.h"
#include "lcd.h"
#include "meta.h"
#include "playback.h"

static int failures, checks;
#define CHECK(cond, ...) do { ++checks; if (!(cond)) { ++failures; \
    printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- stubs: SD card from an image file ---------------------------------- */
struct sd_card sd_card;
static FILE *card;

int sd_read(const struct sd_card *c, uint32_t lba, void *buf)
{
    (void)c;
    if (fseek(card, (long)lba * 512, SEEK_SET) || fread(buf, 512, 1, card) != 1)
        return SD_E_RESPONSE;
    return 0;
}

static void use_card(const char *path)
{
    if (card)
        fclose(card);
    card = fopen(path, "rb");
    if (!card) {
        perror(path);
        exit(2);
    }
}

/* ---- stubs: LCD into a framebuffer --------------------------------------- */
static uint16_t fb[H][W];
int lcd_err;
void blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    for (uint32_t j = 0; j < h; ++j)
        for (uint32_t i = 0; i < w; ++i)
            fb[y + j][x + i] = px[j * w + i];
}
void fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    for (uint32_t j = 0; j < h; ++j)
        for (uint32_t i = 0; i < w; ++i)
            fb[y + j][x + i] = c;
}

/* ---- stubs: audio output counts frames ----------------------------------- */
static uint32_t frames_out;
static int nonzero_out;
uint32_t audio_space(void) { return 1u << 20; }
uint32_t audio_queued(void) { return 0; }
void audio_kick(void) { }
void audio_write(const int16_t *f, uint32_t n)
{
    for (uint32_t i = 0; i < 2 * n; ++i)
        nonzero_out |= f[i] != 0;
    frames_out += n;
}

/* ---- tests --------------------------------------------------------------- */
static void test_fmt(void)
{
    char s[16];
    put_size(s, 0);                 CHECK(!strcmp(s, "0 KB"), "%s", s);
    put_size(s, 2047);              CHECK(!strcmp(s, "1023 KB"), "%s", s);
    put_size(s, 2048);              CHECK(!strcmp(s, "1.0 MB"), "%s", s);
    put_size(s, 2048 * 1536);       CHECK(!strcmp(s, "1.5 GB"), "%s", s);
    put_size(s, 0xffffffffu);       CHECK(!strcmp(s, "2047.9 GB"), "%s", s);
    put_mmss(s, 605);               CHECK(!strcmp(s, "10:05"), "%s", s);
    put_mmss(s, 59);                CHECK(!strcmp(s, "0:59"), "%s", s);
    put_hex(s, 0xdeadbeefu);        CHECK(!strcmp(s, "deadbeef"), "%s", s);
}

static struct fat_entry list[64];

static int find(int n, const char *name)
{
    for (int i = 0; i < n; ++i)
        if (!strcmp(list[i].name, name))
            return i;
    return -1;
}

static void test_fat(void)
{
    CHECK(fat_mount() == 0, "mount");
    int n = fat_list(fat_root(), list, 64, 0);
    CHECK(n == 3, "root has %d entries, want 3", n);
    CHECK(n > 0 && !strcmp(list[0].name, "Music") && list[0].is_dir, "folders sort first");
    CHECK(find(n, "notes.txt") >= 0 && find(n, "player.cfg") >= 0, "root files listed");
    n = fat_list(fat_root(), list, 64, ".mp3");
    CHECK(n == 1, "root .mp3 filter leaves only the folder (%d)", n);
    uint32_t music = list[0].cluster;

    n = fat_list(music, list, 64, ".mp3");
    CHECK(n == 5, "Music has %d entries, want 5 (a long name lost its .mp3?)", n);
    const char *want[] = {"Empty Folder", "01 First Track With A Long Name.mp3",
                          "02 Second Track.mp3", "no tag.MP3",
                          "Zz Long Name Past The Sixty Three Character Limit Of The Player"};
    for (int i = 0; i < 5 && i < n; ++i)
        CHECK(!strcmp(list[i].name, want[i]), "entry %d is '%s', want '%s'", i, list[i].name, want[i]);
    CHECK(fat_list(music, list, 2, ".mp3") == 2, "max caps the count");

    /* read a whole file in odd-sized pieces */
    n = fat_list(music, list, 64, ".mp3");
    struct fat_file f;
    static uint8_t buf[70000];
    int i = find(n, "01 First Track With A Long Name.mp3");
    fat_open(&f, list[i].cluster, list[i].size);
    uint32_t got = 0;
    for (int k; (k = fat_read(&f, buf + got, 777)) > 0;)
        got += (uint32_t)k;
    CHECK(got == list[i].size, "read %u of %u bytes", got, list[i].size);
    CHECK(!memcmp(buf, "ID3", 3), "file starts with its tag");
    fat_seek(&f, 0);
    uint8_t again[3];
    CHECK(fat_read(&f, again, 3) == 3 && !memcmp(again, "ID3", 3), "seek back to 0");
}

static void test_config(const char *good, const char *bad)
{
    use_card(good);
    fat_mount();
    int rc = config_load(list, 64);
    CHECK(rc == 6, "config applied %d settings, want 6", rc);
    CHECK(!strcmp(cfg.name, "Test Owner"), "name '%s'", cfg.name);
    CHECK(!strcmp(cfg.greeting, "Have fun"), "greeting '%s'", cfg.greeting);
    CHECK(cfg.background == RGB565(0x10, 0x20, 0x30), "background %04x", cfg.background);
    CHECK(cfg.volume == 7 && cfg.clock_24h == 0, "volume %d clock_24h %d", cfg.volume, cfg.clock_24h);

    use_card(bad);
    fat_mount();                    /* a different card: caches must not leak */
    rc = config_load(list, 64);
    CHECK(rc == -3, "bad config reports line %d, want -3", -rc);
}

static int open_music(const char *name, struct fat_entry *e)
{
    int n = fat_list(fat_root(), list, 64, ".mp3");
    n = fat_list(list[find(n, "Music")].cluster, list, 64, ".mp3");
    int i = find(n, name);
    if (i >= 0)
        *e = list[i];
    return i;
}

static void test_meta(void)
{
    static uint32_t work[1024];
    struct fat_entry e;
    struct fat_file f;
    struct track_meta m;
    open_music("01 First Track With A Long Name.mp3", &e);
    fat_open(&f, e.cluster, e.size);
    CHECK(meta_read(&f, &m) == 0, "meta_read");
    CHECK(!strcmp(m.title, "First Track") && !strcmp(m.artist, "Test Artist"),
          "title '%s' artist '%s'", m.title, m.artist);
    CHECK(m.art_len > 1000, "cover found (%u bytes)", m.art_len);
    memset(fb, 0, sizeof fb);
    CHECK(meta_draw_art(&f, &m, 24, 15, 80, 80, 0, work, sizeof work) == 0, "cover decodes");
    /* generated gradient: red grows left to right, green top to bottom */
    uint16_t tl = fb[15][24], tr = fb[15][103], bl = fb[94][24];
    CHECK((tr >> 11) > (tl >> 11) + 20, "red rises across (%04x -> %04x)", tl, tr);
    CHECK(((bl >> 5) & 63) > ((tl >> 5) & 63) + 40, "green rises down (%04x -> %04x)", tl, bl);
    CHECK(fb[14][24] == 0 && fb[15][23] == 0, "nothing drawn outside the box");

    open_music("02 Second Track.mp3", &e);
    fat_open(&f, e.cluster, e.size);
    meta_read(&f, &m);
    CHECK(!strcmp(m.title, "Cafe Song"), "UTF-16 title folded to '%s'", m.title);
    CHECK(m.art_len == 0, "no cover");
    CHECK(meta_draw_art(&f, &m, 24, 15, 80, 80, 0, work, sizeof work) != 0, "no cover: not drawn");

    open_music("no tag.MP3", &e);
    fat_open(&f, e.cluster, e.size);
    meta_read(&f, &m);
    CHECK(m.title[0] == 0 && m.audio_off == 0, "untagged: no title, audio at 0 (%u)", m.audio_off);
}

static void play(const char *name, uint32_t frames, uint32_t hz, uint32_t ch)
{
    struct fat_entry e;
    open_music(name, &e);
    frames_out = 0;
    nonzero_out = 0;
    playback_open(&e);
    int rc, n = 0;
    while ((rc = playback_decode()) > 0 && n < 1000)
        ++n;
    uint32_t want = (uint32_t)((uint64_t)frames * 1152u * AUDIO_RATE / hz);
    CHECK(rc == 0, "%s: ends cleanly (%d)", name, rc);
    CHECK(track.hz == hz && track.channels == ch, "%s: %u Hz %u ch", name, track.hz, track.channels);
    CHECK(track.samples == frames * 1152u, "%s: %u samples, want %u", name, track.samples, frames * 1152u);
    CHECK(frames_out + 2 >= want && frames_out <= want + 2, "%s: %u frames out at 44.1 kHz, want %u",
          name, frames_out, want);
    CHECK(!nonzero_out, "%s: silence in, silence out", name);
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: %s good.img bad.img\n", argv[0]);
        return 2;
    }
    test_fmt();
    use_card(argv[1]);
    test_fat();
    test_meta();
    play("01 First Track With A Long Name.mp3", 40, 44100, 2);
    play("02 Second Track.mp3", 30, 32000, 1);
    play("no tag.MP3", 10, 48000, 2);
    test_config(argv[1], argv[2]);
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
