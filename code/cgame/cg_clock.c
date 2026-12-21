/*
===========================================================================
Copyright (C) 2026 OpenQL contributors

This file is part of OpenQL source code.

OpenQL source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

OpenQL source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with OpenQL source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
/*
 * cg_clock.c -- a monotonic microsecond clock for the cgame profilers.
 *
 * Kept in its own file so windows.h stays out of the rest of cgame.
 * clock_gettime(CLOCK_MONOTONIC) is POSIX only: MSVC has neither, so
 * Windows reads the performance counter instead.
 */

#include "cg_local.h"

#if defined(Q3_VM)
/* no native clock in the VM: millisecond resolution is all there is */
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <time.h>
#endif

double CG_Microseconds(void) {
#if defined(Q3_VM)
    return trap_Milliseconds() * 1000.0;
#elif defined(_WIN32)
    static LARGE_INTEGER freq;
    LARGE_INTEGER now;

    if (!freq.QuadPart) {
        QueryPerformanceFrequency(&freq);
    }
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart * 1e6 / (double)freq.QuadPart;
#else
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e6 + ts.tv_nsec * 1e-3;
#endif
}
