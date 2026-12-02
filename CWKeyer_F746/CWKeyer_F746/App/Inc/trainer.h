/**
 * @file    trainer.h
 * @brief   Morse trainer (port of the ESP trainer screens), main loop context.
 */
#ifndef TRAINER_H
#define TRAINER_H

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
    TRAINER_HEAR = 0,       /**< listen to groups: DIT next, DAH reveal         */
    TRAINER_GIVE_RANDOM,    /**< letter is shown, user keys it                  */
    TRAINER_GIVE_AZ,        /**< A..Z in order, user keys it                    */
    TRAINER_ICR,            /**< instant character recognition (listen only)    */
    TRAINER_MODE_COUNT
} trainer_mode_t;

typedef enum
{
    FB_NONE = 0,
    FB_CORRECT,
    FB_WRONG,
} trainer_feedback_t;

/** ICR sequence: PLAYING -> LISTEN (timer runs) -> RATE (revealed) -> RESULT -> next */
typedef enum
{
    ICR_PLAYING = 0,        /**< character is being played                      */
    ICR_LISTEN,             /**< played, reaction timer running, DIT = "I know" */
    ICR_RATE,               /**< revealed, DIT = recognised, DAH = not          */
    ICR_RESULT,             /**< short feedback before the next character       */
    ICR_DONE,               /**< round finished, summary                        */
} icr_phase_t;

typedef struct
{
    trainer_mode_t     mode;
    char               target[12];   /**< expected letter or played group  */
    char               answer;       /**< last keyed character             */
    trainer_feedback_t feedback;
    bool               reveal;       /**< show letter / group              */
    uint16_t           correct;
    uint16_t           total;

    /* ICR only */
    icr_phase_t        icr_phase;
    bool               icr_fast;     /**< last rating: recognised within target */
    uint16_t           instant;      /**< recognised within the target time      */
    uint16_t           rounds;       /**< questions (characters or groups) per round */
    uint32_t           target_ms;    /**< target response time                   */
    uint32_t           reaction_ms;  /**< last reaction time                     */
    uint32_t           sum_ms;       /**< sum of reaction times of recognised chars (average = sum_ms / correct) */
} trainer_state_t;

void trainer_start(trainer_mode_t mode);
void trainer_stop(void);
void trainer_next(void);
void trainer_repeat(void);                 /**< play target again            */
void trainer_toggle_reveal(void);
void trainer_on_keyed_char(char c);        /**< keyed character from paddles */
void trainer_on_keyed_element(char e);     /**< first paddle element ('.' / '-'), ICR answers */
void trainer_poll(void);                   /**< feedback timer, main loop    */
const trainer_state_t *trainer_state(void);
const char *trainer_mode_name(trainer_mode_t m);

/* ICR (also usable from the touch screen) */
void     trainer_icr_know(void);           /**< "I know it": stops the timer, reveals */
void     trainer_icr_rate(bool recognised);/**< self rating after the reveal          */
uint32_t trainer_icr_elapsed_ms(void);     /**< live timer while ICR_LISTEN           */

#endif
