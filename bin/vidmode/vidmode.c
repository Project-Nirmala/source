/* SPDX-License-Identifier: BSD-2-Clause */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>

#define FBIOGET_VSCREENINFO 0x4600
#define FBIOPUT_VSCREENINFO 0x4601

int main(int argc, char **argv)
{
	uint32_t var[40];	/* struct fb_var_screeninfo: xres, yres first */
	unsigned w, h;
	char extra;
	int fd;

	if (argc > 2 || (argc == 2 && sscanf(argv[1], "%ux%u%c", &w, &h, &extra) != 2)) {
		fprintf(stderr, "usage: vidmode [WIDTHxHEIGHT]\n");
		return 2;
	}
	fd = open("/dev/fb0", O_RDWR);
	if (fd < 0 || ioctl(fd, FBIOGET_VSCREENINFO, var) < 0) {
		perror("/dev/fb0");
		return 1;
	}
	if (argc == 2) {
		var[0] = w;
		var[1] = h;
		if (ioctl(fd, FBIOPUT_VSCREENINFO, var) < 0) {
			perror("vidmode");
			return 1;
		}
		ioctl(fd, FBIOGET_VSCREENINFO, var);
		if (var[0] != w || var[1] != h) {
			fprintf(stderr, "vidmode: this display cannot change mode\n");
			return 1;
		}
	}
	printf("%ux%u\n", var[0], var[1]);
	return 0;
}
