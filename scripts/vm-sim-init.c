// SPDX-License-Identifier: GPL-2.0-only
/*
 * Minimal freestanding arm64 init for the QEMU virt smoke test.
 *
 * The GitHub runner is x86_64, so a host busybox cannot run in the arm64
 * guest.  Build this file with clang --target=aarch64-linux-gnu -nostdlib
 * and use it as /init; it only uses raw Linux syscalls to mount proc/sys/dev,
 * report the WCN driver registration and module parameters, and power off.
 */
typedef unsigned long u64;
typedef long s64;

#define SYS_openat 56
#define SYS_close 57
#define SYS_read 63
#define SYS_write 64
#define SYS_exit 93
#define SYS_reboot 142
#define SYS_mount 40
#define AT_FDCWD (-100)

static long sc4(long n, long a, long b, long c, long d)
{
	register long x0 __asm__("x0") = a;
	register long x1 __asm__("x1") = b;
	register long x2 __asm__("x2") = c;
	register long x3 __asm__("x3") = d;
	register long x8 __asm__("x8") = n;

	__asm__ __volatile__("svc #0"
			     : "+r"(x0)
			     : "r"(x1), "r"(x2), "r"(x3), "r"(x8)
			     : "memory");
	return x0;
}

static long sc5(long n, long a, long b, long c, long d, long e)
{
	register long x0 __asm__("x0") = a;
	register long x1 __asm__("x1") = b;
	register long x2 __asm__("x2") = c;
	register long x3 __asm__("x3") = d;
	register long x4 __asm__("x4") = e;
	register long x8 __asm__("x8") = n;

	__asm__ __volatile__("svc #0"
			     : "+r"(x0)
			     : "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x8)
			     : "memory");
	return x0;
}

static void sys_write(int fd, const void *buf, u64 len)
{
	sc4(SYS_write, fd, (long)buf, (long)len, 0);
}

static long sys_openat(const char *path)
{
	return sc4(SYS_openat, AT_FDCWD, (long)path, 0, 0);
}

static void sys_close(long fd)
{
	sc4(SYS_close, fd, 0, 0, 0);
}

static long sys_read(long fd, void *buf, u64 len)
{
	return sc4(SYS_read, fd, (long)buf, (long)len, 0);
}

static void sys_exit(int code)
{
	for (;;)
		sc4(SYS_exit, code, 0, 0, 0);
}

static void sys_poweroff(void)
{
	sc4(SYS_reboot, 0xfee1dead, 672274793, 0x4321fedc, 0);
}

static void mount_fs(const char *src, const char *dst, const char *type)
{
	sc5(SYS_mount, (long)src, (long)dst, (long)type, 0, 0);
}

static u64 str_len(const char *s)
{
	u64 n = 0;

	while (s[n])
		n++;
	return n;
}

static void puts(const char *s)
{
	sys_write(1, s, str_len(s));
}

static void append(char *dst, u64 *pos, u64 cap, const char *src)
{
	while (*src && *pos + 1 < cap)
		dst[(*pos)++] = *src++;
	dst[*pos] = '\0';
}

static void put_file(const char *path)
{
	char buf[160];
	long fd = sys_openat(path);
	long n;

	if (fd < 0)
		return;
	n = sys_read(fd, buf, sizeof(buf) - 1);
	sys_close(fd);
	if (n > 0)
		sys_write(1, buf, (u64)n);
}

static long path_exists(const char *path)
{
	long fd = sys_openat(path);

	if (fd < 0)
		return 0;
	sys_close(fd);
	return 1;
}

static int run(void)
{
	static const char *const params[] = {
		"auto_power", "sdio_transport", "sdio_readback", "pub_int_en0",
		"gnss_readback", "gnss_upload", "gnss_start",
		"upload_firmware", "start_core",
	};
	char path[160];
	u64 i;

	mount_fs("proc", "/proc", "proc");
	mount_fs("sysfs", "/sys", "sysfs");
	mount_fs("devtmpfs", "/dev", "devtmpfs");

	puts("=== VM_SIM_BEGIN ===\n");
	puts("VM_SIM_KERNEL ");
	put_file("/proc/version");
	puts("VM_SIM_CMDLINE ");
	put_file("/proc/cmdline");
	puts("\n");

	if (path_exists("/sys/bus/platform/drivers/unisoc-wcn-boot"))
		puts("VM_SIM: unisoc-wcn-boot driver registered\n");
	else
		puts("VM_SIM: unisoc-wcn-boot driver MISSING\n");

	if (path_exists("/sys/module/unisoc_wcn_core/parameters/enable"))
		puts("VM_SIM: unisoc-wcn-core object registered\n");
	else
		puts("VM_SIM: unisoc-wcn-core object MISSING\n");

	if (path_exists("/sys/bus/platform/drivers/unisoc-wlan-combo"))
		puts("VM_SIM: unisoc-wlan-combo driver registered\n");
	else
		puts("VM_SIM: unisoc-wlan-combo driver MISSING\n");

	for (i = 0; i < sizeof(params) / sizeof(params[0]); i++) {
		u64 pos = 0;

		append(path, &pos, sizeof(path),
		       "/sys/module/unisoc_wcn_boot/parameters/");
		append(path, &pos, sizeof(path), params[i]);
		if (!path_exists(path))
			continue;
		puts("VM_SIM_PARAM ");
		puts(params[i]);
		puts("=");
		put_file(path);
	}

	puts("VM_SIM_MODEL ");
	put_file("/sys/firmware/devicetree/base/model");
	puts("\n=== VM_SIM_DONE ===\n");
	sys_poweroff();
	return 1;
}

void _start(void)
{
	sys_exit(run());
}
