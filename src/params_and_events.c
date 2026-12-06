#include "plugin.h"
#include <stdio.h>
#include <xhl/maths.h>
#include <xhl/string.h>

#if defined(__APPLE__) || defined(__EMSCRIPTEN__)
#define strcmpi my_strcmpi
#include <ctype.h>
bool my_strcmpi(const char* a, const char* ext)
{
    int i;
    for (i = 0; a[i] != 0 && tolower(a[i]) == ext[i]; i++)
        ;
    return a[i] == ext[i];
}
#endif

// Implementation of the parameter store. Its asserts are logged in debug builds, never fatal
#define CPARAMS_ASSERT(cond) CPLUG_LOG_ASSERT(cond)
#define CPLUG_PARAMETERS_IMPL
#include <cplug_extensions/parameters.h>

// Main thread only
static Plugin** g_plugins = NULL;

void plugin_register(Plugin* p)
{
    CPLUG_LOG_ASSERT(is_main_thread());
    xarr_push(g_plugins, p);
}

void plugin_unregister(Plugin* p)
{
    CPLUG_LOG_ASSERT(is_main_thread());
    size_t n = xarr_len(g_plugins);
    for (size_t i = 0; i < n; i++)
    {
        if (g_plugins[i] == p)
        {
            g_plugins[i] = g_plugins[n - 1];
            xarr_header(g_plugins)->length--;
            break;
        }
    }
    if (xarr_len(g_plugins) == 0)
    {
        xarr_free(g_plugins);
        g_plugins = NULL;
    }
}

void dequeue_global_events()
{
    if (!is_main_thread())
    {
        log_error("[WARNING] Called dequeue_global_events off of the main thread");
        return;
    }
    for (size_t i = 0; i < xarr_len(g_plugins); i++)
        main_param_events(g_plugins[i]);
}

bool main_param_events(Plugin* p)
{
    CPLUG_LOG_ASSERT(is_main_thread());
    cparams_main_events_begin(p->params, p->cplug_ctx);

    bool     changed = false;
    uint32_t idx     = 0;
    while (cparams_main_events_next(p->params, &idx))
    {
        changed = true;
        if (p->gui)
        {
            extern void gui_handle_param_change(void* gui, ParamID paramid);
            gui_handle_param_change(p->gui, (ParamID)idx);
        }
    }
    return changed;
}

void send_to_audio_event_queue(Plugin* plugin, const CplugEvent* event)
{
    CPLUG_LOG_ASSERT(is_main_thread());
    int head                         = cplug_atomic_load_i32(&plugin->queue_audio_head) & EVENT_QUEUE_MASK;
    plugin->queue_audio_events[head] = *event;
    cplug_atomic_fetch_add_i32(&plugin->queue_audio_head, 1);
    cplug_atomic_fetch_and_i32(&plugin->queue_audio_head, EVENT_QUEUE_MASK);
}

static double param_clamp(uint32_t idx, double value)
{
    double range_min = 0, range_max = 1;
    cplug_getParameterRange(NULL, cplug_getParameterID(NULL, idx), &range_min, &range_max);
    return xm_clampd(value, range_min, range_max);
}

void param_set(Plugin* p, ParamID id, double value)
{
    CPLUG_LOG_ASSERT(is_main_thread());
    CPLUG_LOG_ASSERT_RETURN(id >= 0 && id < PARAM_COUNT, );
    value = param_clamp(id, value);
    // Don't bother the host with edits that change nothing
    if (value != cparams_get(p->params, id))
        cparams_gui_set(p->params, id, value);
}

const double SEC_EXPONENT_MIN = -6.643856189774724; // log2(SEC_EXPONENT_MIN) == 10ms
const double SEC_EXPONENT_MAX = 3;                  // log2(SEC_EXPONENT_MAX) == 8sec

double normalise_sec(double sec)
{
    double v2 = log2(sec);
    double v1 = xm_normd(v2, SEC_EXPONENT_MIN, SEC_EXPONENT_MAX);
    double v  = xm_clampd(v1, 0, 1);
    xassert(v == v);
    return v;
}

double denormalise_sec(double v)
{
    xassert(v == v);
    double v2 = xm_lerpd(v, SEC_EXPONENT_MIN, SEC_EXPONENT_MAX);
    double v3 = exp2(v2);
    return v3;
}

bool param_string_to_value(uint32_t param_id, const char* str, double* val)
{
    int ok = 0;

    switch ((ParamID)param_id)
    {
    case PARAM_CUTOFF:
        if ((ok = sscanf(str, "%lfHz", val)))
            *val = log(*val / 20.0) / log(2.0) / 10.0; // Normalise Hz
        break;
    case PARAM_SCREAM:
    case PARAM_RESONANCE:
    case PARAM_WET:
        if ((ok = sscanf(str, "%lf%%", val)))
            *val *= 0.01;
        break;
    case PARAM_INPUT_GAIN:
        if ((ok = sscanf(str, "%lfdB", val)))
            *val = xm_normd(*val, RANGE_INPUT_GAIN_MIN, RANGE_INPUT_GAIN_MAX);
        break;
    case PARAM_OUTPUT_GAIN:
        if ((ok = sscanf(str, "%lfdB", val)))
            *val = xm_normd(*val, RANGE_OUTPUT_GAIN_MIN, RANGE_OUTPUT_GAIN_MAX);
        break;
    case PARAM_PATTERN_LFO_1:
    case PARAM_PATTERN_LFO_2:
        if ((ok = sscanf(str, "%lf", val)))
            *val = xm_normd(*val, 1, NUM_LFO_PATTERNS);
        break;
    case PARAM_RATE_TYPE_LFO_1:
    case PARAM_RATE_TYPE_LFO_2:
    {
        if (ok == (strcmpi(str, "ms") == 0 || strcmpi(str, "s") == 0 || strcmpi(str, "sec") == 0))
            *val = 1;
        else if (ok == (strcmpi(str, "sync") == 0 || strcmpi(str, "beat") == 0 || strcmpi(str, "beats") == 0))
            *val = 0;
        break;
    }
    case PARAM_SYNC_RATE_LFO_1:
    case PARAM_SYNC_RATE_LFO_2:
    {
        for (int i = 0; i < LFO_RATE_COUNT; i++)
        {
            if (strcmp(LFO_RATE_NAMES[i], str))
            {
                *val = (double)i;
                break;
            }
        }
        break;
    }
    case PARAM_SEC_RATE_LFO_1:
    case PARAM_SEC_RATE_LFO_2:
    {
        double sec = 0;
        if ((ok = sscanf(str, "%lfs", val)))
            sec = *val;
        else if ((ok = sscanf(str, "%lfms", val)))
            sec = (*val) * 1000;

        if (ok)
            *val = normalise_sec(sec);
    }
    case PARAM_COUNT:
        break;
    }
    if (ok)
        *val = xm_clampd(*val, 0, 1);
    return ok;
}

int param_value_to_string(ParamID paramId, char* buf, size_t bufsize, double value)
{
    int n = 0;
    switch (paramId)
    {
    case PARAM_CUTOFF:
    {
        double Hz = 20 * pow(2, value * 10); // Denormalise Hz
        Hz        = xm_mind(Hz, 20000);
        n         = xtr_fmt(buf, bufsize, 0, "%.2lfHz", Hz);
        break;
    }
    case PARAM_SCREAM:
    case PARAM_RESONANCE:
    case PARAM_WET:
        n = xtr_fmt(buf, bufsize, 0, "%.2f%%", value * 100);
        break;
    case PARAM_INPUT_GAIN:
    {
        double dB = xm_lerpd(value, RANGE_INPUT_GAIN_MIN, RANGE_INPUT_GAIN_MAX);
        n         = xtr_fmt(buf, bufsize, 0, "%.2fdB", dB);
        break;
    }
    case PARAM_OUTPUT_GAIN:
    {
        double dB = xm_lerpd(value, RANGE_OUTPUT_GAIN_MIN, RANGE_OUTPUT_GAIN_MAX);
        n         = xtr_fmt(buf, bufsize, 0, "%.2fdB", dB);
        break;
    }
    case PARAM_PATTERN_LFO_1:
    case PARAM_PATTERN_LFO_2:
    {
        int num = xm_droundi(xm_lerpd(value, 1, NUM_LFO_PATTERNS));
        n       = xtr_fmt(buf, bufsize, 0, "%d", num);
        break;
    }
    case PARAM_RATE_TYPE_LFO_1:
    case PARAM_RATE_TYPE_LFO_2:
        if (value < 0.5)
            n = xtr_fmt(buf, bufsize, 0, "Sync");
        else
            n = xtr_fmt(buf, bufsize, 0, "ms");
        break;
    case PARAM_SYNC_RATE_LFO_1:
    case PARAM_SYNC_RATE_LFO_2:
    {
        int idx = xm_droundi(value);
        idx     = xm_clampi(idx, 0, LFO_RATE_COUNT - 1);
        n       = xtr_fmt(buf, bufsize, 0, "%s", LFO_RATE_NAMES[idx]);
        break;
    }
    case PARAM_SEC_RATE_LFO_1:
    case PARAM_SEC_RATE_LFO_2:
    {
        double      sec    = denormalise_sec(value);
        const char* fmtstr = NULL;
        if (sec < 0.01) // < 10ms
        {
            sec    *= 1000;
            fmtstr  = "%.3fms";
        }
        else if (sec < 0.1) // < 100ms
        {
            sec    *= 1000;
            fmtstr  = "%.2fms";
        }
        else if (sec < 1) // < 1sec
        {
            sec    *= 1000;
            fmtstr  = "%.1fms";
        }
        else
        {
            fmtstr = "%.2fs";
        }
        xassert(fmtstr);
        n = xtr_fmt(buf, bufsize, 0, fmtstr, sec);
        break;
    }
    case PARAM_COUNT:
        break;
    }
    return n;
}

bool param_id_is_valid(uint32_t paramId) { return paramId < PARAM_COUNT; }

//=====================================================================================

uint32_t cplug_getNumParameters(void* p) { return PARAM_COUNT; }
uint32_t cplug_getParameterID(void* p, uint32_t paramIndex) { return paramIndex; }
uint32_t cplug_getParameterFlags(void* p, uint32_t paramId) { return CPLUG_FLAG_PARAMETER_IS_AUTOMATABLE; }

// NOTE: AUv2 supports a max length of 52 bytes, VST3 128, CLAP 256
void cplug_getParameterName(void* p, uint32_t paramId, char* buf, size_t buflen)
{
    const char* str = "";
    // clang-format off
    static const char* NAMES[] =
    {
        "Cutoff",
        "Scream",
        "Resonance",
        "Input",
        "Wet",
        "Output",
        "LFO 1 Pattern",
        "LFO 2 Pattern",
        "LFO 1 Rate Type",
        "LFO 2 Rate Type",
        "LFO 1 Sync Rate",
        "LFO 2 Sync Rate",
        "LFO 1 ms Rate",
        "LFO 2 ms Rate",
    };
    // clang-format on
    _Static_assert(ARRLEN(NAMES) == PARAM_COUNT);
    if (param_id_is_valid(paramId))
    {
        str = NAMES[paramId];
    }
    xtr_fmt(buf, buflen, 0, "%s", str);
}

void cplug_getParameterRange(void* p, uint32_t paramId, double* min, double* max)
{
    xassert(min != max);
    *min = 0;
    *max = 1;
    if (paramId == PARAM_SYNC_RATE_LFO_1 || paramId == PARAM_SYNC_RATE_LFO_2)
        *max = LFO_RATE_COUNT - 1;
}

double cplug_getDefaultParameterValue(void* _p, uint32_t paramId)
{
    const Plugin* p = _p;
    double        v = 0.0;
    switch ((ParamID)paramId)
    {
    case PARAM_CUTOFF:
        v = 1;
        // v = xm_fast_normalise_Hz2(5000);
        break;
    case PARAM_SCREAM:
        v = 0.5;
        break;
    case PARAM_RESONANCE:
        v = 0.5;
        break;
    case PARAM_INPUT_GAIN:
        v = xm_normd(0, RANGE_INPUT_GAIN_MIN, RANGE_INPUT_GAIN_MAX);
        break;
    case PARAM_OUTPUT_GAIN:
    {
        double default_dB = p->cplug_ctx->type == CPLUG_PLUGIN_IS_STANDALONE ? -18 : -6;
        v                 = xm_normd(default_dB, RANGE_OUTPUT_GAIN_MIN, RANGE_OUTPUT_GAIN_MAX);
        break;
    }
    case PARAM_WET:
        v = 1;
        break;
    case PARAM_PATTERN_LFO_1:
    case PARAM_PATTERN_LFO_2:
    case PARAM_RATE_TYPE_LFO_1:
    case PARAM_RATE_TYPE_LFO_2:
        // v = 0;
        break;
    case PARAM_SYNC_RATE_LFO_1:
    case PARAM_SYNC_RATE_LFO_2:
        v = LFO_RATE_1_4;
        break;
    case PARAM_SEC_RATE_LFO_1:
    case PARAM_SEC_RATE_LFO_2:
        v = normalise_sec(0.25); // 250ms
        break;
    case PARAM_COUNT:
        break;
    }
    return v;
}

// [Any thread]
double cplug_getParameterValue(void* _p, uint32_t paramId)
{
    Plugin*    p     = _p;
    uint32_t   idx   = 0;
    const bool known = cparams_index_of(p->params, paramId, &idx);
    CPLUG_LOG_ASSERT(known);
    return known ? cparams_get(p->params, idx) : 0;
}

// [Any thread] Host writes that aren't tied to a sample position. Ignored while the GUI is editing that param
void cplug_setParameterValue(void* _p, uint32_t paramId, double value)
{
    Plugin*    p      = _p;
    uint32_t   idx    = 0;
    const bool known  = cparams_index_of(p->params, paramId, &idx);
    const bool is_nan = value != value;
    CPLUG_LOG_ASSERT(known);
    if (!known || is_nan)
        return;

    cparams_host_set(p->params, idx, param_clamp(idx, value));
}
// VST3 only
double cplug_denormaliseParameterValue(void* p, uint32_t paramId, double value)
{
    if (paramId == PARAM_SYNC_RATE_LFO_1 || paramId == PARAM_SYNC_RATE_LFO_2)
        value *= LFO_RATE_COUNT - 1;

    return value;
}
double cplug_normaliseParameterValue(void* p, uint32_t paramId, double value)
{
    if (paramId == PARAM_SYNC_RATE_LFO_1 || paramId == PARAM_SYNC_RATE_LFO_2)
        value /= LFO_RATE_COUNT - 1;

    return value;
}

double cplug_parameterStringToValue(void* p, uint32_t paramId, const char* str)
{
    double val = 0;
    if (param_id_is_valid(paramId))
        param_string_to_value(paramId, str, &val);
    return val;
}

void cplug_parameterValueToString(void* ptr, uint32_t paramId, char* buf, size_t bufsize, double value)
{
    if (param_id_is_valid(paramId))
        param_value_to_string(paramId, buf, bufsize, value);
}