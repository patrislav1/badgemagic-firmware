#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <curses.h>

#include "shim.h"
#include "patterns.h"

/* Provided by render.c */
void emu_render(uint16_t *fb, uint32_t step);

/* Built by the emulator from patterns.c; render.c reads it to draw over the
 * test bitmap. */
bm_t *emu_bm = NULL;

/* ------------------------------------------------------------------ CLI */

struct emu_opts {
	int fps;             /* default 20 */
	int headless;        /* 1 = text frames, no curses */
	long frames;         /* headless: how many frames to step (-1 = all?) */
	const char *out;     /* headless: output file or NULL for stdout */
	enum emu_pattern pattern;
};

static void usage(FILE *f)
{
	fprintf(f,
		"usage: emu [options]\n"
		"  --fps N          frame rate (default 20)\n"
		"  --pattern P      gradient | checker | block (default gradient)\n"
		"  --headless       print frames as '#'/'.' text, no curses\n"
		"  --frames N       headless: number of frames to produce (default 1)\n"
		"  --out FILE       headless: write to FILE instead of stdout\n"
		"  -h, --help       this help\n"
		"\n"
		"curses keys: q quit | space pause | s step | r reset | -/+ fps | p pattern\n");
}

static int parse_args(int argc, char **argv, struct emu_opts *o)
{
	o->fps = 20;
	o->headless = 0;
	o->frames = 1;
	o->out = NULL;
	o->pattern = EMU_PAT_GRADIENT;

	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
			usage(stdout);
			exit(0);
		} else if (!strcmp(argv[i], "--headless")) {
			o->headless = 1;
		} else if (!strcmp(argv[i], "--fps") && i + 1 < argc) {
			o->fps = atoi(argv[++i]);
		} else if (!strcmp(argv[i], "--frames") && i + 1 < argc) {
			o->frames = atol(argv[++i]);
		} else if (!strcmp(argv[i], "--out") && i + 1 < argc) {
			o->out = argv[++i];
		} else if (!strcmp(argv[i], "--pattern") && i + 1 < argc) {
			const char *p = argv[++i];
			if (!strcmp(p, "gradient"))
				o->pattern = EMU_PAT_GRADIENT;
			else if (!strcmp(p, "checker"))
				o->pattern = EMU_PAT_CHECKER;
			else if (!strcmp(p, "block"))
				o->pattern = EMU_PAT_BLOCK;
			else {
				fprintf(stderr, "emu: unknown pattern '%s'\n", p);
				return -1;
			}
		} else {
			fprintf(stderr, "emu: unknown argument '%s'\n", argv[i]);
			return -1;
		}
	}
	if (o->fps < 1 || o->fps > 1000) {
		fprintf(stderr, "emu: --fps out of range (1..1000)\n");
		return -1;
	}
	if (o->headless && o->frames < 0) {
		fprintf(stderr, "emu: --frames must be >= 0\n");
		return -1;
	}
	return 0;
}

/* ------------------------------------------------------------- headless */

static void dump_frame(FILE *f, const uint16_t *fb)
{
	for (int y = 0; y < LED_ROWS; y++) {
		for (int x = 0; x < LED_COLS; x++)
			fputc((fb[x] >> y) & 1u ? '#' : '.', f);
		fputc('\n', f);
	}
}

static int run_headless(const struct emu_opts *o)
{
	FILE *f = stdout;
	if (o->out) {
		f = fopen(o->out, "w");
		if (!f) {
			fprintf(stderr, "emu: cannot open %s: %s\n", o->out,
				strerror(errno));
			return 1;
		}
	}

	uint16_t fb[LED_COLS];
	memset(fb, 0, sizeof(fb));

	for (long step = 0; step < o->frames; step++) {
		emu_render(fb, (uint32_t)step);
		dump_frame(f, fb);
	}

	if (o->out)
		fclose(f);
	return 0;
}

/* --------------------------------------------------------------- curses */

static volatile sig_atomic_t g_quit = 0;

static void on_signal(int sig)
{
	(void)sig;
	g_quit = 1;
}

struct timespec clock_now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t;
}

static struct timespec timespec_add(struct timespec a, long ns)
{
	long nsec = a.tv_nsec + ns;
	a.tv_sec += nsec / 1000000000L;
	a.tv_nsec = nsec % 1000000000L;
	return a;
}

static void sleep_until(struct timespec deadline)
{
	for (;;) {
		struct timespec now = clock_now();
		if (now.tv_sec > deadline.tv_sec ||
		    (now.tv_sec == deadline.tv_sec && now.tv_nsec >= deadline.tv_nsec))
			break;
		struct timespec rem = {
			.tv_sec = deadline.tv_sec - now.tv_sec,
			.tv_nsec = deadline.tv_nsec - now.tv_nsec,
		};
		if (rem.tv_nsec < 0) {
			rem.tv_sec--;
			rem.tv_nsec += 1000000000L;
		}
		nanosleep(&rem, NULL);
	}
}

/* curses colour pair ids: 0 is the terminal default, 1 and 2 are ours. */
#define CP_LED_ON  1
#define CP_LED_OFF 2

static int g_use_color = 0;

static void draw_grid(const uint16_t *fb)
{
	for (int y = 0; y < LED_ROWS; y++) {
		for (int x = 0; x < LED_COLS; x++) {
			int on = (fb[x] >> y) & 1u;
			/* Lit = COLOR_PAIR(CP_LED_ON) (black on white); unlit =
			 * COLOR_PAIR(CP_LED_OFF) (default background). Do NOT add
			 * A_REVERSE on top of the colour pair: it swaps fg/bg and
			 * makes a lit space white-on-black, invisible on a dark
			 * terminal. Without colour support, fall back to reverse
			 * video for lit cells. */
			int attr;
			if (g_use_color)
				attr = on ? COLOR_PAIR(CP_LED_ON)
				          : COLOR_PAIR(CP_LED_OFF);
			else
				attr = on ? A_REVERSE : 0;
			attron(attr);
			mvaddch(1 + y, 1 + x, ' ');
			attroff(attr);
		}
	}
}

static void draw_status(uint32_t step, int fps, int paused,
                        enum emu_pattern pat)
{
	char buf[160];
	snprintf(buf, sizeof(buf),
		 " step %-8u  %3d fps%s  pattern: %-8s  [q]uit [space]pause "
		 "[s]tep [r]eset [-/+]fps [p]attern ",
		 step, fps, paused ? " PAUSED" : "", emu_pattern_name(pat));
	move(1 + LED_ROWS + 1, 1);
	clrtoeol();
	addnstr(buf, LED_COLS + 8);
}

static int run_curses(const struct emu_opts *o)
{
	uint16_t fb[LED_COLS];
	memset(fb, 0, sizeof(fb));

	uint32_t step = 0;
	int fps = o->fps;
	int paused = 0;
	enum emu_pattern pat = o->pattern;

	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);

	initscr();
	cbreak();
	noecho();
	nonl();
	keypad(stdscr, TRUE);
	curs_set(0);
	timeout(0);
	if (has_colors()) {
		start_color();
		use_default_colors();
		init_pair(CP_LED_ON, COLOR_BLACK, COLOR_WHITE);
		/* Unlit cells use the terminal's default background so the
		 * grid looks right on dark and light themes alike. */
		init_pair(CP_LED_OFF, -1, -1);
		g_use_color = 1;
	}
	if (LINES < LED_ROWS + 4 || COLS < LED_COLS + 4) {
		endwin();
		fprintf(stderr, "emu: terminal %dx%d too small, need at least %dx%d\n",
			COLS, LINES, LED_COLS + 4, LED_ROWS + 4);
		return 1;
	}

	long period_ns = 1000000000L / fps;
	struct timespec next = clock_now();

	/* The loop draws whatever the current step is, then sleeps until the
	 * next absolute deadline. When paused we keep polling keys at ~20 ms
	 * so pause/step feel instant, without advancing step. */
	int ret = 0;
	for (;;) {
		emu_render(fb, step);
		draw_grid(fb);
		draw_status(step, fps, paused, pat);
		refresh();

		if (g_quit)
			break;

		int ch = getch();
		switch (ch) {
		case 'q':
		case 'Q':
			g_quit = 1;
			break;
		case ' ':
			paused = !paused;
			break;
		case 's':
			if (paused)
				step++;
			break;
		case 'r':
			step = 0;
			break;
		case '+':
		case '=':
			if (fps < 1000)
				fps++;
			break;
		case '-':
			if (fps > 1)
				fps--;
			break;
		case 'p': {
			if (emu_bm) {
				bm_free(emu_bm);
				emu_bm = NULL;
			}
			pat = (enum emu_pattern)((pat + 1) % EMU_PAT_COUNT);
			emu_bm = emu_pattern_new(pat, 88);
			break;
		}
		default:
			break;
		}
		if (g_quit)
			break;

		period_ns = 1000000000L / fps;
		if (paused) {
			/* Don't advance; poll keys ~50 times a second. */
			next = timespec_add(clock_now(), 20000000L);
			sleep_until(next);
			/* Re-anchor so resuming does not see a huge backlog. */
			next = clock_now();
		} else {
			/* Catch up by at most one frame if we fell behind, so a
			 * signal or a slow terminal cannot stall the loop. */
			struct timespec now = clock_now();
			if (now.tv_sec > next.tv_sec ||
			    (now.tv_sec == next.tv_sec && now.tv_nsec > next.tv_nsec))
				next = now;
			next = timespec_add(next, period_ns);
			sleep_until(next);
			step++;
		}
	}

	endwin();
	return ret;
}

/* ------------------------------------------------------------------ main */

int main(int argc, char **argv)
{
	struct emu_opts o;
	if (parse_args(argc, argv, &o) < 0) {
		usage(stderr);
		return 2;
	}

	emu_bm = emu_pattern_new(o.pattern, 88);
	if (!emu_bm) {
		fprintf(stderr, "emu: out of memory building test pattern\n");
		return 1;
	}

	int ret;
	if (o.headless)
		ret = run_headless(&o);
	else
		ret = run_curses(&o);

	bm_free(emu_bm);
	emu_bm = NULL;
	return ret;
}
