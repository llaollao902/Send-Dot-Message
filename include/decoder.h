/* decoder.h -- streaming Morse decoder: audio samples in, text out.
 *
 * The same decoder serves a recorded WAV file and the live microphone: audio is
 * pushed in with mw_decoder_feed() in blocks of any size and the decoded text
 * grows as the beeps are understood.
 */
#ifndef MW_DECODER_H
#define MW_DECODER_H

#include "morsewave.h"

#define MW_DEC_MAX_TEXT 65536
#define MW_DEC_LOG      12          /* recent letters kept for the live display */
#define MW_DEC_MAX_BEEPS 16         /* beeps kept for the letter being built    */

typedef struct {
    uint32_t rate;          /* sample rate of the audio that will be fed       */
    double   tone_hz;       /* pitch of the beeps to listen for                */
    int      sensitivity;   /* 1 (strict) .. 9 (very sensitive); 5 = normal    */
    double   initial_wpm;   /* first guess of the sender's speed               */
} mw_dec_cfg_t;

typedef struct { char pattern[MW_DEC_MAX_BEEPS + 1]; char ch; } mw_dec_letter_t;

#define MW_DEC_HIST 24              /* runs used to estimate the sender's speed */
#define MW_DEC_MAX_FRAME 1024       /* samples in 5 ms at the highest rate (192 kHz) */
#define MW_DEC_UNIT_BINS 160        /* log-spaced unit values tried by the speed fit */

typedef struct mw_decoder {
    /* ---- results the user interface reads ---------------------------------- */
    char     text[MW_DEC_MAX_TEXT];     /* everything decoded so far            */
    size_t   text_len;
    int      tone_on;                   /* a beep is being heard right now      */
    double   rms_dbfs;                  /* loudness of the input (decaying peak)*/
    double   tone_dbfs;                 /* strength of the beep tone, last frame*/
    double   noise_dbfs;                /* background level between beeps       */
    double   unit_ms, wpm;              /* current estimate of the sender's speed */
    unsigned beeps, letters, unknown_letters, words;
    char     partial[MW_DEC_MAX_BEEPS + 1]; /* dots/dashes of the letter in progress */
    double   seconds_since_tone;        /* time since the last beep was heard   */
    double   seconds_fed;               /* audio processed so far               */
    mw_dec_letter_t log[MW_DEC_LOG];    /* the last letters, oldest first       */
    int      log_count;

    /* ---- internal state ------------------------------------------------------
     * See docs/MORSE.md for the algorithm. */
    mw_dec_cfg_t cfg;                   /* settings it was created with         */
    uint32_t rate;
    double   tone_hz;

    /* framing: 5 ms of audio at a time */
    double   coeff;                     /* Goertzel 2*cos(2*pi*tone/rate)       */
    uint32_t frame_len;                 /* samples per frame                    */
    uint32_t frame_fill;
    int16_t  frame[MW_DEC_MAX_FRAME];
    double   frame_sec;                 /* exact length of one frame            */
    uint64_t samples_fed;

    /* beep or not (amplitudes in sample units, 32768 = full scale) */
    double   abs_floor;                 /* quietest tone accepted               */
    double   min_dominance;             /* share of the frame energy at the pitch */
    double   noise_ratio;               /* tone must exceed noise * this        */
    double   peak, peak_decay;          /* loudest recent beep, decaying        */
    double   beep_max;                  /* loudest frame of the beep in progress */
    double   noise;                     /* tone level between beeps             */
    double   level, level_decay;        /* decaying peak loudness (rms_dbfs)    */

    /* runs of on/off frames */
    uint64_t hist;                      /* on/off frames, bit 0 = newest        */
    int      state;                     /* confirmed: 1 = beep, 0 = silence     */
    uint64_t frame_no;                  /* frames processed                     */
    uint64_t state_start;               /* first frame of the current run       */
    uint64_t gap_start;                 /* first frame of the silence before it */
    uint64_t last_tone_end;
    uint32_t min_beep;                  /* shorter beeps are noise (frames)     */

    /* timing: the sender's unit, fitted on the recent runs */
    double   unit;                      /* frames                               */
    double   run_log[MW_DEC_HIST];      /* log of each run length               */
    uint8_t  run_tone[MW_DEC_HIST];
    unsigned run_n, run_next;
    uint32_t unit_votes[MW_DEC_UNIT_BINS]; /* every estimate so far, for the typical speed */

    /* the letter being built */
    uint32_t cur[MW_DEC_MAX_BEEPS];     /* beep lengths in frames               */
    unsigned cur_n;
    int      cur_overflow;
} mw_decoder_t;

void mw_dec_cfg_default(mw_dec_cfg_t *c);

mw_decoder_t *mw_decoder_new(const mw_dec_cfg_t *cfg);   /* NULL on bad cfg / memory */
void mw_decoder_free(mw_decoder_t *d);
void mw_decoder_reset(mw_decoder_t *d);                  /* forget text and timing   */
void mw_decoder_feed(mw_decoder_t *d, const int16_t *samples, size_t n);
void mw_decoder_finish(mw_decoder_t *d);                 /* end of input: flush last letter */

/* One-shot helper: decodes a whole buffer.  *text is malloc'd (free it).
 * Because the whole recording is available, it runs twice: the first pass
 * learns the sender's typical speed, the second pass starts from that speed so
 * even the first letters are read correctly (a live decoder has to guess). */
int mw_decode_samples(const int16_t *x, size_t n, const mw_dec_cfg_t *cfg,
                      char **text, mw_decoder_t **final_state /* optional */);

/* Finds the pitch (Hz) of the strongest steady tone in a recording, 300..2500 Hz,
 * by scanning with the Goertzel routine; returns 0 if the audio holds no signal. */
double mw_detect_tone_hz(const int16_t *x, size_t n, uint32_t rate);

#endif
