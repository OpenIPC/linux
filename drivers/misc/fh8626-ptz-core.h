/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Fullhan FH8626 pan/tilt stepper motion core.
 *
 * Hardware-independent part of the fh8626-ptz driver: position accounting,
 * reference (homing) state, absolute/relative/continuous motion and the
 * per-tick step scheduler. Coil writes go through a callback, so the same
 * code runs from the driver's hrtimer and from host unit tests. Callers
 * serialize every function here with their own lock.
 *
 * Units: positions are whole four-phase cycles (one cycle = four full-step
 * phase transitions) over [0, range]; rates are phase transitions per
 * second ("pps"). Forward motion increases the position.
 */
#ifndef _FH8626_PTZ_CORE_H
#define _FH8626_PTZ_CORE_H

#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/types.h>

#define PTZ_CORE_AXES		2
#define PTZ_AXIS_H		0
#define PTZ_AXIS_V		1

/*
 * Scheduler ticks per transition at max_pps. Each axis steps on a tick, so
 * the interval of a slower axis is quantized to 1 / (4 * max_pps).
 */
#define PTZ_CORE_TICKS_PER_STEP	4

/* Reference state, as reported to userspace */
enum ptz_ref {
	PTZ_REF_UNKNOWN = 0,	/* never referenced since probe/limit change */
	PTZ_REF_HOMING = 1,	/* reference sequence running */
	PTZ_REF_TRUSTED = 2,	/* reference sequence completed */
	PTZ_REF_FAULT = 3,	/* reference sequence interrupted */
};

enum ptz_mode {
	PTZ_MODE_IDLE = 0,
	PTZ_MODE_LOCATE,	/* to a target position */
	PTZ_MODE_CONTINUOUS,	/* at a signed rate until a limit */
	PTZ_MODE_HOMING,	/* unbounded reference legs */
};

/* How the two axes share the motor supply */
enum ptz_axes_policy {
	PTZ_AXES_SIMULTANEOUS = 0,	/* both may step and hold together */
	PTZ_AXES_SEQUENTIAL,		/* V waits until H is idle */
	PTZ_AXES_INTERLEAVED,		/* both move; one energized at a time */
};

struct ptz_axis_cfg {
	int range;		/* travel in cycles */
	int soft_min;		/* floor for relative/continuous targets */
	bool invert_dir;	/* swap the electrical phase direction */
	bool home_to_upbound;	/* reference stop is at range, not 0 */
	int home_pre_cycles;	/* opposite-direction leg before homing */
};

struct ptz_axis {
	struct ptz_axis_cfg cfg;
	int position;		/* whole cycles */
	int step_offset;	/* partial cycle, -3..3 transitions */
	int target;		/* LOCATE target, whole cycles */
	int dir;		/* CONTINUOUS / HOMING direction, +1/-1 */
	enum ptz_mode mode;
	enum ptz_ref ref;
	u8 phase_idx;
	bool phase_valid;
	bool energized;
	u32 rate;		/* requested rate, pps */
	u32 acc;		/* step accumulator, in tick units */
	u32 moved;		/* transitions since the move started (ramp) */
	int home_stage;		/* 0 = pre-leg, 1 = reference leg */
	u32 home_left;		/* transitions left in the current leg */
};

struct ptz_core {
	struct ptz_axis axis[PTZ_CORE_AXES];
	enum ptz_axes_policy policy;
	bool require_homing;	/* motion commands need TRUSTED */
	u32 max_pps;
	u32 min_pps;
	u32 tick_hz;		/* scheduler tick rate */
	u32 position_rate;	/* rate of absolute/relative moves */
	u32 ramp_cycles;	/* 0 = no acceleration ramp */
	void (*set_coils)(void *ctx, int axis, u8 pattern);
	void *ctx;
};

/* Dual-phase excitation: two adjacent coils are on at a time */
static const u8 ptz_core_phase_table[4] = { 0x03, 0x06, 0x0c, 0x09 };

static inline void ptz_core_init(struct ptz_core *c, u32 max_pps, u32 min_pps)
{
	int i;

	for (i = 0; i < PTZ_CORE_AXES; i++) {
		struct ptz_axis *a = &c->axis[i];

		a->position = 0;
		a->step_offset = 0;
		a->target = 0;
		a->dir = 0;
		a->mode = PTZ_MODE_IDLE;
		a->ref = PTZ_REF_UNKNOWN;
		a->phase_idx = 0;
		a->phase_valid = false;
		a->energized = false;
		a->rate = 0;
		a->acc = 0;
		a->moved = 0;
		a->home_stage = 0;
		a->home_left = 0;
	}
	c->max_pps = max_pps;
	c->min_pps = min_pps;
	c->tick_hz = PTZ_CORE_TICKS_PER_STEP * max_pps;
	c->position_rate = max_pps;
}

static inline void ptz_core_coils(struct ptz_core *c, int ax, u8 pattern)
{
	c->set_coils(c->ctx, ax, pattern);
	c->axis[ax].energized = pattern != 0;
}

static inline bool ptz_core_active(const struct ptz_core *c, int ax)
{
	return c->axis[ax].mode != PTZ_MODE_IDLE;
}

static inline bool ptz_core_any_active(const struct ptz_core *c)
{
	return ptz_core_active(c, PTZ_AXIS_H) || ptz_core_active(c, PTZ_AXIS_V);
}

/* Bitmask of moving axes: bit 0 = H (pan), bit 1 = V (tilt) */
static inline u32 ptz_core_moving(const struct ptz_core *c)
{
	return (ptz_core_active(c, PTZ_AXIS_H) ? 1 : 0) |
	       (ptz_core_active(c, PTZ_AXIS_V) ? 2 : 0);
}

/*
 * Stop one axis: no further steps, coils off, position kept at the last
 * completed transition. Interrupting a reference sequence leaves FAULT.
 */
static inline void ptz_core_stop(struct ptz_core *c, int ax)
{
	struct ptz_axis *a = &c->axis[ax];

	if (a->mode == PTZ_MODE_HOMING)
		a->ref = PTZ_REF_FAULT;
	a->mode = PTZ_MODE_IDLE;
	a->rate = 0;
	a->acc = 0;
	a->moved = 0;
	ptz_core_coils(c, ax, 0);
}

static inline bool ptz_core_at_target(const struct ptz_axis *a)
{
	return a->position == a->target && !a->step_offset;
}

static inline int ptz_core_check_trusted(const struct ptz_core *c, int ax)
{
	if (!c->require_homing)
		return 0;
	return c->axis[ax].ref == PTZ_REF_TRUSTED ? 0 : -EBUSY;
}

static inline void ptz_core_start(struct ptz_axis *a, enum ptz_mode mode,
				  u32 rate)
{
	a->mode = mode;
	a->rate = rate;
	a->acc = 0;
	a->moved = 0;
}

/* Absolute move over the full mechanical range [0, range] */
static inline int ptz_core_absolute(struct ptz_core *c, int ax, int target)
{
	struct ptz_axis *a = &c->axis[ax];
	int ret = ptz_core_check_trusted(c, ax);

	if (ret)
		return ret;
	if (a->mode == PTZ_MODE_HOMING)
		return -EBUSY;
	a->target = clamp(target, 0, a->cfg.range);
	if (ptz_core_at_target(a)) {
		if (a->mode != PTZ_MODE_IDLE)
			ptz_core_stop(c, ax);
		return 0;
	}
	ptz_core_start(a, PTZ_MODE_LOCATE, c->position_rate);
	return 0;
}

/*
 * Relative move. The target is clamped to [floor, range] where floor is the
 * soft minimum, or the current position if that is already below it, so a
 * downward request never goes further down than the soft minimum and never
 * pulls the axis upward.
 */
static inline int ptz_core_relative(struct ptz_core *c, int ax, int delta)
{
	struct ptz_axis *a = &c->axis[ax];
	int ret = ptz_core_check_trusted(c, ax);
	long long t;
	int floor;

	if (ret)
		return ret;
	if (a->mode == PTZ_MODE_HOMING)
		return -EBUSY;
	floor = min(a->cfg.soft_min, a->position);
	if (floor < 0)
		floor = 0;
	t = (long long)a->position + delta;
	if (t > a->cfg.range)
		t = a->cfg.range;
	if (t < floor)
		t = floor;
	a->target = (int)t;
	if (ptz_core_at_target(a)) {
		if (a->mode != PTZ_MODE_IDLE)
			ptz_core_stop(c, ax);
		return 0;
	}
	ptz_core_start(a, PTZ_MODE_LOCATE, c->position_rate);
	return 0;
}

static inline u32 ptz_core_clamp_rate(const struct ptz_core *c, u32 pps)
{
	if (pps < c->min_pps)
		return c->min_pps;
	if (pps > c->max_pps)
		return c->max_pps;
	return pps;
}

/*
 * Continuous motion at a signed rate (pps); 0 stops the axis whatever it is
 * doing. Motion runs to range (positive) or to the soft minimum (negative).
 */
static inline int ptz_core_velocity(struct ptz_core *c, int ax, int pps)
{
	struct ptz_axis *a = &c->axis[ax];
	int ret;

	if (!pps) {
		ptz_core_stop(c, ax);
		return 0;
	}
	ret = ptz_core_check_trusted(c, ax);
	if (ret)
		return ret;
	if (a->mode == PTZ_MODE_HOMING)
		return -EBUSY;
	if (pps > 0 && a->position >= a->cfg.range && a->step_offset >= 0) {
		ptz_core_stop(c, ax);
		return 0;
	}
	if (pps < 0 && a->position <= a->cfg.soft_min && a->step_offset <= 0) {
		ptz_core_stop(c, ax);
		return 0;
	}
	a->dir = pps > 0 ? 1 : -1;
	ptz_core_start(a, PTZ_MODE_CONTINUOUS,
		       ptz_core_clamp_rate(c, pps > 0 ? pps : -pps));
	return 0;
}

/* Current signed continuous rate, 0 unless in continuous motion */
static inline int ptz_core_get_velocity(const struct ptz_core *c, int ax)
{
	const struct ptz_axis *a = &c->axis[ax];

	if (a->mode != PTZ_MODE_CONTINUOUS)
		return 0;
	return a->dir * (int)a->rate;
}

/*
 * Start the reference sequence: an optional pre-leg of home_pre_cycles away
 * from the reference stop, then range cycles toward it, unbounded by the
 * position estimate. At the end the position is assigned (range or 0) and
 * the axis is TRUSTED. Allowed in every state.
 */
static inline void ptz_core_home(struct ptz_core *c, int ax)
{
	struct ptz_axis *a = &c->axis[ax];
	int ref_dir = a->cfg.home_to_upbound ? 1 : -1;

	if (a->mode != PTZ_MODE_IDLE) {
		a->mode = PTZ_MODE_IDLE;	/* no FAULT: restarting */
		ptz_core_coils(c, ax, 0);
	}
	a->ref = PTZ_REF_HOMING;
	if (a->cfg.home_pre_cycles > 0) {
		a->home_stage = 0;
		a->dir = -ref_dir;
		a->home_left = (u32)a->cfg.home_pre_cycles * 4;
	} else {
		a->home_stage = 1;
		a->dir = ref_dir;
		a->home_left = (u32)a->cfg.range * 4;
	}
	ptz_core_start(a, PTZ_MODE_HOMING, c->max_pps);
}

/* New limits invalidate the reference: stop and mark UNKNOWN */
static inline void ptz_core_set_range(struct ptz_core *c, int ax, int range)
{
	struct ptz_axis *a = &c->axis[ax];

	ptz_core_stop(c, ax);
	a->cfg.range = range;
	if (a->cfg.soft_min > range)
		a->cfg.soft_min = range;
	a->ref = PTZ_REF_UNKNOWN;
}

/* Debug rebase to 0; a rebased estimate is not a reference */
static inline void ptz_core_calibrate(struct ptz_core *c, int ax)
{
	struct ptz_axis *a = &c->axis[ax];

	ptz_core_stop(c, ax);
	a->position = 0;
	a->step_offset = 0;
	a->target = 0;
	a->ref = PTZ_REF_UNKNOWN;
}

/* Suspend, poweroff, shutdown: stop and drop the reference */
static inline void ptz_core_invalidate(struct ptz_core *c, int ax)
{
	ptz_core_stop(c, ax);
	if (c->axis[ax].ref != PTZ_REF_FAULT)
		c->axis[ax].ref = PTZ_REF_UNKNOWN;
}

/* Effective rate including the optional linear acceleration ramp */
static inline u32 ptz_core_eff_rate(const struct ptz_core *c,
				    const struct ptz_axis *a)
{
	u32 ramp = c->ramp_cycles * 4, f, rate = a->rate;

	if (!ramp || a->mode == PTZ_MODE_HOMING || rate <= c->min_pps)
		return rate;
	f = a->moved + 1;
	if (a->mode == PTZ_MODE_LOCATE) {
		long long d = (long long)(a->target - a->position) * 4 -
			      a->step_offset;
		u32 dist = (u32)(d < 0 ? -d : d);

		if (dist < f)
			f = dist;
	}
	if (f >= ramp)
		return rate;
	/* rate <= 500 and ramp <= 256 transitions: fits in 32 bits */
	return c->min_pps + (rate - c->min_pps) * f / ramp;
}

/*
 * Execute one phase transition on an axis. Returns false once the axis has
 * become idle (target, limit or end of the reference sequence).
 */
static inline bool ptz_core_step(struct ptz_core *c, int ax)
{
	struct ptz_axis *a = &c->axis[ax];
	bool fwd, efwd;

	switch (a->mode) {
	case PTZ_MODE_LOCATE:
		if (ptz_core_at_target(a)) {
			ptz_core_stop(c, ax);
			return false;
		}
		fwd = a->position < a->target ||
		      (a->position == a->target && a->step_offset < 0);
		break;
	case PTZ_MODE_CONTINUOUS:
	case PTZ_MODE_HOMING:
		fwd = a->dir > 0;
		break;
	default:
		return false;
	}

	if (a->mode == PTZ_MODE_CONTINUOUS) {
		if (fwd && a->position >= a->cfg.range && a->step_offset >= 0) {
			ptz_core_stop(c, ax);
			return false;
		}
		if (!fwd && a->position <= a->cfg.soft_min &&
		    a->step_offset <= 0) {
			ptz_core_stop(c, ax);
			return false;
		}
	} else if (a->mode == PTZ_MODE_LOCATE) {
		if ((fwd && a->position >= a->cfg.range &&
		     a->step_offset >= 0) ||
		    (!fwd && a->position <= 0 && a->step_offset <= 0)) {
			ptz_core_stop(c, ax);
			return false;
		}
	}

	efwd = fwd != a->cfg.invert_dir;
	if (!a->phase_valid) {
		a->phase_idx = efwd ? 0 : 3;
		a->phase_valid = true;
	} else {
		a->phase_idx = (a->phase_idx + (efwd ? 1 : 3)) & 3;
	}
	ptz_core_coils(c, ax, ptz_core_phase_table[a->phase_idx]);

	a->moved++;
	a->step_offset += fwd ? 1 : -1;
	if (a->step_offset == 4) {
		a->step_offset = 0;
		a->position++;
	} else if (a->step_offset == -4) {
		a->step_offset = 0;
		a->position--;
	}

	if (a->mode == PTZ_MODE_HOMING) {
		if (--a->home_left == 0) {
			if (a->home_stage == 0) {
				a->home_stage = 1;
				a->dir = -a->dir;
				a->home_left = (u32)a->cfg.range * 4;
			} else {
				a->position = a->cfg.home_to_upbound ?
					      a->cfg.range : 0;
				a->step_offset = 0;
				a->target = a->position;
				/* completed, not a FAULT */
				a->mode = PTZ_MODE_IDLE;
				a->ref = PTZ_REF_TRUSTED;
				a->rate = 0;
				a->acc = 0;
				ptz_core_coils(c, ax, 0);
				return false;
			}
		}
		return true;
	}

	if (a->mode == PTZ_MODE_LOCATE && ptz_core_at_target(a)) {
		ptz_core_stop(c, ax);
		return false;
	}
	return true;
}

/*
 * One scheduler tick at tick_hz. Each moving axis accumulates its rate and
 * takes a transition when the accumulator passes tick_hz, so every axis runs
 * at a uniform rate of its own. Policy:
 *  SIMULTANEOUS: every due axis steps; idle-time coils stay energized.
 *  SEQUENTIAL:   V does not move while H is moving; V coils are off then.
 *  INTERLEAVED:  at most one axis steps per tick; while both move, the axis
 *                that is not stepping is de-energized, so only one motor is
 *                ever energized while both are in motion.
 * Returns true while any axis is still moving.
 */
static inline bool ptz_core_tick(struct ptz_core *c)
{
	bool due[PTZ_CORE_AXES] = { false, false };
	int i, pick = -1;

	for (i = 0; i < PTZ_CORE_AXES; i++) {
		struct ptz_axis *a = &c->axis[i];

		if (a->mode == PTZ_MODE_IDLE)
			continue;
		if (c->policy == PTZ_AXES_SEQUENTIAL && i == PTZ_AXIS_V &&
		    ptz_core_active(c, PTZ_AXIS_H)) {
			if (a->energized)
				ptz_core_coils(c, i, 0);
			continue;
		}
		a->acc += ptz_core_eff_rate(c, a);
		/* a deferred axis catches up by at most one transition */
		if (a->acc > 2 * c->tick_hz)
			a->acc = 2 * c->tick_hz;
		due[i] = a->acc >= c->tick_hz;
	}

	if (c->policy == PTZ_AXES_INTERLEAVED && due[0] && due[1]) {
		/* the axis furthest behind its schedule goes first */
		pick = c->axis[1].acc > c->axis[0].acc ? 1 : 0;
		due[1 - pick] = false;
	}

	for (i = 0; i < PTZ_CORE_AXES; i++) {
		if (!due[i])
			continue;
		if (c->policy == PTZ_AXES_INTERLEAVED) {
			int o = 1 - i;

			if (ptz_core_active(c, o) && c->axis[o].energized)
				ptz_core_coils(c, o, 0);
		}
		c->axis[i].acc -= c->tick_hz;
		ptz_core_step(c, i);
	}

	return ptz_core_any_active(c);
}

#endif /* _FH8626_PTZ_CORE_H */
