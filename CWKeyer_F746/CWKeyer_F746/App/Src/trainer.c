/**
 * @file    trainer.c
 * @brief   Trainer logic. The ESP version blocked for 1 s after an answer
 *          (delay(1000)); here a non-blocking feedback timer is used.
 */
#include "trainer.h"
#include "player.h"
#include "port.h"
#include "settings.h"
#include <string.h>

#define FEEDBACK_MS  1000u

static trainer_state_t s_st;
static bool            s_active;
static int8_t          s_az_pos = -1;
static uint32_t        s_fb_time;
static char            s_play_buf[16];

static const char *letters(void)
{
    if (g_settings.letters[0] == '\0')
        return "ABCDEFGHIJKLMNOPQRSTUVWXYZ";      /* fallback as in ESP version */
    return g_settings.letters;
}

static char random_letter(void)
{
    const char *l = letters();
    uint32_t n = (uint32_t)strlen(l);
    return l[port_random() % n];
}

static void play(const char *txt)
{
    strncpy(s_play_buf, txt, sizeof(s_play_buf) - 1);
    s_play_buf[sizeof(s_play_buf) - 1] = '\0';
    player_start(s_play_buf, (uint32_t)strlen(s_play_buf));
}

static void new_question(void)
{
    s_st.feedback = FB_NONE;
    s_st.answer   = 0;

    switch (s_st.mode)
    {
    case TRAINER_HEAR:
    {
        uint8_t n = g_settings.group_len;
        if (n > sizeof(s_st.target) - 1) n = sizeof(s_st.target) - 1;
        for (uint8_t i = 0; i < n; i++)
            s_st.target[i] = random_letter();
        s_st.target[n] = '\0';
        s_st.reveal    = false;
        play(s_st.target);
        break;
    }
    case TRAINER_GIVE_RANDOM:
        s_st.target[0] = random_letter();
        s_st.target[1] = '\0';
        s_st.reveal    = true;
        break;

    case TRAINER_GIVE_AZ:
        if (++s_az_pos > 25) s_az_pos = 0;
        s_st.target[0] = (char)('A' + s_az_pos);
        s_st.target[1] = '\0';
        s_st.reveal    = true;
        break;

    case TRAINER_ICR:
        if (s_st.total >= s_st.rounds)
        {
            s_st.icr_phase = ICR_DONE;        /* round finished -> summary */
            s_st.reveal    = false;
            break;
        }
        {
            uint8_t n = g_settings.icr_group;     /* 1..5 characters at once */
            if (n < 1) n = 1;
            if (n > 5) n = 5;
            for (uint8_t i = 0; i < n; i++)
                s_st.target[i] = random_letter();
            s_st.target[n] = '\0';
        }
        s_st.reveal    = false;
        s_st.icr_phase = ICR_PLAYING;         /* timer starts when playback ends */
        play(s_st.target);
        break;

    default:
        break;
    }
}

void trainer_start(trainer_mode_t mode)
{
    memset(&s_st, 0, sizeof(s_st));
    s_st.mode = mode;
    s_az_pos  = -1;
    s_active  = true;
    s_st.rounds    = g_settings.icr_rounds;
    s_st.target_ms = 100u * g_settings.icr_target_100ms;
    new_question();
}

void trainer_stop(void)
{
    s_active = false;
    player_stop();
}

void trainer_next(void)
{
    if (!s_active)
        return;
    if (s_st.mode == TRAINER_ICR && s_st.icr_phase == ICR_DONE)
    {
        /* start a new round with the current settings */
        s_st.correct = s_st.total = s_st.instant = 0;
        s_st.sum_ms  = 0;
        s_st.rounds    = g_settings.icr_rounds;
        s_st.target_ms = 100u * g_settings.icr_target_100ms;
    }
    new_question();
}

void trainer_repeat(void)
{
    if (!s_active)
        return;
    if (s_st.mode == TRAINER_ICR)
    {
        if (s_st.icr_phase == ICR_LISTEN)
            s_st.icr_phase = ICR_PLAYING;     /* timer restarts after playback */
        else if (s_st.icr_phase != ICR_PLAYING && s_st.icr_phase != ICR_RATE)
            return;
    }
    play(s_st.target);
}

void trainer_toggle_reveal(void)
{
    if (s_st.mode != TRAINER_ICR)             /* ICR reveals via "I know it" */
        s_st.reveal = !s_st.reveal;
}

/* ---- ICR ---------------------------------------------------------------- */

#define ICR_RESULT_MS  700u     /* feedback time before the next character     */
#define ICR_LOCK_MS    500u     /* ignore paddle repeats right after an answer */

static uint32_t s_icr_start;    /* start of the reaction timer                 */
static uint32_t s_icr_lock;     /* time of the last accepted answer            */

uint32_t trainer_icr_elapsed_ms(void)
{
    if (s_st.icr_phase != ICR_LISTEN)
        return 0;
    return (uint32_t)(port_millis() - s_icr_start);
}

void trainer_icr_know(void)
{
    if (!s_active || s_st.mode != TRAINER_ICR || s_st.icr_phase != ICR_LISTEN)
        return;
    s_st.reaction_ms = (uint32_t)(port_millis() - s_icr_start);
    s_st.reveal      = true;
    s_st.icr_phase   = ICR_RATE;
    s_icr_lock       = port_millis();
}

void trainer_icr_rate(bool recognised)
{
    if (!s_active || s_st.mode != TRAINER_ICR || s_st.icr_phase != ICR_RATE)
        return;

    s_st.total++;
    s_st.icr_fast = false;
    if (recognised)
    {
        s_st.correct++;
        s_st.sum_ms += s_st.reaction_ms;
        if (s_st.reaction_ms <= s_st.target_ms)
        {
            s_st.instant++;
            s_st.icr_fast = true;
        }
    }
    s_st.feedback  = recognised ? FB_CORRECT : FB_WRONG;
    s_st.icr_phase = ICR_RESULT;
    s_icr_lock     = port_millis();
    s_fb_time      = s_icr_lock;
}

void trainer_on_keyed_element(char e)
{
    if (!s_active || s_st.mode != TRAINER_ICR)
        return;
    if ((uint32_t)(port_millis() - s_icr_lock) < ICR_LOCK_MS)
        return;

    if (s_st.icr_phase == ICR_LISTEN)
        trainer_icr_know();                   /* any first element = "I know it" */
    else if (s_st.icr_phase == ICR_RATE)
        trainer_icr_rate(e == '.');           /* dit = yes, dah = no             */
}

void trainer_on_keyed_char(char c)
{
    if (!s_active || s_st.mode == TRAINER_ICR || s_st.feedback != FB_NONE)
        return;

    if (s_st.mode == TRAINER_HEAR)
    {
        /* dit (E) continues with the next group; dah (T) reveals it */
        if (c == 'E')
            new_question();
        else if (c == 'T')
            s_st.reveal = true;
        return;
    }

    s_st.answer = c;
    s_st.total++;
    if (c == s_st.target[0])
    {
        s_st.correct++;
        s_st.feedback = FB_CORRECT;
    }
    else
    {
        s_st.feedback = FB_WRONG;
        play(s_st.target);                    /* play correct letter */
    }
    s_st.reveal = true;
    s_fb_time   = port_millis();
}

void trainer_poll(void)
{
    if (s_active && s_st.mode == TRAINER_ICR)
    {
        if (s_st.icr_phase == ICR_PLAYING && !player_busy())
        {
            s_st.icr_phase = ICR_LISTEN;
            s_icr_start    = port_millis();
        }
        else if (s_st.icr_phase == ICR_RESULT &&
                 (uint32_t)(port_millis() - s_fb_time) >= ICR_RESULT_MS)
        {
            new_question();
        }
        return;
    }

    if (!s_active || s_st.feedback == FB_NONE)
        return;
    if (player_busy())
        s_fb_time = port_millis();            /* wait until correction is played */
    if ((uint32_t)(port_millis() - s_fb_time) >= FEEDBACK_MS)
        new_question();
}

const trainer_state_t *trainer_state(void)
{
    return &s_st;
}

const char *trainer_mode_name(trainer_mode_t m)
{
    static const char *const names[TRAINER_MODE_COUNT] =
    {
        "Listen", "Send random", "Send A–Z", "ICR"
    };
    return (m < TRAINER_MODE_COUNT) ? names[m] : "";
}
