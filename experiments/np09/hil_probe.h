#ifndef DG_NP09_HIL_PROBE_H
#define DG_NP09_HIL_PROBE_H

/* One-shot synthetic HIL candidate, compiled but NEVER invoked in the
 * default image. Running it on hardware requires separate approval,
 * an isolated lab board and explicit CONFIG_NP09_HIL_AUTORUN=y. */
int np09_hil_run(void);
#endif
