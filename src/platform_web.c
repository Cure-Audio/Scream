#define XHL_ALLOC_IMPL
#define XHL_FILES_IMPL
#define XHL_MATHS_IMPL
#define XHL_THREAD_IMPL
#define XHL_TIME_IMPL

#include "common.h"

#include <emscripten/emscripten.h>
#include <stdio.h>
#include <xhl/alloc.h>
#include <xhl/debug.h>
#include <xhl/files.h>
#include <xhl/maths.h>
#include <xhl/string.h>
#include <xhl/thread.h>
#include <xhl/time.h>

#ifdef CPLUG_BUILD_STANDALONE
#define XHL_FFT_IMPL
#include <xhl/fft.h>
#endif

static long  g_interval              = 0;
volatile int g_platform_init_counter = 0;

extern void dequeue_global_events();
static void interval_cb(void* userdata) { dequeue_global_events(); }

void library_load_platform()
{
    int refcount = xatomic_fetch_add_i32(&g_platform_init_counter, 1);
    if (refcount == 0)
        g_interval = emscripten_set_interval(interval_cb, 200, NULL);
}

void library_unload_platform()
{
    dequeue_global_events();

    int refcount = xatomic_fetch_add_i32(&g_platform_init_counter, -1);
    if (refcount == 1)
    {
        if (g_interval != 0)
            emscripten_clear_interval(g_interval);
        g_interval = 0;
    }
}
