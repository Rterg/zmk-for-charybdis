/*
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdbool.h>

/* Turns slow mode on or off. Takes effect with the next trackball movement. */
void pers_trackball_set_slow(bool slow);

/* Sends the current state, including slow mode, to the host. */
void pers_trackball_report(void);
