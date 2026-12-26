// SPDX-License-Identifier: GPL-2.0-only
// OrangeFox API 3. The mode and trusted payload digests are fixed at build time.
// The only writable block device is the verified *other* boot partition.
#define _GNU_SOURCE
#define OPENSSL_API_COMPAT 0x10100000L
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fs.h>
#include <linux/magic.h>
#include <openssl/sha.h>
#include <stdarg.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <sys/statvfs.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <unistd.h>
#include "spes-fdt.h"
#include "payload.h"

enum mode { CHECK, INSTALL, RESTORE };
static const enum mode mode = MODE;
static const char *const names[] = {"Check only", "Install inactive", "Restore inactive"};
#define MIB (1024u * 1024u)
#define PAGE 4096u
#define BOOT (128u * MIB)
#define VENDOR (96u * MIB)
#define OVERLAY (24u * MIB)
#define ALIGN_PAGE(n) (((uint64_t)(n) + PAGE - 1) & ~(uint64_t)(PAGE - 1))
typedef unsigned char byte;
typedef struct { byte v[32]; } Digest;
static int ui;
static char running, target;
static char backup_dir[96];
static int wrote;

/* Each tree is independently aligned for libfdt and checked against the
 * digest of the matching DTB from the kernel build. */
#define EMBED(name, file) \
	extern const byte name##_start[], name##_end[]; \
	__asm__(".pushsection .rodata\n.balign 8\n.global " #name "_start," #name "_end\n" \
		#name "_start:\n.incbin \"" file "\"\n" #name "_end:\n.popsection\n")

EMBED(max_dt, "sm6225-xiaomi-spes-max77729.dtb");
EMBED(sm_dt, "sm6225-xiaomi-spes-sm5602.dtb");
EMBED(nfc_dt, "sm6225-xiaomi-spesn.dtb");

static const struct {
	int variant;
	const char *name;
	const byte *start, *end;
	Digest digest;
} boards[] = {
	{SPES_MAX77729, "spes MAX77729", max_dt_start, max_dt_end, MAX_SHA},
	{SPES_SM5602, "spes SM5602", sm_dt_start, sm_dt_end, SM_SHA},
	{SPESN_SM5602, "spesn SM5602 NFC", nfc_dt_start, nfc_dt_end, NFC_SHA},
};

static void say(const char *fmt, ...)
{
	char msg[440];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(msg, sizeof(msg), fmt, ap);
	va_end(ap);
	dprintf(ui, "ui_print %s\nui_print\n", msg);
	fprintf(stderr, "%s\n", msg);
}

static _Noreturn void stop(const char *msg)
{
	say("STOP - %s", msg);
	if (!wrote)
		say("No boot partition was written.");
	exit(1);
}

static void *alloc(size_t n)
{
	void *buf = calloc(1, n);
	if (!buf) stop("Not enough recovery memory.");
	return buf;
}

static int transfer(int fd, void *data, size_t len, off_t pos, int writing)
{
	byte *p = data;
	while (len) {
		size_t step = len > MIB ? MIB : len;
		ssize_t n = writing ? pwrite(fd, p, step, pos) : pread(fd, p, step, pos);
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) return -1;
		pos += n;
		p += n;
		len -= n;
	}
	return 0;
}

static void load(int fd, void *buf, size_t n)
{
	if (transfer(fd, buf, n, 0, 0)) stop("Short read.");
}

static Digest hash(const void *buf, size_t n)
{
	SHA256_CTX c;
	Digest d;
	if (!SHA256_Init(&c) || !SHA256_Update(&c, buf, n) || !SHA256_Final(d.v, &c))
		stop("SHA-256 failed.");
	return d;
}

static int match(Digest a, Digest b) { return !memcmp(a.v, b.v, 32); }
static uint32_t le32(const byte *p)
{
	return p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24;
}

static uint32_t be32(const byte *p)
{
	return p[3] | (unsigned)p[2] << 8 | (unsigned)p[1] << 16 | (unsigned)p[0] << 24;
}

static int zeros(const byte *p, size_t n)
{
	while (n--) if (*p++) return 0;
	return 1;
}

static void read_line(const char *path, char *out, size_t size)
{
	FILE *f = fopen(path, "re");
	if (!f || !fgets(out, size, f)) stop("Required device or recovery state is missing.");
	fclose(f);
	out[strcspn(out, "\r\n")] = 0;
}

#ifdef FIXTURES
// Only linked into test executables. No device paths or runtime mode switches.
#define DATA "data"
#define LIVE "live.dtb"
static void query(const char *tool, const char *arg, const char *extra, char out[96])
{
	char path[180];
	snprintf(path, sizeof(path), "info/%s-%s%s", tool, arg, extra ? extra : "");
	read_line(path, out, 96);
}
#else
#define DATA "/data"
#define LIVE "/sys/firmware/fdt"
static void query(const char *tool, const char *arg, const char *extra, char out[96])
{
	char path[128];
	int pipefd[2], status;
	snprintf(path, sizeof(path), "/system/bin/%s", tool);
	if (access(path, X_OK)) snprintf(path, sizeof(path), "/sbin/%s", tool);
	if (access(path, X_OK)) stop("Recovery needs getprop and bootctl with Boot HAL 1.2.");
	if (pipe2(pipefd, O_CLOEXEC)) stop("Cannot read recovery state.");
	pid_t pid = fork();
	if (!pid) {
		if (dup2(pipefd[1], STDOUT_FILENO) < 0) _exit(127);
		execl(path, tool, arg, extra, (char *)NULL);
		_exit(127);
	}
	if (pid < 0) stop("Cannot query recovery state.");
	close(pipefd[1]);
	FILE *f = fdopen(pipefd[0], "r");
	if (!f || !fgets(out, 96, f)) stop("Unable to confirm slots or device in recovery.");
	int more = fgetc(f);
	fclose(f);
	if (more != EOF || waitpid(pid, &status, 0) != pid ||
	    !WIFEXITED(status) || WEXITSTATUS(status))
		stop("Recovery returned ambiguous state.");
	out[strcspn(out, "\r\n")] = 0;
}
#endif

static void slots(void)
{
	char s[96], digit[2] = {running == 'a' ? '0' : '1', 0};
	query("getprop", "ro.boot.slot_suffix", NULL, s);
	if (s[0] != '_' || s[1] != running || s[2]) stop("Slot suffix changed.");
	query("bootctl", "get-number-slots", NULL, s);
	if (strcmp(s, "2")) stop("Two slots are required.");
	query("bootctl", "get-current-slot", NULL, s);
	if (strcmp(s, digit)) stop("Running slot is ambiguous.");
	query("bootctl", "get-active-boot-slot", NULL, s);
	if (strcmp(s, digit)) stop("Next-boot slot differs. Check for a pending OTA.");
	query("bootctl", "get-snapshot-merge-status", NULL, s);
	if (strcasecmp(s, "none")) stop("Pending OTA or unknown snapshot status.");
	query("bootctl", "is-slot-marked-successful", digit, s);
	if (strcmp(s, "1")) stop("Running slot has not booted successfully.");
}

static int identify(void)
{
	char s[96], *end;
	query("getprop", "ro.product.device", NULL, s);
	int named_nfc = !strcmp(s, "spesn");
	if (!named_nfc && strcmp(s, "spes")) stop("Only Redmi Note 11 4G spes/spesn is supported.");
	query("getprop", "ro.boot.slot_suffix", NULL, s);
	if (strcmp(s, "_a") && strcmp(s, "_b")) stop("A/B slot suffix missing.");
	running = s[1];
	target = running == 'a' ? 'b' : 'a';
	say("Running slot %c. Only boot_%c is a candidate.", running, target);
	int f = open(LIVE, O_RDONLY | O_CLOEXEC);
	if (f < 0) stop("Live firmware DTB unavailable. Cannot verify board.");
	byte *src = alloc(2 * MIB), *out = alloc(SPES_FDT_MAX);
	load(f, src, 40);
	uint32_t n = be32(src + 4);
	if (n < 40 || n > 2 * MIB) stop("Invalid live DTB size.");
	load(f, src, n);
	close(f);
	if (fdt_check_header(src)) stop("Invalid live DTB header.");
	int len;
	const fdt32_t *board = fdt_getprop(src, 0, "qcom,board-id", &len);
	if (board && len >= 4) say("Firmware board ID 0x%x", fdt32_to_cpu(board[0]));
	int variant = spes_board(src);
	size_t i;
	for (i = 0; i < sizeof(boards) / sizeof(boards[0]); i++)
		if (boards[i].variant == variant)
			break;
	if (!variant || i == sizeof(boards) / sizeof(boards[0]))
		stop("Unknown or conflicting Redmi Note 11 board, gauge or NFC topology.");
	/* Unified ROMs can report spes on either device. Reject an explicit
	 * NFC product name on hardware that does not have the NFC controller. */
	if (named_nfc && variant != SPESN_SM5602)
		stop("Product name spesn conflicts with non-NFC hardware.");
	say("Board matched: %s (%#x)", boards[i].name, variant);
	const byte *tree = boards[i].start;
	if (!match(hash(tree, boards[i].end - tree), boards[i].digest))
		stop("Embedded board checksum mismatch.");
	if (spes_handoff(src, tree, out, SPES_FDT_MAX))
		stop("Board mismatch or unsupported RAM, reserved memory or initrd.");
	free(src);
	free(out);
	say("Live device tree handoff passed.");
	query("getprop", "ro.boot.verifiedbootstate", NULL, s);
	if (strcmp(s, "orange")) stop("An already unlocked device is required.");
	query("getprop", "ro.boot.flash.locked", NULL, s);
	if (strcmp(s, "0")) stop("Cannot confirm an unlocked bootloader.");
	slots();
#ifdef FIXTURES
	read_line("info/capacity", s, sizeof(s));
#else
	read_line("/sys/class/power_supply/battery/capacity", s, sizeof(s));
#endif
	long charge = strtol(s, &end, 10);
	if (*end || charge < 50 || charge > 100) stop("Need a valid battery reading of at least 50%.");
	snprintf(backup_dir, sizeof(backup_dir), DATA "/spes-alpha3-boot_%c", target);
	return variant;
}

static int partition(const char *base, char slot, uint64_t want, int writable)
{
	char part[64], path[128];
	struct stat st;
	if (writable && (mode == CHECK || strcmp(base, "boot") ||
	    slot != target || slot == running)) stop("Write target rejected.");
	snprintf(part, sizeof(part), "%s_%c", base, slot);
#ifdef FIXTURES
	snprintf(path, sizeof(path), "blocks/%s", part);
#else
	snprintf(path, sizeof(path), "/dev/block/by-name/%s", part);
	if (access(path, F_OK))
		snprintf(path, sizeof(path), "/dev/block/bootdevice/by-name/%s", part);
#endif
	int fd = open(path, (writable ? O_RDWR | O_EXCL : O_RDONLY) | O_CLOEXEC);
	if (fd < 0 || fstat(fd, &st)) stop("Missing or busy A/B partition.");
#ifdef FIXTURES
	if (!S_ISREG(st.st_mode) || (uint64_t)st.st_size != want || st.st_nlink != 1)
		stop("Invalid fixture.");
#else
	uint64_t bytes;
	if (!S_ISBLK(st.st_mode) || ioctl(fd, BLKGETSIZE64, &bytes) || bytes != want)
		stop("Partition type or size differs from the reference device.");
	snprintf(path, sizeof(path), "/sys/dev/block/%u:%u/uevent", major(st.st_rdev), minor(st.st_rdev));
	FILE *f = fopen(path, "re");
	char line[256], expected[96];
	int seen = 0;
	snprintf(expected, sizeof(expected), "PARTNAME=%s\n", part);
	if (!f) stop("Missing partition identity.");
	while (fgets(line, sizeof(line), f)) if (!strcmp(line, expected)) seen++;
	fclose(f);
	if (seen != 1) stop("Kernel partition name and by-name link disagree.");
#endif
	return fd;
}

/* The first entry is a stored, fixed-length Image.gz. Never extract arbitrary
 * ZIP paths, invoke a shell, or accept a caller-supplied block device. */
static byte *payload(const char *path)
{
	byte head[38];
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0) stop("Cannot open the recovery ZIP.");
	load(fd, head, sizeof(head));
	if (le32(head) != 0x04034b50 || le32(head + 6) ||
	    le32(head + 18) != IMAGE_SIZE || le32(head + 22) != IMAGE_SIZE ||
	    le32(head + 26) != 8 || memcmp(head + 30, "Image.gz", 8))
		stop("Unexpected ZIP format. Use the unmodified release.");
	byte *image = alloc(IMAGE_SIZE);
	if (transfer(fd, image, IMAGE_SIZE, sizeof(head), 0) ||
	    memcmp(image, "\x1f\x8b\x08", 3) ||
	    !match(hash(image, IMAGE_SIZE), (Digest)IMAGE_SHA))
		stop("Kernel payload SHA-256 mismatch.");
	close(fd);
	return image;
}

static int ramdisk_type(const byte *p)
{
	if (!memcmp(p, "\x1f\x8b\x08", 3)) return 1;
	if (!memcmp(p, "\x02\x21\x4c\x18", 4)) return 2;
	if (!memcmp(p, "\x04\x22\x4d\x18", 4)) return 3;
	if (!memcmp(p, "070701", 6)) return 4;
	return 0;
}

/* v3 sizes exclude 4096-byte alignment padding. No AVB editing, no v4
 * signature handling and no transplant of one slot's ramdisk into the other. */
static const byte *ramdisk(const byte *boot, int destination)
{
	uint32_t k = le32(boot + 8), r = le32(boot + 12);
	uint64_t start = PAGE + ALIGN_PAGE(k), used = start + ALIGN_PAGE(r);
	if (memcmp(boot, "ANDROID!", 8) || le32(boot + 20) != 1580 ||
	    le32(boot + 40) != 3 || !zeros(boot + 24, 16) ||
	    k < MIB || r < 8 || used > BOOT || !memchr(boot + 44, 0, 1536) ||
	    memcmp(boot + PAGE, "\x1f\x8b\x08", 3) || !ramdisk_type(boot + start))
		stop("Unsupported boot image. Need a v3 gzip kernel and intact ramdisk.");
	if (destination && !memcmp(boot + BOOT - 64, "AVBf", 4))
		stop("AVB footer on inactive boot. Kept intact. This installer cannot stage it.");
	if (destination && (!zeros(boot + 1580, PAGE - 1580) ||
	    !zeros(boot + PAGE + k, start - PAGE - k) ||
	    !zeros(boot + start + r, BOOT - start - r)))
		stop("Inactive image contains a signature, nonzero padding or extra data. Preserving it.");
	return boot + start;
}

static void vendor_check(const byte *v)
{
	uint32_t r = le32(v + 24), dt = le32(v + 2100);
	uint64_t pos = PAGE + ALIGN_PAGE(r);
	if (memcmp(v, "VNDRBOOT", 8) || le32(v + 8) != 3 ||
	    le32(v + 12) != PAGE || le32(v + 2096) != 2112 ||
	    le32(v + 16) != 0x8000 || le32(v + 20) != 0x01000000 ||
	    le32(v + 2076) != 0x100 || r < 8 || dt < 40 ||
	    pos + ALIGN_PAGE(dt) > VENDOR || !ramdisk_type(v + PAGE) ||
	    be32(v + pos) != 0xd00dfeed || be32(v + pos + 4) < 40 ||
	    be32(v + pos + 4) > dt)
		stop("Unsupported vendor_boot header, offsets, ramdisk or DTB.");
}

static void overlay_check(const byte *p)
{
	uint32_t total = be32(p + 4), entry = be32(p + 12);
	uint32_t count = be32(p + 16), start = be32(p + 20);
	if (be32(p) != 0xd7b7ab1e || total > OVERLAY || be32(p + 8) != 32 ||
	    entry != 32 || !count || count > 1024 || start < 32 ||
	    (uint64_t)start + count * entry > total)
		stop("Unsupported DTBO table.");
	for (uint32_t i = 0; i < count; i++) {
		const byte *e = p + start + i * entry;
		uint32_t n = be32(e), off = be32(e + 4);
		if (off < start + count * entry || n < 40 || (uint64_t)off + n > total ||
		    be32(p + off) != 0xd00dfeed || be32(p + off + 4) > n)
			stop("Malformed DTBO entry.");
	}
}

static Digest same_pair(const char *base, size_t n, void (*check)(const byte *))
{
	byte *buf = alloc(n);
	int fd = partition(base, running, n, 0);
	load(fd, buf, n);
	close(fd);
	check(buf);
	Digest d = hash(buf, n);
	fd = partition(base, target, n, 0);
	load(fd, buf, n);
	close(fd);
	if (!match(hash(buf, n), d)) stop("Slot vendor_boot or DTBO images differ. Keep both intact.");
	free(buf);
	return d;
}

static byte *repack(const byte *old, const byte *image, uint32_t os)
{
	const byte *ram = ramdisk(old, 1);
	uint32_t r = le32(old + 12);
	uint64_t pos = PAGE + ALIGN_PAGE(IMAGE_SIZE);
	if (os != le32(old + 16) || pos + ALIGN_PAGE(r) > BOOT)
		stop("OS header mismatch or insufficient space for new kernel.");
	byte *out = alloc(BOOT);
	memcpy(out, old, PAGE);
	for (int i = 0; i < 4; i++) out[8+i] = (byte)((uint32_t)IMAGE_SIZE >> (8*i));
	memcpy(out + PAGE, image, IMAGE_SIZE);
	memcpy(out + pos, ram, r);
	if (memcmp(ramdisk(out, 1), ram, r) || memcmp(out + 12, old + 12, PAGE - 12) ||
	    !match(hash(out + PAGE, IMAGE_SIZE), (Digest)IMAGE_SHA))
		stop("Repack verification failed.");
	return out;
}

/* Preserve a full, private partition backup and bind it to both the current
 * recovery and the stock vendor pair. Never overwrite an existing backup. */
struct record {
	Digest current, vendor, overlay, original, replacement;
	uint32_t variant;
};

static int open_data(void)
{
	int fd = open(DATA, O_DIRECTORY | O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	struct statvfs space;
	if (fd < 0 || fstatvfs(fd, &space) || (space.f_flag & ST_RDONLY))
		stop("Mount writable /data in OrangeFox first.");
#ifndef FIXTURES
	struct statfs fs;
	struct stat root, data;
	if (fstatfs(fd, &fs) || (fs.f_type != F2FS_SUPER_MAGIC && fs.f_type != EXT4_SUPER_MAGIC) ||
	    fstat(fd, &data) || stat("/", &root) || data.st_dev == root.st_dev)
		stop("Persistent ext4 or F2FS /data is required.");
#endif
	if (mode != RESTORE && space.f_bavail * (uint64_t)space.f_frsize < 192 * MIB)
		stop("Need 192 MiB free in /data for a verified backup.");
	return fd;
}

static void save(int dir, const char *name, void *p, size_t n)
{
	int fd = openat(dir, name, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
	if (fd < 0 || transfer(fd, p, n, 0, 1) || fsync(fd) || close(fd))
		stop("Backup could not be saved. No partition changes.");
}

static void recover(int dir, const char *name, void *p, size_t n)
{
	int fd = openat(dir, name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	struct stat s;
	if (fd < 0 || fstat(fd, &s) || !S_ISREG(s.st_mode) || s.st_nlink != 1 ||
	    (uint64_t)s.st_size != n || s.st_uid != geteuid() || (s.st_mode & 077))
		stop("Backup missing, incomplete or not private.");
	load(fd, p, n);
	close(fd);
}

static int private_dir(void)
{
	int fd = open(backup_dir, O_DIRECTORY | O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
	struct stat st, data;
	if (fd < 0 || fstat(fd, &st) || stat(DATA, &data) || st.st_dev != data.st_dev ||
	    st.st_uid != geteuid() || (st.st_mode & 077))
		stop("Backup directory missing or unsafe.");
	return fd;
}

static void backup(int data, byte *old, struct record *record)
{
	struct record saved;
	if (mkdir(backup_dir, 0700)) stop("Backup path already exists or is unavailable.");
	int dir = private_dir();
	save(dir, "boot.img", old, BOOT);
	save(dir, "state.bin", record, sizeof(*record));
	if (fsync(dir) || fsync(data)) stop("Cannot sync backup directory.");
	recover(dir, "state.bin", &saved, sizeof(saved));
	byte *verify = alloc(BOOT);
	recover(dir, "boot.img", verify, BOOT);
	if (memcmp(record, &saved, sizeof(saved)) || memcmp(verify, old, BOOT))
		stop("Backup verification failed.");
	free(verify);
	close(dir);
	say("Backup read back OK: %s/boot.img", backup_dir);
}

static int same_disk(int fd, const byte *expected)
{
	byte tmp[65536];
	for (size_t pos = 0; pos < BOOT; pos += sizeof(tmp)) {
		if (transfer(fd, tmp, sizeof(tmp), pos, 0) ||
		    memcmp(tmp, expected + pos, sizeof(tmp))) return 0;
	}
	return 1;
}

static int write_verify(int fd, byte *image, int undo)
{
#ifdef FIXTURES
	if (!undo && !access("short-write", F_OK)) {
		transfer(fd, image, MIB, 0, 1);
		return 0;
	}
#endif
	(void)undo;
	if (transfer(fd, image, BOOT, 0, 1) || fsync(fd)) return 0;
	(void)posix_fadvise(fd, 0, BOOT, POSIX_FADV_DONTNEED);
#ifdef FIXTURES
	if (!undo && !access("bad-readback", F_OK)) return 0;
#endif
	return same_disk(fd, image);
}

static void commit_boot(byte *before, byte *next)
{
	slots();
	int fd = partition("boot", target, BOOT, 1);
	if (flock(fd, LOCK_EX | LOCK_NB) || !same_disk(fd, before))
		stop("Target busy or changed during preflight.");
	say("Writing only boot_%c. Do not interrupt.", target);
	wrote = 1;
	if (!write_verify(fd, next, 0)) {
		if (!write_verify(fd, before, 1))
			stop("WRITE AND ROLLBACK FAILED. Stay on the original slot. Keep the backup.");
		stop("Write or verification failed. Previous contents restored and verified.");
	}
	if (close(fd)) stop("Error closing boot partition. Do not change slots.");
	say("Verified all 128 MiB of boot_%c. Running slot unchanged.", target);
}

int main(int argc, char **argv)
{
	char *end;
	struct record record = {0}, saved;
	struct stat st;
	if (argc != 4 || strcmp(argv[1], "3")) return 2;
	long channel = strtol(argv[2], &end, 10);
	if (*end || channel < 1 || channel > 65535 || fcntl(channel, F_GETFD) == -1) return 2;
	ui = channel;
	if (mode != CHECK && mode != INSTALL && mode != RESTORE) return 2;
	say("Redmi Note 11 spes/spesn - Linux 6.18 alpha.3 - %s", names[mode]);
	say("Experimental. Android boot unverified. No automatic slot switch.");
	record.variant = identify();
	byte *kernel = payload(argv[3]);
	record.vendor = same_pair("vendor_boot", VENDOR, vendor_check);
	record.overlay = same_pair("dtbo", OVERLAY, overlay_check);
	say("Both vendor_boot and DTBO pairs match. Kernel SHA-256 OK.");

	int fd = partition("boot", running, BOOT, 0);
	byte *now = alloc(BOOT);
	load(fd, now, BOOT);
	close(fd);
	record.current = hash(now, BOOT);
	ramdisk(now, 0);
	uint32_t os = le32(now + 16);
	fd = partition("boot", target, BOOT, 0);
	load(fd, now, BOOT);
	close(fd);
	int data = open_data();
	byte *old = now;
	if (mode == RESTORE) {
		int dir = private_dir();
		recover(dir, "state.bin", &saved, sizeof(saved));
		old = alloc(BOOT);
		recover(dir, "boot.img", old, BOOT);
		close(dir);
	} else if (!lstat(backup_dir, &st) || errno != ENOENT) {
		stop("Existing or inaccessible backup. Keep it and check the original slot.");
	}

	byte *next = repack(old, kernel, os);
	record.original = hash(old, BOOT);
	record.replacement = hash(next, BOOT);
	if (match(record.original, record.replacement)) stop("Already installed.");
	say("v3 header and original ramdisk verified. Target boot_%c.", target);

	if (mode == CHECK) {
		say("CHECK PASSED. No writes. Hardware boot is still untested.");
	} else if (mode == INSTALL) {
		backup(data, old, &record);
		commit_boot(old, next);
		say("Staged only. Keep the original slot and an off-device backup.");
	} else {
		if (saved.variant != record.variant)
			stop("Backup belongs to a different board.");
		if (memcmp(&saved, &record, sizeof(saved)))
			stop("Backup, current boot or vendor images have changed.");
		if (!memcmp(now, old, BOOT)) {
			say("Already restored. No writes.");
		} else {
			/* A power cut may leave a mix of the two known images.
			 * Refuse unrelated data, even if a valid backup is present. */
			for (size_t i = 0; i < BOOT; i++)
				if (now[i] != old[i] && now[i] != next[i])
					stop("Target no longer matches this install. Nothing restored.");
			commit_boot(now, old);
			say("Restored the original inactive boot. Backup retained.");
		}
	}
	close(data);
	return 0;
}
