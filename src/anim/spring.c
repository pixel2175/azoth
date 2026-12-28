/* See licenses/LICENSE for copyright and license details. */
#include "core/azoth.h"
#include "window/client.h"

static double
now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

/* one coordinate of a bezier from 0 to 1 with the control points a and b */
static double
bezier(double a, double b, double u)
{
	double v = 1 - u;

	return 3 * v * v * u * a + 3 * v * u * u * b + u * u * u;
}

static double
ease(const Anim *a, double x)
{
	double low = 0, high = 1, u;
	int i;

	switch (a->curve) {
	case EaseOutQuad: return 1 - pow(1 - x, 2);
	case EaseOutCubic: return 1 - pow(1 - x, 3);
	case EaseOutExpo: return 1 - pow(2, -10 * x);
	case Linear: return x;
	}
	/* find the point of the curve at time x */
	for (i = 0; i < 30; i++) {
		u = (low + high) / 2;
		if (bezier(a->bezier[0], a->bezier[2], u) < x)
			low = u;
		else
			high = u;
	}
	return bezier(a->bezier[1], a->bezier[3], (low + high) / 2);
}

/* Value and velocity of an animation begun at start. Returns 0 once over */
int
sample(int kind, double from, double to, double v0, double start,
		double *value, double *velocity)
{
	const Anim *a = &anims[kind];
	double t = (now() - start) / 1000.0 / slowdown;
	double w, r, beta, x0 = from - to, x, v, limit;

	*value = to;
	*velocity = 0;
	if (!animations || a->off)
		return 0;

	if (!a->spring) {
		if (t * 1000 >= a->duration)
			return 0;
		*value = from + (to - from) * ease(a, t * 1000 / a->duration);
		return 1;
	}

	w = sqrt(a->stiffness);
	r = a->damping;
	beta = r * w;
	if (fabs(r - 1) < 1e-4) {
		double b = v0 + w * x0, e = exp(-w * t);

		x = (x0 + b * t) * e;
		v = (b - w * (x0 + b * t)) * e;
	} else if (r < 1) {
		double wd = w * sqrt(1 - r * r), b = (v0 + beta * x0) / wd;
		double e = exp(-beta * t), cs = cos(wd * t), sn = sin(wd * t);

		x = e * (x0 * cs + b * sn);
		v = e * (cs * (b * wd - beta * x0) - sn * (x0 * wd + beta * b));
	} else {
		double wo = w * sqrt(r * r - 1), r1 = wo - beta, r2 = -wo - beta;
		double c1 = (v0 - r2 * x0) / (r1 - r2), c2 = x0 - c1;

		x = c1 * exp(r1 * t) + c2 * exp(r2 * t);
		v = c1 * r1 * exp(r1 * t) + c2 * r2 * exp(r2 * t);
	}
	/* epsilon is a share of the distance, as in niri */
	limit = a->epsilon * MAX(fabs(x0), 1);
	if (fabs(x) <= limit && fabs(v) <= limit * 100)
		return 0;
	*value = to + x;
	*velocity = v;
	return 1;
}

int
springactive(const Spring *s)
{
	double value, velocity;

	return s->active && sample(s->kind, s->from, s->to, s->velocity, s->start,
			&value, &velocity);
}

double
springvalue(const Spring *s)
{
	double value, velocity;

	if (!s->active)
		return s->to;
	sample(s->kind, s->from, s->to, s->velocity, s->start, &value, &velocity);
	return value;
}

void
springset(Spring *s, double value)
{
	s->from = s->to = value;
	s->active = 0;
}

/* Moves towards a new target, keeping the current velocity */
void
springto(Spring *s, double to, int kind, Monitor *m)
{
	double value = s->to, velocity = 0;

	if (!animations || anims[kind].off) {
		springset(s, to);
		return;
	}
	if (s->active)
		sample(s->kind, s->from, s->to, s->velocity, s->start, &value, &velocity);
	*s = (Spring){ .from = value, .to = to, .velocity = velocity, .start = now(),
		.kind = kind, .active = 1 };
	if (m)
		wlr_output_schedule_frame(m->wlr_output);
}

double
animnow(void)
{
	return now();
}

int
animresizing(Client *c)
{
	return springactive(&c->offw) || springactive(&c->offh);
}

