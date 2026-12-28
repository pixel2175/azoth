/* See licenses/LICENSE for copyright and license details. */
#include <getopt.h>

#include "core/azoth.h"
#include "version.h"

static const char help[] =
	"azoth " VERSION ", a scrolling Wayland compositor\n"
	"\n"
	"Usage: azoth [options]\n"
	"\n"
	"Options:\n"
	"  -c, --config FILE  use FILE as the config\n"
	"  -C, --check        check the config for problems and exit\n"
	"  -d, --debug        show debug messages\n"
	"  -v, --version      print the version and exit\n"
	"  -h, --help         show this help and exit\n"
	"\n"
	"Config, the first one found:\n"
	"  $XDG_CONFIG_HOME/azoth/config.kdl (~/.config/azoth/config.kdl)\n"
	"  " SYSCONFDIR "/azoth/config.kdl\n"
	"Programs to start are listed in its startup section.\n"
	"\n"
	"Examples:\n"
	"  azoth                    start the compositor\n"
	"  azoth -C                 check your config\n"
	"  azoth -C -c ./test.kdl   check another file\n";

int
main(int argc, char *argv[])
{
	int c, debug = 0, check = 0;
	static const struct option longopts[] = {
		{"config", required_argument, NULL, 'c'},
		{"check", no_argument, NULL, 'C'},
		{"debug", no_argument, NULL, 'd'},
		{"version", no_argument, NULL, 'v'},
		{"help", no_argument, NULL, 'h'},
		{0},
	};

	while ((c = getopt_long(argc, argv, "c:Cdvh", longopts, NULL)) != -1) {
		if (c == 'c')
			setconfig(optarg);
		else if (c == 'C')
			check = 1;
		else if (c == 'd')
			debug = 1;
		else if (c == 'v')
			return puts("azoth " VERSION) < 0;
		else if (c == 'h')
			return fputs(help, stdout) < 0;
		else
			goto usage;
	}
	if (optind < argc)
		goto usage;

	if (check) {
		log_init(debug);
		signal(SIGCHLD, SIG_DFL);
		return checkconfig() ? EXIT_SUCCESS : EXIT_FAILURE;
	}

	/* Wayland requires XDG_RUNTIME_DIR for creating its communications socket */
	if (!getenv("XDG_RUNTIME_DIR"))
		die("XDG_RUNTIME_DIR must be set");
	log_init(debug);
	logmsg(LogInfo, "azoth", "starting version %s", VERSION);
	/* an inherited SIG_IGN would lose the exit status of the config check */
	signal(SIGCHLD, SIG_DFL);
	loadconfig();
	setup();
	run();
	cleanup();
	logmsg(LogInfo, "azoth", "exited");
	return EXIT_SUCCESS;

usage:
	die("Try '%s --help' for the options.", argv[0]);
}
