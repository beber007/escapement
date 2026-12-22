/* Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
** LICENSE at the root of this repository.
*/
/* File watchdog.h: The host tests' watchdog, which ends a test that loops for ever.
** It counts the processor's time the test's own code has used, the system's calls left
** out, not the time gone by: a loop uses it up on any machine, where a test that
** returns could be kept waiting past 10 s by the load alone (#235). A child process has
** none until it sets its own, and its parent, waiting for it, uses up none. */

#ifndef WATCHDOG_H
#define WATCHDOG_H

#include <signal.h>
#include <stddef.h>
#include <sys/time.h>

static inline void Watchdog(void (*handler)(int), int seconds)
{
  struct itimerval time = {{0, 0}, {seconds, 0}};
  signal(SIGVTALRM, handler);
  setitimer(ITIMER_VIRTUAL, &time, NULL);
}

#endif /* WATCHDOG_H */
