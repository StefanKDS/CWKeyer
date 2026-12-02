/**
 * @file    scr_trainer.c
 * @brief   Trainer menu (tiles) and the exercise screen ("drill").
 */
#include "app.h"
#include "keyer.h"
#include "morse.h"
#include "player.h"
#include "screens.h"
#include "settings.h"
#include "trainer.h"
#include "ui.h"
#include <stdio.h>
#include <string.h>

/* ===================================================================== */
/*  Menu                                                                 */
/* ===================================================================== */

static void menu_enter(void)
{
    app_set_mode(APP_MODE_IDLE);
}

static void menu_frame(void)
{
    if (ui_statusbar("Trainer", true))
        screen_back();

    const int cols = 3, rows = 2;
    const int w = (LCD_W - 2 * PAD - (cols - 1) * GAP) / cols;
    const int h = (CONTENT_H - 2 * PAD - (rows - 1) * GAP) / rows;

    static const struct { icon_id_t icon; const char *label; int mode; } tiles[6] =
    {
        { ICON_EAR,     "Listen (groups)", TRAINER_HEAR          },
        { ICON_SHUFFLE, "Send random",    TRAINER_GIVE_RANDOM   },
        { ICON_SORT_AZ, "Send A–Z",        TRAINER_GIVE_AZ       },
        { ICON_GAUGE,   "ICR",             -3                    },
        { ICON_FILE,    "Text from SD",    -1                    },
        { ICON_ABC,     "Characters",      -2                    },
    };

    for (int i = 0; i < 6; i++)
    {
        rect_t r = R(PAD + (i % cols) * (w + GAP), CONTENT_Y + PAD + (i / cols) * (h + GAP), w, h);
        if (ui_tile(r, tiles[i].icon, tiles[i].label))
        {
            if (tiles[i].mode >= 0)
            {
                scr_drill_set_mode(tiles[i].mode);
                screen_goto(SCR_DRILL);
            }
            else if (tiles[i].mode == -1)
                screen_goto(SCR_SDTEXT);
            else if (tiles[i].mode == -3)
                screen_goto(SCR_ICR);
            else
                screen_goto(SCR_LETTERS);
        }
    }
}

const screen_t scr_trainer = { menu_enter, menu_frame, NULL };

/* ===================================================================== */
/*  Exercise                                                             */
/* ===================================================================== */

static trainer_mode_t s_mode;

void scr_drill_set_mode(int m)
{
    s_mode = (trainer_mode_t)m;
}

static void drill_enter(void)
{
    app_set_mode(APP_MODE_TRAINER);
    trainer_start(s_mode);
}

static void drill_leave(void)
{
    trainer_stop();
}

/* "-.-" -> "– · –" for display */
static void pattern_pretty(const char *pat, char *out, size_t size)
{
    size_t n = 0;
    for (; *pat && n + 6 < size; pat++)
    {
        const char *s = (*pat == '.') ? "·" : "–";
        if (n) out[n++] = ' ';
        size_t l = strlen(s);
        memcpy(&out[n], s, l);
        n += l;
    }
    out[n] = '\0';
}

static void draw_big_letter(rect_t r, const trainer_state_t *st)
{
    ui_panel(r, COL_PANEL);

    if (st->mode == TRAINER_HEAR)
    {
        /* group: shown after playback or on request */
        const char *txt = (st->reveal) ? st->target : "?????";
        char hidden[12];
        if (!st->reveal)
        {
            size_t n = strlen(st->target);
            memset(hidden, '?', n);
            hidden[n] = 0;
            txt = hidden;
        }
        ui_label(R(r.x, r.y + 30, r.w, 60), &font_large, txt, st->reveal ? COL_TEXT : COL_MUTED, ALIGN_CENTER);
        gfx_text_in(&font_mono, R(r.x, r.y + 90, r.w, 30), st->reveal ? st->target : "", COL_MUTED, ALIGN_CENTER);
        ui_label(R(r.x, r.y + r.h - 50, r.w, 40), &font_small,
                 player_busy() ? "playing ..." : "DIT: next group  |  DAH: reveal", COL_MUTED, ALIGN_CENTER);
        return;
    }

    char ch[2] = { st->target[0], 0 };
    bool show = st->reveal || st->mode == TRAINER_GIVE_RANDOM || st->mode == TRAINER_GIVE_AZ;
    if (show)
    {
        ui_label(R(r.x, r.y + 4, r.w, r.h - 40), &font_huge, ch, COL_TEXT, ALIGN_CENTER);
        char pp[32];
        const char *pat = morse_encode(st->target[0]);
        pattern_pretty(pat ? pat : "", pp, sizeof pp);
        if (st->feedback != FB_NONE)
            ui_label(R(r.x, r.y + r.h - 40, r.w, 30), &font_large, pp, COL_MUTED, ALIGN_CENTER);
    }
    else
    {
        ui_label(R(r.x, r.y + 4, r.w, r.h - 40), &font_huge, "?", COL_MUTED, ALIGN_CENTER);
        ui_label(R(r.x, r.y + r.h - 40, r.w, 30), &font_small, "listen and send it back", COL_MUTED, ALIGN_CENTER);
    }
}

/* ===================================================================== */
/*  ICR: setup screen                                                    */
/* ===================================================================== */

static bool s_icr_changed;

static void icr_enter(void)
{
    app_set_mode(APP_MODE_IDLE);
    s_icr_changed = false;
}

static void icr_leave(void)
{
    if (s_icr_changed)
        settings_save_now();
}

static void icr_frame(void)
{
    settings_t *s = &g_settings;

    if (ui_statusbar("ICR", true))
        screen_back();

    const int w = LCD_W - 2 * PAD;
    int y = CONTENT_Y + PAD;
    const int sh = 50;                          /* slider height */

    /* target response time, shown in ms (stored in 100 ms units) */
    int target = 100 * s->icr_target_100ms;
    if (ui_slider(R(PAD, y, w, sh), "Target response time", &target, 300, 3000, 100, "ms"))
    {
        s->icr_target_100ms = (uint8_t)(target / 100);
        s_icr_changed = true;
    }
    y += sh + 4;

    int group = s->icr_group;
    if (ui_slider(R(PAD, y, w, sh), "Characters at once", &group, 1, 5, 1, ""))
    {
        s->icr_group = (uint8_t)group;
        s_icr_changed = true;
    }
    y += sh + 4;

    int rounds = s->icr_rounds;
    if (ui_slider(R(PAD, y, w, sh), "Questions per round", &rounds, 5, 50, 5, ""))
    {
        s->icr_rounds = (uint8_t)rounds;
        s_icr_changed = true;
    }
    y += sh + 8;

    const int bw = (w - GAP) / 2;
    char buf[40];
    snprintf(buf, sizeof buf, "Characters: %u", (unsigned)strlen(s->letters));
    if (ui_button(R(PAD, y, bw, 44), ICON_ABC, buf, 0))
        screen_goto(SCR_LETTERS);

    if (ui_button(R(PAD + bw + GAP, y, bw, 44), ICON_PLAY, "Start", UI_FILLED))
    {
        scr_drill_set_mode(TRAINER_ICR);
        screen_goto(SCR_DRILL);
    }
}

const screen_t scr_icr = { icr_enter, icr_frame, icr_leave };

/* ===================================================================== */
/*  ICR: exercise                                                        */
/* ===================================================================== */

/* 1234 ms -> "1.23 s" */
static void fmt_seconds(char *out, size_t size, uint32_t ms)
{
    snprintf(out, size, "%u.%02u s", (unsigned)(ms / 1000u), (unsigned)((ms % 1000u) / 10u));
}

static void icr_panel(rect_t r, const trainer_state_t *st)
{
    ui_panel(r, COL_PANEL);
    char buf[40];

    if (st->icr_phase == ICR_DONE)
    {
        unsigned pct = st->total ? (100u * st->instant) / st->total : 0;
        ui_label(R(r.x, r.y + 8, r.w, 30), &font_bold, "Round finished", COL_TEXT, ALIGN_CENTER);
        snprintf(buf, sizeof buf, "%u %%", pct);
        ui_label(R(r.x, r.y + 44, r.w, 60), &font_large, buf, COL_ACCENT, ALIGN_CENTER);
        snprintf(buf, sizeof buf, "%u of %u instant", st->instant, st->total);
        ui_label(R(r.x, r.y + 112, r.w, 24), &font_normal, buf, COL_TEXT, ALIGN_CENTER);
        char t[16];
        fmt_seconds(t, sizeof t, st->correct ? st->sum_ms / st->correct : 0);
        snprintf(buf, sizeof buf, "average %s (target %u.%u s)", t,
                 (unsigned)(st->target_ms / 1000u), (unsigned)((st->target_ms % 1000u) / 100u));
        ui_label(R(r.x, r.y + 140, r.w, 24), &font_small, buf, COL_MUTED, ALIGN_CENTER);
        return;
    }

    const bool shown = (st->icr_phase == ICR_RATE || st->icr_phase == ICR_RESULT);
    const size_t n = strlen(st->target);
    char txt[16];
    if (shown)
        snprintf(txt, sizeof txt, "%s", st->target);
    else
    {
        /* hidden: one "?" per character */
        size_t k = 0;
        for (size_t i = 0; i < n && k + 2 < sizeof txt; i++)
        {
            if (i) txt[k++] = ' ';
            txt[k++] = '?';
        }
        txt[k] = '\0';
    }
    /* big font if it fits, otherwise the large one (groups of 4-5) */
    const font_t *tf = (gfx_text_width(&font_huge, txt) <= r.w - 16) ? &font_huge : &font_large;
    ui_label(R(r.x, r.y + 4, r.w, r.h - 110), tf, txt,
             shown ? COL_TEXT : COL_MUTED, ALIGN_CENTER);

    const char *hint = "";
    switch (st->icr_phase)
    {
    case ICR_PLAYING: hint = "listen ...";                       break;
    case ICR_LISTEN:  hint = "DIT or tap: I know it";            break;
    case ICR_RATE:    hint = n > 1 ? "all recognised?  DIT = yes, DAH = no"
                                   : "recognised?  DIT = yes, DAH = no"; break;
    default: break;
    }
    if (shown && n == 1)                        /* code pattern only for a single character */
    {
        char pp[32];
        const char *pat = morse_encode(st->target[0]);
        pattern_pretty(pat ? pat : "", pp, sizeof pp);
        ui_label(R(r.x, r.y + r.h - 106, r.w, 28), &font_large, pp, COL_MUTED, ALIGN_CENTER);
    }
    if (st->icr_phase != ICR_RESULT)
        ui_label(R(r.x, r.y + r.h - 78, r.w, 20), &font_small, hint, COL_MUTED, ALIGN_CENTER);

    /* reaction bar: the target is always at the middle mark */
    uint32_t t_ms = (st->icr_phase == ICR_LISTEN) ? trainer_icr_elapsed_ms()
                  : (shown ? st->reaction_ms : 0);
    float frac = st->target_ms ? (float)t_ms / (2.0f * (float)st->target_ms) : 0.0f;
    if (frac > 1.0f) frac = 1.0f;

    rect_t bar = R(r.x + 14, r.y + r.h - 40, r.w - 28, 12);
    gfx_fill_rrect(bar, 6, COL_BORDER);
    int fw = (int)(frac * (float)bar.w);
    if (fw >= bar.h)
        gfx_fill_rrect(R(bar.x, bar.y, fw, bar.h), 6, t_ms <= st->target_ms ? COL_GREEN : COL_ACCENT);
    gfx_fill(R(bar.x + bar.w / 2 - 1, bar.y - 4, 2, bar.h + 8), COL_TEXT);

    fmt_seconds(buf, sizeof buf, t_ms);
    gfx_text(&font_small, bar.x, r.y + r.h - 24, buf, COL_TEXT);
    char tt[24];
    fmt_seconds(tt, sizeof tt, st->target_ms);
    snprintf(buf, sizeof buf, "target %s", tt);
    gfx_text_in(&font_small, R(bar.x, r.y + r.h - 24, bar.w, 18), buf, COL_MUTED, ALIGN_RIGHT);
}

static void icr_drill_frame(const trainer_state_t *st)
{
    char title[40];
    snprintf(title, sizeof title, "ICR  %u / %u", (unsigned)(st->total < st->rounds ? st->total + 1 : st->rounds),
             (unsigned)st->rounds);
    if (ui_statusbar(title, true))
        screen_back();

    const int side_w = 156;
    rect_t big = R(PAD, CONTENT_Y + PAD, LCD_W - 2 * PAD - GAP - side_w, CONTENT_H - 2 * PAD);
    icr_panel(big, st);

    int x = big.x + big.w + GAP;
    int y = CONTENT_Y + PAD;
    char buf[32];

    /* main action of the current phase */
    const int bh = 58;
    switch (st->icr_phase)
    {
    case ICR_LISTEN:
        if (ui_button(R(x, y, side_w, bh), ICON_CHECK, "Got it", UI_FILLED))
            trainer_icr_know();
        break;
    case ICR_RATE:
    {
        const int bw = (side_w - 6) / 2;
        if (ui_button(R(x, y, bw, bh), ICON_CHECK, NULL, UI_ICON_M))
            trainer_icr_rate(true);
        if (ui_button(R(x + bw + 6, y, bw, bh), ICON_X, NULL, UI_ICON_M))
            trainer_icr_rate(false);
        break;
    }
    case ICR_RESULT:
    {
        rect_t fb = R(x, y, side_w, bh);
        if (st->feedback == FB_CORRECT)
        {
            gfx_rrect(fb, RADIUS, COL_OK_BG, COL_OK_BORDER, 1);
            gfx_icon(ICON_CHECK, ICON_M, fb.x + 12, fb.y + 15, COL_OK_TEXT);
            gfx_text(&font_bold, fb.x + 48, fb.y + 20, st->icr_fast ? "Instant" : "Too slow", COL_OK_TEXT);
        }
        else
        {
            gfx_rrect(fb, RADIUS, COL_ERR_BG, COL_ERR_BORDER, 1);
            gfx_icon(ICON_X, ICON_M, fb.x + 12, fb.y + 15, COL_ERR_TEXT);
            gfx_text(&font_bold, fb.x + 48, fb.y + 20, "Missed", COL_ERR_TEXT);
        }
        break;
    }
    case ICR_DONE:
        if (ui_button(R(x, y, side_w, bh), ICON_REFRESH, "Again", UI_FILLED))
            trainer_next();
        break;
    default:                                   /* playing */
        gfx_rrect(R(x, y, side_w, bh), RADIUS, COL_BG, COL_BORDER, 1);
        ui_label(R(x, y, side_w, bh), &font_small, "listen ...", COL_MUTED, ALIGN_CENTER);
        break;
    }
    y += bh + 8;

    /* score */
    gfx_text(&font_small, x, y, "Instant hits", COL_MUTED);
    y += 16;
    snprintf(buf, sizeof buf, "%u", st->instant);
    int ex = gfx_text(&font_large, x, y, buf, COL_TEXT);
    unsigned pct = st->total ? (100u * st->instant) / st->total : 0;
    snprintf(buf, sizeof buf, "/ %u  ·  %u %%", st->total, pct);
    gfx_text(&font_small, ex + 6, y + 10, buf, COL_MUTED);
    y += 44;

    char t[16];
    fmt_seconds(t, sizeof t, st->correct ? st->sum_ms / st->correct : 0);
    gfx_text(&font_small, x, y, "Average time", COL_MUTED);
    gfx_text(&font_bold, x, y + 16, t, COL_TEXT);

    /* repeat / skip */
    const int bw = (side_w - 6) / 2, by = CONTENT_Y + CONTENT_H - PAD - 44;
    if (ui_button(R(x, by, bw, 44), ICON_REPEAT, NULL, 0))
        trainer_repeat();
    if (ui_button(R(x + bw + 6, by, bw, 44), ICON_SKIP_FWD, NULL, 0))
        trainer_next();
}

static void drill_frame(void)
{
    const trainer_state_t *st = trainer_state();
    if (st->mode == TRAINER_ICR)
    {
        icr_drill_frame(st);
        return;
    }
    if (ui_statusbar(trainer_mode_name(st->mode), true))
        screen_back();

    const int side_w = 156;
    rect_t big = R(PAD, CONTENT_Y + PAD, LCD_W - 2 * PAD - GAP - side_w, CONTENT_H - 2 * PAD);
    draw_big_letter(big, st);

    int x = big.x + big.w + GAP;
    int y = CONTENT_Y + PAD;

    /* feedback */
    rect_t fb = R(x, y, side_w, 58);
    if (st->feedback == FB_CORRECT)
    {
        gfx_rrect(fb, RADIUS, COL_OK_BG, COL_OK_BORDER, 1);
        gfx_icon(ICON_CHECK, ICON_M, fb.x + 12, fb.y + 15, COL_OK_TEXT);
        gfx_text(&font_bold, fb.x + 48, fb.y + 20, "Correct", COL_OK_TEXT);
    }
    else if (st->feedback == FB_WRONG)
    {
        char buf[24];
        gfx_rrect(fb, RADIUS, COL_ERR_BG, COL_ERR_BORDER, 1);
        gfx_icon(ICON_X, ICON_M, fb.x + 12, fb.y + 15, COL_ERR_TEXT);
        snprintf(buf, sizeof buf, "Wrong: %c", st->answer ? st->answer : '?');
        gfx_text(&font_bold, fb.x + 48, fb.y + 20, buf, COL_ERR_TEXT);
    }
    else
    {
        gfx_rrect(fb, RADIUS, COL_BG, COL_BORDER, 1);
        ui_label(fb, &font_small, st->mode == TRAINER_HEAR ? "listen" : "use the paddle", COL_MUTED, ALIGN_CENTER);
    }
    y += 58 + 8;

    /* current input */
    char pat[MORSE_MAX_ELEMENTS + 1];
    keyer_get_pattern(pat, sizeof pat);
    gfx_text(&font_small, x, y, "Input", COL_MUTED);
    y += 18;
    gfx_rrect(R(x, y, side_w, 32), 6, COL_TEXTAREA, COL_BORDER, 1);
    gfx_text_in(&font_mono, R(x + 8, y, side_w - 16, 32), pat, COL_RX, ALIGN_LEFT);
    y += 32 + 8;

    /* score */
    char buf[32];
    gfx_text(&font_small, x, y, "Score", COL_MUTED);
    y += 16;
    snprintf(buf, sizeof buf, "%u", st->correct);
    int ex = gfx_text(&font_large, x, y, buf, COL_TEXT);
    unsigned pct = st->total ? (100u * st->correct) / st->total : 0;
    snprintf(buf, sizeof buf, "/ %u  ·  %u %%", st->total, pct);
    gfx_text(&font_small, ex + 6, y + 10, buf, COL_MUTED);

    /* buttons */
    int bh = 44, bw = (side_w - 2 * 6) / 3;
    int by = CONTENT_Y + CONTENT_H - PAD - bh;
    if (ui_button(R(x, by, bw, bh), st->reveal ? ICON_EYE_OFF : ICON_EYE, NULL, 0))
        trainer_toggle_reveal();
    if (ui_button(R(x + bw + 6, by, bw, bh), ICON_REPEAT, NULL, 0))
        trainer_repeat();
    if (ui_button(R(x + 2 * (bw + 6), by, bw, bh), ICON_SKIP_FWD, NULL, 0))
        trainer_next();
}

const screen_t scr_drill = { drill_enter, drill_frame, drill_leave };
