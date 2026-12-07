#define XHL_ALLOC_IMPL
#define XHL_FILES_IMPL
#define XHL_MATHS_IMPL
#define XHL_THREAD_IMPL
#define XHL_TIME_IMPL
#define XHL_SYSTEM_IMPL

#ifndef NDEBUG
#define SOKOL_ASSERT(cond) (cond) ? (void)0 : __builtin_debugtrap()
#endif

#include "common.h"

#include <stdarg.h>
#include <stdio.h>
#include <xhl/alloc.h>
#include <xhl/debug.h>
#include <xhl/files.h>
#include <xhl/maths.h>
#include <xhl/string.h>
#include <xhl/system.h>
#include <xhl/thread.h>
#include <xhl/time.h>

#ifdef CPLUG_BUILD_STANDALONE
#define XHL_FFT_IMPL
#include <xhl/fft.h>
#endif

CFRunLoopTimerRef g_timer;
int               g_platform_init_counter = 0;

extern void dequeue_global_events();
void        g_timer_cb(CFRunLoopTimerRef timer, void* info) { dequeue_global_events(); }

#include <Appkit/AppKit.h>

void library_load_platform()
{
    g_platform_init_counter++;

    if (g_timer == NULL)
    {
        g_timer = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() + 0.2, 0.2, 0, 0, g_timer_cb, NULL);
        xassert(g_timer != NULL);
        if (g_timer)
            CFRunLoopAddTimer(CFRunLoopGetCurrent(), g_timer, kCFRunLoopCommonModes);
    }
}
void library_unload_platform()
{
    dequeue_global_events();

    g_platform_init_counter--;
    if (g_platform_init_counter == 0)
    {
        if (g_timer)
        {
            CFRunLoopTimerInvalidate(g_timer);
            CFRelease(g_timer);
        }
        g_timer = NULL;
    }
}
