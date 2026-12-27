/*
 *  What libavutil refers to and that this module or the player's solvers lack.
 *  Nothing here is on the way of the pictures: libavutil only gets there when an
 *  option is given as a text or when a file is opened, which this filter never
 *  does. Without these the module would not load, or would end on a call.
 *
 *  This file is part of the Bevara filters, LGPL-2.1-or-later.
 */
#ifdef __EMSCRIPTEN__

#include <errno.h>
#include <iconv.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

/* The transforms in double precision and in integers, 13 MB of objects that
 * no decoder here uses, are taken out of lib/libavutil.a: empty lists. */
const void *const ff_tx_codelet_list_double_c[1] = {0};
const void *const ff_tx_codelet_list_int32_c[1] = {0};

/* ---- numbers ---- */

double fabs(double x) { return __builtin_fabs(x); }
double sinh(double x) { return (exp(x) - exp(-x)) / 2; }
double cosh(double x) { return (exp(x) + exp(-x)) / 2; }
double tanh(double x)
{
	const double a = exp(2 * (x > 20 ? 20 : x < -20 ? -20 : x));
	return (a - 1) / (a + 1);
}
double hypot(double x, double y) { return __builtin_sqrt(x * x + y * y); }
double fmod(double x, double y)
{
	const double q = __builtin_trunc(x / y);
	return x - q * y;
}
float exp2f(float x) { return (float)pow(2, x); }
float ldexpf(float x, int e) { return (float)(x * pow(2, e)); }
long long llrint(double x) { return (long long)__builtin_rint(x); }

/* ---- texts and files ---- */

size_t strspn(const char *s, const char *set)
{
	size_t n = 0;
	while (s[n] && strchr(set, s[n]))
		n++;
	return n;
}

static unsigned long long number(const char *s, char **end, int base)
{
	const char *p = s, *first;
	unsigned long long v = 0;
	int neg = 0;
	while ((*p == ' ') || ((*p >= '\t') && (*p <= '\r')))
		p++;
	if ((*p == '-') || (*p == '+'))
		neg = (*p++ == '-');
	if (((base == 0) || (base == 16)) && (p[0] == '0') && ((p[1] | 32) == 'x'))
	{
		p += 2;
		base = 16;
	}
	else if (base == 0)
		base = (*p == '0') ? 8 : 10;
	for (first = p;; p++)
	{
		int d;
		if ((*p >= '0') && (*p <= '9'))
			d = *p - '0';
		else if (((*p | 32) >= 'a') && ((*p | 32) <= 'z'))
			d = (*p | 32) - 'a' + 10;
		else
			break;
		if (d >= base)
			break;
		v = v * (unsigned)base + (unsigned)d;
	}
	if (end)
		*end = (char *)((p == first) ? s : p);
	return neg ? 0 - v : v;
}
long long strtoll(const char *s, char **end, int base) { return (long long)number(s, end, base); }
unsigned long long strtoull(const char *s, char **end, int base) { return number(s, end, base); }
unsigned long strtoul(const char *s, char **end, int base) { return (unsigned long)number(s, end, base); }

int strerror_r(int err, char *buf, size_t size)
{
	(void)err;
	if (size)
		buf[0] = 0;
	return EINVAL;
}
FILE *fdopen(int fd, const char *mode)
{
	(void)fd;
	(void)mode;
	errno = ENOSYS;
	return NULL;
}
int setvbuf(FILE *f, char *buf, int mode, size_t size)
{
	(void)f;
	(void)buf;
	(void)mode;
	(void)size;
	return 0;
}
int isatty(int fd)
{
	(void)fd;
	return 0;
}
clock_t clock(void) { return 0; }
int gettimeofday(struct timeval *restrict tv, void *restrict tz)
{
	(void)tz;
	tv->tv_sec = time(NULL);
	tv->tv_usec = 0;
	return 0;
}
iconv_t iconv_open(const char *to, const char *from)
{
	(void)to;
	(void)from;
	errno = EINVAL;
	return (iconv_t)-1;
}
int iconv_close(iconv_t cd)
{
	(void)cd;
	return 0;
}

#endif
