import os
import sys


source_root = sys.argv[1]
signal_source = os.path.join(source_root, "src", "platform", "posix", "init.c")

with open(signal_source, encoding="utf-8") as source_file:
    contents = source_file.read()

old_handler_signature = "platform_signal_handler(int signo, siginfo_t *info, void *_ctx)"
new_handler_signature = "platform_signal_handler(int signo)"

if old_handler_signature not in contents:
    raise RuntimeError("Muon signal handler signature changed")

contents = contents.replace(old_handler_signature, new_handler_signature, 1)

old_sigaction = """static void
platform_sigaction(int sig)
{
	struct sigaction act = {
		.sa_flags = SA_SIGINFO | SA_RESETHAND,
		.sa_sigaction = platform_signal_handler,
	};
	if (sigaction(sig, &act, 0) == -1) {
		LOG_W("failed to install signal handler: %s", strerror(errno));
	}
}
"""
new_sigaction = """static void
platform_sigaction(int sig)
{
	if (signal(sig, platform_signal_handler) == SIG_ERR) {
		LOG_W("failed to install signal handler: %s", strerror(errno));
	}
}
"""

if old_sigaction not in contents:
    raise RuntimeError("Muon POSIX sigaction block changed")

contents = contents.replace(old_sigaction, new_sigaction, 1)

with open(signal_source, "w", encoding="utf-8") as target_file:
    target_file.write(contents)

samu_source = os.path.join(source_root, "src", "external", "samurai", "env.c")

with open(samu_source, encoding="utf-8") as source_file:
    contents = source_file.read()

old_cycle_marker = "\tstatic void *const cycle = (void *)&cycle;"
new_cycle_marker = "\tstatic char cycle_marker;\n\tvoid *const cycle = &cycle_marker;"

if old_cycle_marker not in contents:
    raise RuntimeError("Muon Samurai cycle marker changed")

contents = contents.replace(old_cycle_marker, new_cycle_marker, 1)

with open(samu_source, "w", encoding="utf-8") as target_file:
    target_file.write(contents)
