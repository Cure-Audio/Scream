#pragma once
#include "common.h"
#include <cplug.h>
#include <linked_arena.h>
#include <stdint.h>
#include <xhl/array2.h>
#include <xhl/thread.h>
#include <xhl/vector.h>

#include "libs/adsr.h"
#include <param_smoothing.h>

#include "im_points.h"
#include "libs/ADAA.h"

// Only 14 params. Every file that includes parameters.h must agree on this, so it's only included here
#define CPARAMS_MAX_PARAMS 64
#include <cplug_extensions/parameters.h>

typedef enum ParamID
{
    PARAM_CUTOFF,
    PARAM_SCREAM,
    PARAM_RESONANCE,
    PARAM_INPUT_GAIN,
    PARAM_WET,
    PARAM_OUTPUT_GAIN,

    PARAM_PATTERN_LFO_1,
    PARAM_PATTERN_LFO_2,
    PARAM_RATE_TYPE_LFO_1,
    PARAM_RATE_TYPE_LFO_2,
    PARAM_SYNC_RATE_LFO_1,
    PARAM_SYNC_RATE_LFO_2,
    PARAM_SEC_RATE_LFO_1,
    PARAM_SEC_RATE_LFO_2,
    // PARAM_RETRIG_LFO_1, // Deprecated. See state.c for details
    // PARAM_RETRIG_LFO_2,
    PARAM_COUNT,
} ParamID;

#ifndef NDEBUG
static const char* PARAM_STR[] = {
    "PARAM_CUTOFF",
    "PARAM_SCREAM",
    "PARAM_RESONANCE",
    "PARAM_INPUT_GAIN",
    "PARAM_WET",
    "PARAM_OUTPUT_GAIN",
    "PARAM_PATTERN_LFO_1",
    "PARAM_PATTERN_LFO_2",
    "PARAM_RATE_TYPE_LFO_1",
    "PARAM_RATE_TYPE_LFO_2",
    "PARAM_SYNC_RATE_LFO_1",
    "PARAM_SYNC_RATE_LFO_2",
    "PARAM_SEC_RATE_LFO_1",
    "PARAM_SEC_RATE_LFO_2",
    // "PARAM_RETRIG_LFO_1",
    // "PARAM_RETRIG_LFO_2",
};
_Static_assert(ARRLEN(PARAM_STR) == PARAM_COUNT, "");
#endif

#define RANGE_INPUT_GAIN_MIN -72.0
#define RANGE_INPUT_GAIN_MAX 24.0

#define RANGE_OUTPUT_GAIN_MIN -24.0
#define RANGE_OUTPUT_GAIN_MAX 0

enum
{
    NUM_AUTOMATABLE_PARAMS = PARAM_WET + 1,

    NUM_LFO_PATTERNS = 8,

    MAX_PATTERN_LENGTH_PATTERNS = 16,

    GUI_INIT_WIDTH  = 960,
    GUI_INIT_HEIGHT = 420,

    GUI_MIN_WIDTH  = 640,
    GUI_MIN_HEIGHT = 240,

    EVENT_QUEUE_SIZE = 256,
    EVENT_QUEUE_MASK = 255,
};

typedef enum LFOLoopType
{
    // Not retrig behaviour. Phase wraps when it reaches 100%
    LFO_LOOP,
    // Resets LFO phase to 0% when audio peaks and MIDI note on events are detected. Phase wraps when it reaches 100%
    LFO_RETRIG,
    // Resets LFO phase to 0% when audio peaks and MIDI note on events are detected. Phase holds when it reaches 100%
    LFO_ONE_SHOT,
    NUM_LOOP_TYPES,
} LFOLoopType;

typedef enum LFORate
{
    LFO_RATE_4_BARS,
    LFO_RATE_2_BARS,
    LFO_RATE_1_BAR,
    LFO_RATE_3_4,
    LFO_RATE_2_3,
    LFO_RATE_1_2,
    LFO_RATE_3_8,
    LFO_RATE_1_3,
    LFO_RATE_1_4,
    LFO_RATE_3_16,
    LFO_RATE_1_6,
    LFO_RATE_1_8,
    LFO_RATE_1_12,
    LFO_RATE_1_16,
    LFO_RATE_1_24,
    LFO_RATE_1_32,
    LFO_RATE_1_48,
    LFO_RATE_1_64,
    LFO_RATE_COUNT,
} LFORate;
static const char* LFO_RATE_NAMES[] = {
    "4 Bars",
    "2 Bars",
    "1 Bar",
    "3 / 4",
    "2 / 3",
    "1 / 2",
    "3 / 8",
    "1 / 3",
    "1 / 4",
    "3 / 16",
    "1 / 6",
    "1 / 8",
    "1 / 12",
    "1 / 16",
    "1 / 24",
    "1 / 32",
    "1 / 48",
    "1 / 64",
};
_Static_assert(ARRLEN(LFO_RATE_NAMES) == LFO_RATE_COUNT, "");

// NOTE: the GUI will display a point on the right edge. This does not represent the final point in this array. We
// calculate that point at runtime based off of the first point
typedef struct LFOPoints
{
    uint32_t count;
    // x: 0-pattern_length, in beat time
    // y: 0-1
    // skew: 0-1, default 0.5
    xvec3f points[IMP_MAX_POINTS];
} LFOPoints;

typedef struct LFOPattern
{
    LFOPoints main; // [main]
    LFOPoints slots[3];

    xatomic_u32 middle;
    uint32_t    back;  // [main]
    uint32_t    front; // [audio]
} LFOPattern;

// [Main] Sets up the slots, and publishes `main`
void lfo_pattern_init(LFOPattern* pat);
// [Main] Sends `main` to audio
void lfo_pattern_publish(LFOPattern* pat);
// [Audio] The newest points main has published. Valid until the next call
const LFOPoints* lfo_pattern_read(LFOPattern* pat);

typedef struct LFO
{
    LFOPattern patterns[NUM_LFO_PATTERNS];

    double phase;

    int grid_x[NUM_LFO_PATTERNS];
    // (deprecated. Might remove later)
    int grid_y[NUM_LFO_PATTERNS];
} LFO;

typedef struct Plugin
{
    LinkedArena*      audio_arena;
    CplugHostContext* cplug_ctx;

#ifndef NDEBUG
    uint64_t num_process_callbacks;
#endif // DEBUG

    void*   gui;
    int     width, height; // retained gui size
    bool    lfo_section_open;
    uint8_t selected_lfo_idx;
    bool    autogain_on;         // default on
    bool    midi_keytracking_on; // default off
    int     keytracking_last_midi_note;

    LFOLoopType lfo_loop_type[2]; // default LFO_RETRIG

    enum IMPShapeType lfo_shape_idx;
    xvec2f            last_lfo_amount;

    // two floats, stored as a u64
    xatomic_u64 gui_input_peak_gain;

    xvec2f _gui_input_last_peak;
    int    _gui_input_read_count[2];

    CParams* params;

    // Plugin data
    double   sample_rate;
    uint32_t max_block_size;

    bool   playhead_was_playing;
    double last_playhead_beats;

    float      retrig_detection;
    xatomic_u8 gui_retrig_flag;

    LFO lfos[2];

    double bpm;
    double beat_position;
    double beat_inc;

    // left channel is lfo 1, right is lfo 2
    xvec2f lfo_mod_amounts[NUM_AUTOMATABLE_PARAMS];

    struct FilterState
    {
        float autogain_last_peak;  // used for peak detector. lazy way to smooth out the 'average volume' of a signal
        SmoothedValue autogain_dB; // applied to signal
        ADSR autogain_adsr; // rushed hackjob to help smooth out pops when new signals start playing at a low gain, but
                            // then become loud. eg. a kick sound have a loud attack, but always has a few samples
                            // before its at maximum volume. For an autogain looking to boost the "average loudness" of
                            // signal, the average loudness will begin way too loud for signals like a kick. So we need
                            // an "attack"

        SmoothedValue values[NUM_AUTOMATABLE_PARAMS];

        Tanh_ADAA2 tanh_1;
        Tanh_ADAA2 tanh_2;

        float fb_yn_1;   // y n-1. Used in feedback loop to get overdriven sound
        float peak_xn_1; // x n-1. Used by peak detector to gate feedback and prevent ringing

        float lp[2];
        float hp[2];
    } state[2];
    SmoothedValue output_gain;

    // Event stuff

    // GUI -> audio. SPSC queue. MIDI only: parameters go through p->params
    cplug_atomic_i32 queue_audio_head;
    cplug_atomic_i32 queue_audio_tail;
    union CplugEvent queue_audio_events[EVENT_QUEUE_SIZE];
} Plugin;

// [Main thread] Live instances, so the platform timer can pump each one's parameter events
void plugin_register(Plugin* p);
void plugin_unregister(Plugin* p);
// [Main thread] Called by the platform timer
void dequeue_global_events();
// [Main thread] Tells the host about GUI edits and loads, and passes every changed param to the GUI.
// Returns true if any param changed
bool main_param_events(Plugin* p);

bool is_main_thread();

// [Main thread]
void send_to_audio_event_queue(Plugin* p, const CplugEvent* event);

// [Main thread] Clamps to the param's range. Inside a gesture (cparams_gui_begin/end) it's part of that gesture,
// otherwise it's a one-off edit
void param_set(Plugin* p, ParamID id, double value);

typedef xvecu  plugin_version;
plugin_version parse_plugin_version(const char* version_string);