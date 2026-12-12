/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* LOOM_DIAG: the diagnostics for the tools on a computer, 1 in development builds (DEV, DEVTEST) and the simulator,
 * 0 in releases (build.sh --release X.Y: tools/gen_build.py). With them: the render's profiler (engine.c eng_prof*,
 * the trace, synth_prof; samples.c SB_PROF, tools/perf_read.py), the card build's counts (SB_CSTAT, SB_CDRY,
 * SB_CPARAM: tools/card_stat.py), SB_SOUND (tools/preset_prof.py) and GLO's Debug page. A release keeps what
 * "Report a problem" reads (fm1-base's crash history and log). */
#pragma once
#ifndef LOOM_DIAG
#if defined(PLAT_HOST) || !__has_include("loom_build.h")
#define LOOM_DIAG 1
#else
#include "loom_build.h"
#endif
#endif
/* the trace around the slowest block (engine.h trace_worst) and the detail (PD_*, perf_read.py --detail): 384 B of RAM
 * and the standard development build's last flash, so only when they are wanted */
#ifndef LOOM_TRACE
#define LOOM_TRACE 0
#endif
