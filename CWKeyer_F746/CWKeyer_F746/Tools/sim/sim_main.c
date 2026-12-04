/**
 * PC simulator: renders all screens into PPM images and runs a few
 * touch interaction checks. Uses the real App/ and Gui/ code.
 * Build + run: sh Tools/sim/run_sim.sh <out_dir> [fat_image]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "cw_decoder.h"
#include "gui.h"
#include "player.h"
#include "port.h"
#include "screens.h"
#include "settings.h"
#include "text_source.h"
#include "trainer.h"
#include "ui.h"

static uint32_t s_ms;
static FILE    *s_img;
static bool     s_dit;
static bool     s_straight;
static uint8_t  s_display_brightness;
static settings_t s_saved_settings;
static bool s_have_settings;

uint32_t port_millis(void) { return s_ms; }
uint32_t port_random(void) { return (uint32_t)rand(); }
void port_irq_lock(void) {}
void port_irq_unlock(void) {}
bool port_paddle_dit(void) { return s_dit; }
bool port_paddle_dah(void) { return false; }
bool port_straight_key(void) { return s_straight; }
void port_key_out(bool on) { (void)on; }
void port_audio_set_input_gain(int8_t db) { (void)db; }
void port_display_set_brightness(uint8_t percent) { s_display_brightness = percent; }
bool port_settings_load(void *b, size_t l)
{
    if (!s_have_settings || l != sizeof s_saved_settings) return false;
    memcpy(b, &s_saved_settings, l);
    return true;
}
bool port_settings_save(const void *b, size_t l)
{
    if (l != sizeof s_saved_settings) return false;
    memcpy(&s_saved_settings, b, l);
    s_have_settings = true;
    return true;
}
bool port_sd_present(void) { return s_img != NULL; }
bool port_sd_init(void) { return true; }
static bool s_usb;
void port_usb_drive(bool on) { s_usb = on; }
bool port_usb_active(void) { return s_usb; }
bool port_usb_host_connected(void) { return s_usb; }
void port_usb_stats(uint32_t *r, uint32_t *w, uint32_t *e) { *r = 1234; *w = 56; *e = 0; }
static bool s_vband;
static bool s_vband_key;
bool port_usb_vband_enable(bool on) { if (on && s_usb) return false; s_vband = on; if (!on) s_vband_key = false; return true; }
bool port_usb_vband_active(void) { return s_vband; }
bool port_usb_vband_connected(void) { return s_vband; }
bool port_usb_vband_error(void) { return false; }
void port_usb_vband_key(bool down) { s_vband_key = s_vband && down; }
bool port_sd_read(uint32_t lba, uint8_t *buf, uint32_t n)
{
    fseek(s_img, (long)lba * 512, SEEK_SET);
    return fread(buf, 512, n, s_img) == n;
}

static uint16_t fb[LCD_W * LCD_H];
static const char *s_out = ".";
static int s_fails;

static void frame(int x, int y, bool down)
{
    touch_t t = { down, (int16_t)x, (int16_t)y };
    for (int i = 0; i < 33; i++) { app_tick_1ms(); s_ms++; }
    app_poll();
    gui_render(fb, &t, s_ms);
}

static void idle(int n) { while (n--) frame(0, 0, false); }

static void tap(int x, int y)
{
    frame(x, y, true);
    frame(x, y, true);
    frame(x, y, false);
    frame(0, 0, false);
}

static void shot(const char *name)
{
    char path[256];
    snprintf(path, sizeof path, "%s/%s.ppm", s_out, name);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6\n%d %d\n255\n", LCD_W, LCD_H);
    for (int i = 0; i < LCD_W * LCD_H; i++)
    {
        uint16_t c = fb[i];
        uint8_t rgb[3] = { (uint8_t)((c >> 11) << 3), (uint8_t)(((c >> 5) & 0x3F) << 2), (uint8_t)((c & 0x1F) << 3) };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

#define EXPECT(cond, msg) do { if (!(cond)) { s_fails++; printf("FAIL: %s\n", msg); } else printf("ok: %s\n", msg); } while (0)

static void textbox_frame(const char *text, int len, int hl, int *first, int x, int y, bool down)
{
    touch_t t = { down, (int16_t)x, (int16_t)y };
    gfx_begin(fb);
    ui_frame_begin(&t, s_ms++);
    ui_textbox_scroll(R(10, 40, 100, 100), text, len, COL_RX, hl, first);
    ui_frame_end();
}

static void test_textbox_scroll(void)
{
    static char text[TEXT_BUF_SIZE + 1];
    for (unsigned i = 0; i < TEXT_BUF_SIZE; i++)
        text[i] = (i & 1u) ? ' ' : 'A';
    text[TEXT_BUF_SIZE] = '\0';
    int first = -1;

    textbox_frame(text, TEXT_BUF_SIZE, 0, &first, 30, 100, true);
    textbox_frame(text, TEXT_BUF_SIZE, 0, &first, 30, 40, true);
    EXPECT(first > 0, "swiping up scrolls text down");
    int scrolled = first;
    textbox_frame(text, TEXT_BUF_SIZE, 0, &first, 30, 40, false);
    textbox_frame(text, TEXT_BUF_SIZE, TEXT_BUF_SIZE - 1, &first, 0, 0, false);
    EXPECT(first == scrolled, "manual scroll stays in place as playback advances");

    textbox_frame(text, TEXT_BUF_SIZE, 0, &first, 30, 60, true);
    textbox_frame(text, TEXT_BUF_SIZE, 0, &first, 30, 130, true);
    EXPECT(first < scrolled, "swiping down scrolls text up");
    textbox_frame(text, TEXT_BUF_SIZE, 0, &first, 30, 130, false);

    textbox_frame(text, TEXT_BUF_SIZE, 0, &first, 30, 100, true);
    textbox_frame(text, TEXT_BUF_SIZE, 0, &first, 30, -30000, true);
    textbox_frame(text, TEXT_BUF_SIZE, 0, &first, 30, -30000, false);
    textbox_frame(text, TEXT_BUF_SIZE, 0, &first, 30, 100, true);
    textbox_frame(text, TEXT_BUF_SIZE, 0, &first, 30, -30000, true);
    textbox_frame(text, TEXT_BUF_SIZE, 0, &first, 30, -30000, false);
    EXPECT(first > 1200, "long texts remain scrollable beyond 1200 lines");
    int end = first;
    first = -1;
    textbox_frame(text, TEXT_BUF_SIZE, TEXT_BUF_SIZE - 1, &first, 0, 0, false);
    textbox_frame(text, TEXT_BUF_SIZE, TEXT_BUF_SIZE - 1, &first, 30, 100, true);
    textbox_frame(text, TEXT_BUF_SIZE, TEXT_BUF_SIZE - 1, &first, 30, -30000, true);
    EXPECT(first >= end && first > 1200, "scrolling clamps at the end of the text");
    textbox_frame(text, TEXT_BUF_SIZE, TEXT_BUF_SIZE - 1, &first, 30, -30000, false);
    textbox_frame("SHORT", 5, 0, &first, 0, 0, false);
    EXPECT(first == 0, "shorter text clamps the scroll position");
}

static uint32_t sd_text_pixels(void)
{
    uint32_t hash = 2166136261u;
    for (int y = 38; y < 200; y++)
        for (int x = 188; x < 472; x++)
            hash = (hash ^ fb[y * LCD_W + x]) * 16777619u;
    return hash;
}

int main(int argc, char **argv)
{
    if (argc > 1) s_out = argv[1];
    if (argc > 2) s_img = fopen(argv[2], "rb");
    srand(3);

    app_init();
    EXPECT(s_display_brightness == 100, "default brightness applied on startup");
    test_textbox_scroll();
    g_settings.wpm = 18; g_settings.fwpm = 12; app_apply_settings();
    text_source_scan();
    gui_init();
    idle(2);
    shot("01_home");

    /* tap the "Keyer" tile */
    tap(80, 100);
    EXPECT(screen_current() == SCR_KEYER, "tap tile Keyer opens keyer screen");
    textlog_t *kl = app_keyer_log();
    strcpy(kl->buf, "CQ CQ DE DL1ABC DL1ABC K"); kl->len = (uint16_t)strlen(kl->buf);
    s_dit = true; idle(2);
    shot("02_keyer");
    s_dit = false;
    /* + button */
    int w0 = g_settings.wpm;
    tap(420, 80);
    EXPECT(g_settings.wpm == w0 + 1, "plus button increments WPM");
    idle(30);
    s_usb = true;
    tap(60, 53);
    EXPECT(!port_usb_vband_active(), "VBand blocked while SD drive is active");
    s_usb = false;
    tap(60, 53);
    EXPECT(port_usb_vband_active(), "VBand enabled");
    uint8_t key_out = g_settings.key_out_on;
    g_settings.wpm = 20;
    g_settings.key_out_on = 0;
    app_apply_settings();
    strcpy(g_settings.mem[0], "ET");
    app_play_memory(0);
    int lengths[2] = {0, 0}, pulse = -1;
    bool previous = false;
    for (int i = 0; i < 800; i++)
    {
        app_tick_1ms();
        if (s_vband_key && !previous) pulse++;
        if (s_vband_key && pulse < 2) lengths[pulse]++;
        previous = s_vband_key;
    }
    EXPECT(pulse == 1 && lengths[0] == 60 && lengths[1] == 180 && !s_vband_key,
           "VBand sends memory ET with keyer timing even with TX disabled");
    app_play_memory(0);
    app_tick_1ms();
    EXPECT(s_vband_key, "memory playback keys VBand");
    app_stop_playback();
    app_tick_1ms();
    EXPECT(!s_vband_key, "stopping memory playback releases VBand");
    s_dit = true;
    for (int i = 0; i < 20; i++) app_tick_1ms();
    EXPECT(s_vband_key, "VBand sends paddle keying");
    s_dit = false;
    idle(30);
    EXPECT(!s_vband_key, "VBand releases after paddle");
    s_straight = true;
    for (int i = 0; i < 20; i++) app_tick_1ms();
    EXPECT(s_vband_key, "VBand sends straight key input");
    s_straight = false;
    for (int i = 0; i < 20; i++) app_tick_1ms();
    EXPECT(!s_vband_key, "VBand releases straight key input");
    app_play_text("E", 1, false);
    for (int i = 0; i < 20; i++) app_tick_1ms();
    EXPECT(!s_vband_key, "non-keying playback is not sent to VBand");
    app_stop_playback();
    g_settings.key_out_on = key_out;
    tap(20, 15);
    EXPECT(screen_current() == SCR_HOME, "back arrow returns home");
    EXPECT(!port_usb_vband_active() && !s_vband_key, "leaving keyer disconnects VBand");

    tap(240, 100);
    EXPECT(screen_current() == SCR_MONITOR, "tap tile Monitor");
    textlog_t *ml = app_monitor_log();
    strcpy(ml->buf, "TEST DE DK2XY DK2XY PSE K   R UR RST 599 5NN QTH MUNICH"); ml->len = (uint16_t)strlen(ml->buf);
    /* feed a tone so the meter shows something */
    {
        int16_t in[2 * 256], out[2 * 256];
        for (int k = 0; k < 40; k++)
        {
            for (int i = 0; i < 256; i++) { int16_t v = (int16_t)(6000 * __builtin_sinf(2 * 3.14159f * 700.f * (float)(k * 256 + i) / 16000.f)); in[2*i] = in[2*i+1] = v; }
            app_audio_block(in, out, 256);
        }
        ml->len = (uint16_t)strlen(ml->buf);
    }
    idle(1);
    shot("03_monitor");
    tap(20, 15);

    tap(400, 100);
    EXPECT(screen_current() == SCR_TRAINER, "tap tile Trainer");
    shot("04_trainer");

    /* ICR: setup screen + one round */
    g_settings.icr_rounds = 20;
    tap(80, 200);                       /* ICR tile */
    EXPECT(screen_current() == SCR_ICR, "tap tile ICR opens setup");
    idle(1);
    shot("04b_icr_setup");
    g_settings.icr_rounds = 5;          /* short round for the screenshots */
    tap(360, BAR_H + PAD + 3 * (50 + 4) + 8 + 22);           /* Start */
    EXPECT(screen_current() == SCR_DRILL && trainer_state()->mode == TRAINER_ICR, "ICR start opens exercise");
    idle(1);
    shot("04c_icr_playing");
    for (int r = 0; r < 5; r++)
    {
        for (int i = 0; i < 400 && trainer_state()->icr_phase != ICR_LISTEN; i++) idle(1);
        EXPECT(trainer_state()->icr_phase == ICR_LISTEN, "ICR: playback ends, reaction timer runs");
        idle(10);
        if (r == 0) shot("04d_icr_listen");
        tap(420, BAR_H + PAD + 29);     /* Got it */
        EXPECT(trainer_state()->icr_phase == ICR_RATE, "ICR: Got it reveals the character");
        if (r == 0) { idle(1); shot("04e_icr_rate"); }
        trainer_icr_rate(r != 3);
        idle(1);
        if (r == 0) shot("04f_icr_result");
        idle(60);
    }
    EXPECT(trainer_state()->icr_phase == ICR_DONE, "ICR: round finished");
    idle(1);
    shot("04g_icr_done");
    /* second round with groups of 3 characters */
    g_settings.icr_group = 3;
    tap(420, BAR_H + PAD + 29);         /* Again */
    for (int i = 0; i < 600 && trainer_state()->icr_phase != ICR_LISTEN; i++) idle(1);
    EXPECT(strlen(trainer_state()->target) == 3, "ICR: group of 3 characters is played");
    idle(10);
    shot("04h_icr_group_listen");
    tap(420, BAR_H + PAD + 29);         /* Got it */
    idle(1);
    shot("04i_icr_group_rate");
    g_settings.icr_group = 1;
    tap(20, 15);                        /* back to setup */
    tap(20, 15);                        /* back to trainer menu */
    EXPECT(screen_current() == SCR_TRAINER, "ICR: back to trainer menu");

    tap(240, 100);                      /* Geben zufällig */
    EXPECT(screen_current() == SCR_DRILL, "open drill");
    idle(2);
    shot("05_drill");
    trainer_on_keyed_char(trainer_state()->target[0]);
    idle(2);
    shot("06_drill_correct");
    idle(40);
    trainer_on_keyed_char('E');
    idle(2);
    shot("07_drill_wrong");
    tap(20, 15);
    tap(400, 200);                      /* Zeichenauswahl */
    EXPECT(screen_current() == SCR_LETTERS, "open letters");
    tap(20, 50);                        /* toggle A off */
    idle(1);
    shot("08_letters");
    tap(20, 15);
    EXPECT(strchr(g_settings.letters, 'A') == NULL, "letter A removed and saved");
    tap(20, 15);                        /* trainer -> home */

    tap(80, 200);
    EXPECT(screen_current() == SCR_SDTEXT, "tap tile SD-Texte");
    tap(80, 60);                        /* first file */
    if (text_source_len() > 500)
    {
        uint32_t start = sd_text_pixels();
        frame(300, 180, true);
        frame(300, 70, true);
        frame(300, 70, false);
        EXPECT(sd_text_pixels() != start, "swiping the SD text box changes the displayed text");
        tap(290, 250);                  /* play restores following */
        EXPECT(sd_text_pixels() == start, "starting playback returns to the beginning");
    }
    else
    {
        tap(290, 250);                  /* play */
    }
    idle(60);
    shot("09_sdtext");
    tap(160, 244);                      /* USB drive on */
    EXPECT(port_usb_active() && text_source_status() == TS_USB, "USB drive switched on");
    idle(1);
    shot("09b_sdtext_usb");
    tap(90, 178);                       /* Disconnect */
    EXPECT(!port_usb_active() && text_source_status() == TS_READY, "USB drive switched off, card rescanned");
    tap(20, 15);

    tap(240, 200);
    EXPECT(screen_current() == SCR_MEMORY, "tap tile Speicher");
    tap(470, 250);                      /* OK */
    tap(240, 200);
    idle(1);
    shot("10_memory");
    tap(20, 15);

    tap(400, 200);
    EXPECT(screen_current() == SCR_SETTINGS, "tap tile Einstellungen");
    shot("11_settings_speed");
    for (int t = 1; t < SETTINGS_TAB_COUNT; t++)
    {
        tap(60, 30 + t * (242 / SETTINGS_TAB_COUNT) + 20);
        char n[32]; snprintf(n, sizeof n, "%02d_settings_tab%d", 11 + t, t);
        shot(n);
    }
    /* drag the speed slider */
    tap(60, 50);
    frame(160, 75, true); frame(250, 75, true); frame(250, 75, false);
    printf("wpm after drag: %u\n", g_settings.wpm);
    EXPECT(g_settings.wpm > 5 && g_settings.wpm < 30, "slider drag changes WPM");

    tap(60, 30 + SETTINGS_TAB_DISPLAY * (242 / SETTINGS_TAB_COUNT) + 17);
    frame(160, 75, true); frame(250, 75, true); frame(250, 75, false);
    uint8_t brightness = g_settings.display_brightness;
    EXPECT(brightness >= 20 && brightness < 100 && s_display_brightness == brightness,
           "brightness slider applies its value");
    tap(20, 15);
    g_settings.display_brightness = 100;
    settings_load();
    app_apply_settings();
    EXPECT(g_settings.display_brightness == brightness && s_display_brightness == brightness,
           "brightness is saved and restored");

    printf(s_fails ? "%d FAILURES\n" : "SIM OK\n", s_fails);
    return s_fails != 0;
}
