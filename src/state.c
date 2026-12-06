#include "gui.h"
#include "plugin.h"
#include <stdio.h>
#include <string.h>
#include <xhl/maths.h>
#include <xhl/vector.h>

typedef struct StateHeader
{
    plugin_version version;
    uint32_t       size;
} StateHeader;

typedef struct PluginStatev0_0_1
{
    double params[3];
} PluginStatev0_0_1;

typedef struct PluginStatev0_0_3
{
    double params[4];
} PluginStatev0_0_3;

typedef struct PluginStatev0_0_4
{
    double params[5];
} PluginStatev0_0_4;

XALIGN(8) typedef struct LFOPointArrayHeaderv0_2_4
{
    int array_length; // num lfo points
    int blob_offset;  // xvec3f* array = PluginStatev0_2_4.blob + blob_offset;
} LFOPointArrayHeaderv0_2_4;

typedef struct LFOv0_2_4
{
    int grid_x[8];
    int grid_y[8];

    LFOPointArrayHeaderv0_2_4 patterns[8];
} LFOv0_2_4;

typedef struct PluginStatev0_2_4
{
    double params[16];

    xvec2f    lfo_mod_amounts[6];
    LFOv0_2_4 lfos[2];

    size_t        blob_length;
    unsigned char blob[];
} PluginStatev0_2_4;

typedef struct PluginStatev0_3_0
{
    double params[14];

    char _padding_1[16]; // unused

    xvec2f lfo_mod_amounts[5];

    bool    autogain_on;         // default on
    bool    midi_keytracking_on; // default off
    uint8_t lfo_loop_type[2];    // LFOLoopType
    uint8_t selected_lfo_idx;
    char    _padding_2[3]; // unused

    LFOv0_2_4 lfos[2];

    size_t        blob_length;
    unsigned char blob[];
} PluginState;
_Static_assert(PARAM_COUNT == 14, "Num params changed, update state");
_Static_assert(NUM_AUTOMATABLE_PARAMS == 5, "Num autotable params changed, update state");
_Static_assert(NUM_LFO_PATTERNS == 8, "Max LFO patterns changed, update state");

// Between v0.2.5 and v0.3, the parameters PARAM_RETRIG_LFO_1 & PARAM_RETRIG_LFO_2 were deprecated. Note the parameter
// count reduced from 16 to 14. This makes loading & saving state as a binary blob tricky.
_Static_assert(offsetof(struct PluginStatev0_3_0, lfo_mod_amounts) == offsetof(PluginStatev0_2_4, lfo_mod_amounts), "");
_Static_assert(offsetof(struct PluginStatev0_3_0, lfos) == offsetof(PluginStatev0_2_4, lfos), "");
_Static_assert(offsetof(struct PluginStatev0_3_0, blob) == offsetof(PluginStatev0_2_4, blob), "");

plugin_version parse_plugin_version(const char* version_string)
{
    plugin_version version = {0};
    int            major, minor, patch;
    if (3 == sscanf(version_string, "%d.%d.%d", &major, &minor, &patch))
    {
        version.major = major;
        version.minor = minor;
        version.patch = patch;
    }
    return version;
}

plugin_version get_plugin_version() { return parse_plugin_version(CPLUG_PLUGIN_VERSION); }

// [main thread]
void cplug_saveState(void* _p, const void* stateCtx, cplug_writeProc writeProc)
{
    // println("%s %s %p %p %p", __FUNCTION__, _p, stateCtx, writeProc);
    Plugin* p = _p;

    size_t requried_blob_size = 0;
    for (int lfo_idx = 0; lfo_idx < ARRLEN(p->lfos); lfo_idx++)
    {
        LFO* lfo = p->lfos + lfo_idx;

        for (int pattern_idx = 0; pattern_idx < ARRLEN(lfo->patterns); pattern_idx++)
        {
            size_t npoints       = lfo->patterns[pattern_idx].main.count;
            size_t arrsize_bytes = npoints * sizeof(lfo->patterns[pattern_idx].main.points[0]);
            // Round up to 16 bytes alignment
            arrsize_bytes = (arrsize_bytes + 0xf) & ~0xf;
            xassert((arrsize_bytes & 0xf) == 0);

            requried_blob_size += arrsize_bytes;
        }
    }

    size_t       state_size = sizeof(PluginState) + requried_blob_size;
    PluginState* state      = xcalloc(1, state_size);

    _Static_assert(ARRLEN(state->params) == PARAM_COUNT, "");
    for (int i = 0; i < PARAM_COUNT; i++)
        state->params[i] = cparams_get(p->params, i);

    _Static_assert(sizeof(state->lfo_mod_amounts) == sizeof(p->lfo_mod_amounts), "");
    _Static_assert(ARRLEN(state->lfo_mod_amounts) == ARRLEN(p->lfo_mod_amounts), "");
    memcpy(state->lfo_mod_amounts, p->lfo_mod_amounts, sizeof(p->lfo_mod_amounts));

    state->autogain_on         = p->autogain_on;
    state->midi_keytracking_on = p->midi_keytracking_on;
    state->lfo_loop_type[0]    = p->lfo_loop_type[0];
    state->lfo_loop_type[1]    = p->lfo_loop_type[1];
    state->selected_lfo_idx    = p->selected_lfo_idx;

    size_t blob_write_pos = 0;
    for (int i = 0; i < ARRLEN(state->lfos); i++)
    {
        _Static_assert(ARRLEN(state->lfos[0].grid_x) == ARRLEN(state->lfos[0].grid_y), "");
        _Static_assert(ARRLEN(state->lfos[0].grid_x) == ARRLEN(state->lfos[0].patterns), "");
        _Static_assert(ARRLEN(state->lfos[0].grid_x) == ARRLEN(p->lfos[0].grid_x), "");
        _Static_assert(ARRLEN(state->lfos[0].grid_x) == ARRLEN(p->lfos[0].grid_y), "");
        _Static_assert(ARRLEN(state->lfos[0].grid_x) == ARRLEN(p->lfos[0].patterns), "");
        _Static_assert(sizeof(state->lfos[0].grid_x) == sizeof(p->lfos[0].grid_x), "");
        _Static_assert(sizeof(state->lfos[0].grid_x) == sizeof(p->lfos[0].grid_y), "");

        memcpy(state->lfos[i].grid_x, p->lfos[i].grid_x, sizeof(p->lfos[i].grid_x));
        memcpy(state->lfos[i].grid_y, p->lfos[i].grid_y, sizeof(p->lfos[i].grid_y));

        for (int k = 0; k < ARRLEN(state->lfos[i].patterns); k++)
        {
            const LFOPoints* lp                   = &p->lfos[i].patterns[k].main;
            size_t           npoints              = lp->count;
            size_t           arrsize_bytes        = npoints * sizeof(lp->points[0]);
            size_t arrsize_bytes_padded = (arrsize_bytes + 0xf) & ~0xf;

            bool will_not_overflow =
                (offsetof(PluginState, blob) + blob_write_pos + arrsize_bytes_padded) <= state_size;
            xassert(will_not_overflow);
            if (will_not_overflow)
            {
                state->lfos[i].patterns[k].array_length = npoints;
                state->lfos[i].patterns[k].blob_offset  = blob_write_pos;
                void* write_pos                         = state->blob + blob_write_pos;
                memcpy(write_pos, lp->points, arrsize_bytes);

                blob_write_pos += arrsize_bytes_padded;
            }
        }
    }
    xassert(blob_write_pos == requried_blob_size);

    state->blob_length = blob_write_pos;

    StateHeader header;
    header.version = get_plugin_version();
    header.size    = state_size;
    writeProc(stateCtx, &header, sizeof(header));
    writeProc(stateCtx, state, state_size);

    xfree(state);
}

// [Inside cparams_load_begin/end]
void state_update_params(Plugin* p, double* state_params, size_t num_params)
{
    for (int i = 0; i < PARAM_COUNT; i++)
    {
        double v;

        if (i < num_params)
            v = state_params[i];
        else
            v = cplug_getDefaultParameterValue(p, i);

        double  vmin     = 0;
        double  vmax     = 1;
        ParamID param_id = cplug_getParameterID(p, i);
        cplug_getParameterRange(p, param_id, &vmin, &vmax);
        xassert(vmax > vmin);
        cparams_load_set(p->params, i, xm_clampd(v, vmin, vmax));
    }
    // cparams_load_end() raises a flag. The next main_param_events() asks the host to rescan
}

// [main thread]
void cplug_loadState(void* _p, const void* stateCtx, cplug_readProc readProc)
{
    // println("%s %s %p %p %p", __FUNCTION__, _p, stateCtx, readProc);
    Plugin* p = _p;

    StateHeader header = {0};
    int64_t     ret    = readProc(stateCtx, &header, sizeof(header));

    // Before v0.2.5, the "output gain" param existed but wasn't used.
    // Since v0.2.5 the default value was changed, so old saved projects will likely load with the old
    // and undesirable default value. Here we set the output gain to 100%, or 0dB so the user continues
    // to get the same gain
    // Until the last load ends, the audio thread keeps playing the previous values
    cparams_load_begin(p->params);
    cparams_load_set(p->params, PARAM_OUTPUT_GAIN, 1);

    if (ret != 0 && ret != sizeof(header))
    {
        log_error("Error: Unexpected state version. Ret %lld", ret);
    }
    else
    {
        static const plugin_version v0_0_3 = {.patch = 3};
        static const plugin_version v0_2_4 = {.minor = 2, .patch = 4};
        static const plugin_version v0_3_0 = {.minor = 3};
        if (header.version.u32 < v0_0_3.u32)
        {
            PluginStatev0_0_1 state;
            readProc(stateCtx, &state, sizeof(state));

            state_update_params(p, state.params, ARRLEN(state.params));
        }
        else if (header.version.u32 == v0_0_3.u32)
        {
            PluginStatev0_0_3 state;
            xassert(header.size == sizeof(state));
            readProc(stateCtx, &state, sizeof(state));
            state_update_params(p, state.params, ARRLEN(state.params));
        }

        // Note: between v0.0.3 and v0.2.4 we didn't support saving state
        if (header.version.u32 < v0_2_4.u32)
        {
            // Reset all of the new state between v0.0.3 and v0.2.4
            memset(p->lfo_mod_amounts, 0, sizeof(p->lfo_mod_amounts));

            float  x1  = 0;
            float  x2  = x1 + 0.5;
            xvec3f pt1 = {x1, 0, 0.5};
            xvec3f pt2 = {x2, 1, 0.5};

            for (int i = 0; i < ARRLEN(p->lfos); i++)
            {
                for (int k = 0; k < ARRLEN(p->lfos[0].grid_x); k++)
                    p->lfos[i].grid_x[k] = 4;
                for (int k = 0; k < ARRLEN(p->lfos[0].grid_y); k++)
                    p->lfos[i].grid_y[k] = 4;

                for (int k = 0; k < ARRLEN(p->lfos[0].patterns); k++)
                {
                    LFOPattern* pat   = &p->lfos[i].patterns[k];
                    pat->main.count     = 2;
                    pat->main.points[0] = pt1;
                    pat->main.points[1] = pt2;
                    lfo_pattern_publish(pat);
                }
            }
        }
        else // if (header.version.u32 >= v0_2_4.u32)
        {
            PluginState* state = xmalloc(header.size);

            int64_t bytes_read = readProc(stateCtx, state, header.size);

            if (bytes_read != header.size)
            {
                // TODO: log error
            }
            else
            {
                if (header.version.u32 <= v0_2_4.u32)
                {
                    // Before v0.2.5, the "output gain" param existed but wasn't used.
                    // Since v0.2.5 the default value was changed, so old saved projects will likely load with the old
                    // and undesirable default value. Here we set the output gain to 100%, or 0dB so the user continues
                    // to get the same gain
                    state->params[5] = 1; // PARAM_OUTPUT_GAIN
                }
                if (header.version.u32 < v0_3_0.u32)
                {
                    // Between v0.2.5 and 0.3.0, params #14 & #15 were deprecated, and param #5 (output gain) is no
                    // longer automatable. This leaves the regions of memory in the previous saved states redundant, and
                    // I've chosen to reuse it to store the new state we introduced.
                    // It is initialised with defaults here
                    state->autogain_on         = true;
                    state->midi_keytracking_on = false;
                    state->lfo_loop_type[0]    = LFO_RETRIG;
                    state->lfo_loop_type[1]    = LFO_RETRIG;
                    state->selected_lfo_idx    = 0;
                    memset(state->_padding_1, 0, sizeof(state->_padding_1));
                    memset(state->_padding_2, 0, sizeof(state->_padding_2));
                }
                state_update_params(p, state->params, ARRLEN(state->params));

                _Static_assert(sizeof(state->lfo_mod_amounts) == sizeof(p->lfo_mod_amounts), "");
                _Static_assert(ARRLEN(state->lfo_mod_amounts) == ARRLEN(p->lfo_mod_amounts), "");
                memcpy(p->lfo_mod_amounts, state->lfo_mod_amounts, sizeof(p->lfo_mod_amounts));

                p->autogain_on         = state->autogain_on;
                p->midi_keytracking_on = state->midi_keytracking_on;
                p->lfo_loop_type[0]    = state->lfo_loop_type[0];
                p->lfo_loop_type[1]    = state->lfo_loop_type[1];
                p->selected_lfo_idx    = state->selected_lfo_idx;

                for (int lfo_idx = 0; lfo_idx < ARRLEN(state->lfos); lfo_idx++)
                {
                    LFO* lfo = p->lfos + lfo_idx;

                    _Static_assert(sizeof(lfo->grid_x) == sizeof(state->lfos[lfo_idx].grid_x), "");
                    _Static_assert(sizeof(lfo->grid_y) == sizeof(state->lfos[lfo_idx].grid_y), "");
                    memcpy(lfo->grid_x, state->lfos[lfo_idx].grid_x, sizeof(lfo->grid_x));
                    memcpy(lfo->grid_y, state->lfos[lfo_idx].grid_y, sizeof(lfo->grid_y));

                    for (int pattern_idx = 0; pattern_idx < ARRLEN(state->lfos[lfo_idx].patterns); pattern_idx++)
                    {
                        LFOPointArrayHeaderv0_2_4* arrheader = &state->lfos[lfo_idx].patterns[pattern_idx];

                        size_t  src_npoints = arrheader->array_length;
                        xvec3f* src_points  = (xvec3f*)(state->blob + arrheader->blob_offset);
                        if (src_npoints > IMP_MAX_POINTS)
                        {
                            log_error("[WARNING] LFO pattern has %zu points. Keeping the first %d", src_npoints, IMP_MAX_POINTS);
                            src_npoints = IMP_MAX_POINTS;
                        }

                        size_t num_bytes = sizeof(*src_points) * src_npoints;
                        xassert(arrheader->blob_offset + num_bytes <= state->blob_length);

                        LFOPattern* pat = &lfo->patterns[pattern_idx];
                        pat->main.count = src_npoints;
                        memcpy(pat->main.points, src_points, num_bytes);
                        // Audio is still running during cplug_loadState(). It picks this up on its next read
                        lfo_pattern_publish(pat);
                    }
                }
            }

            xfree(state);
        }
    }

    cparams_load_end(p->params);

    if (p->gui)
    {
        GUI* gui = p->gui;

        gui->imp.main_points_valid = false;
    }
}
