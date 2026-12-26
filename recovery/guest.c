// SPDX-License-Identifier: GPL-2.0-only
// QEMU-only recovery harness. Reads actual GPT identities via sysfs and
// exercises the unmodified ZIP executables against a disposable SCSI disk.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static void finish(int status)
{
	sync();
	puts(status ? "FAIL recovery simulation" : "PASS OrangeFox API 3 install and restore on virtual GPT");
	fflush(stdout);
	reboot(RB_AUTOBOOT);
	for (;;) pause();
}

#define TRY(cond) do { if (!(cond)) { perror(#cond); finish(1); } } while (0)

static int state(const char *arg)
{
	static const char *const values[][2] = {
		{"ro.product.device","spes"}, {"ro.boot.slot_suffix","_a"},
		{"ro.boot.verifiedbootstate","orange"}, {"ro.boot.flash.locked","0"},
		{"get-number-slots","2"}, {"get-current-slot","0"},
		{"get-active-boot-slot","0"}, {"get-snapshot-merge-status","none"},
		{"is-slot-marked-successful","1"},
	};
	for (unsigned i = 0; i < sizeof(values)/sizeof(values[0]); i++) {
		if (!strcmp(arg, values[i][0])) {
			puts(values[i][1]);
			return 0;
		}
	}
	return 1;
}

static void run(const char *path, const char *zip)
{
	int status;
	pid_t child = fork();
	TRY(child >= 0);
	if (!child) {
		execl(path, "update-binary", "3", "1", zip, (char *)NULL);
		_exit(127);
	}
	TRY(waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status));
}

int main(int argc, char **argv)
{
	const char *const names[] = {"boot_a","boot_b","vendor_boot_a","vendor_boot_b","dtbo_a","dtbo_b"};
	if (getpid() != 1)
		return argc >= 2 ? state(argv[1]) : 1;
	TRY(!mount("devtmpfs", "/dev", "devtmpfs", 0, NULL));
	int con = open("/dev/console", O_RDWR);
	TRY(con >= 0);
	for (int i = 0; i < 3; i++) TRY(dup2(con, i) == i);
	setbuf(stdout, NULL);
	TRY(!mount("sysfs", "/sysfs", "sysfs", 0, NULL));
	TRY(!symlink("/sysfs/dev", "/sys/dev"));
	TRY(!symlink("/init", "/system/bin/getprop"));
	TRY(!symlink("/init", "/system/bin/bootctl"));
	for (int i = 0; i < 200 && access("/dev/sda7", F_OK); i++) usleep(50000);
	TRY(!mount("/dev/sda7", "/data", "ext4", 0, NULL));
	TRY(!mkdir("/dev/block", 0755) || errno == EEXIST);
	TRY(!mkdir("/dev/block/by-name", 0755));
	for (int i = 0; i < 6; i++) {
		char dev[64], part[128];
		snprintf(dev, sizeof(dev), "/dev/sda%d", i + 1);
		snprintf(part, sizeof(part), "/dev/block/by-name/%s", names[i]);
		TRY(!symlink(dev, part));
	}
	/* All three unified hardware layouts share the same mock product name. */
	for (int i = 0; i < 3; i++) {
		char tree[24];
		snprintf(tree, sizeof(tree), "/board-%d", i);
		TRY(!symlink(tree, "/sys/firmware/fdt"));
		run("/CHECK", "/CHECK.zip");
		if (i < 2) TRY(!unlink("/sys/firmware/fdt"));
	}
	TRY(access("/data/spes-alpha3-boot_b", F_OK) < 0 && errno == ENOENT);
	run("/INSTALL", "/INSTALL.zip");
	struct stat saved;
	TRY(!stat("/data/spes-alpha3-boot_b/boot.img", &saved) && saved.st_size == 134217728);
	int zip = open("/INSTALL.zip", O_RDONLY);
	int dst = open("/dev/sda2", O_RDONLY);
	unsigned char hdr[4096], payload[65536], block[65536];
	TRY(zip >= 0 && dst >= 0 && read(dst, hdr, sizeof(hdr)) == sizeof(hdr));
	unsigned n;
	memcpy(&n, hdr + 8, 4);
	TRY(n > 1024 * 1024 && n < 32 * 1024 * 1024 && lseek(zip, 38, SEEK_SET) == 38);
	while (n) {
		ssize_t len = n > sizeof(block) ? sizeof(block) : n;
		TRY(read(zip, payload, len) == len && read(dst, block, len) == len);
		TRY(!memcmp(block, payload, len));
		n -= len;
	}
	close(zip);
	close(dst);
	puts("PASS released kernel bytes on boot_b");
	run("/RESTORE", "/RESTORE.zip");
	TRY(!umount("/data"));
	finish(0);
}
