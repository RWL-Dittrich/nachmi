/* glibc 2.18 compatibility for code built by Ubuntu's arm-linux-gnueabihf gcc 13 (glibc 2.39 headers) and run on the
 * unit (glibc 2.18). Ubuntu's static libstdc++/libgcc and anything compiled with its headers reference these newer
 * glibc symbols; each one is implemented here on top of what 2.18 (or kernel 3.10) has. Linked statically into every
 * binary built with cross/toolchain.cmake. Compile with -U_TIME_BITS -U_FILE_OFFSET_BITS (32-bit time, as the unit).
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

/* 0 = "maybe more than one thread": libstdc++ then always takes its thread-safe paths. */
char __libc_single_threaded = 0;

/* C23 variants only add 0b prefixes; the old functions are close enough. The new headers redirect strtoul & co.
 * to the __isoc23_ names themselves, so the old ones are reached by their assembler names. */
extern unsigned long old_strtoul(const char *, char **, int) __asm__("strtoul");
extern long old_strtol(const char *, char **, int) __asm__("strtol");
extern unsigned long long old_strtoull(const char *, char **, int) __asm__("strtoull");
extern long long old_strtoll(const char *, char **, int) __asm__("strtoll");
extern int old_vsscanf(const char *, const char *, va_list) __asm__("vsscanf");
unsigned long __isoc23_strtoul(const char *s, char **e, int b) { return old_strtoul(s, e, b); }
long __isoc23_strtol(const char *s, char **e, int b) { return old_strtol(s, e, b); }
unsigned long long __isoc23_strtoull(const char *s, char **e, int b) { return old_strtoull(s, e, b); }
long long __isoc23_strtoll(const char *s, char **e, int b) { return old_strtoll(s, e, b); }
int __isoc23_vsscanf(const char *s, const char *fmt, va_list ap) { return old_vsscanf(s, fmt, ap); }
extern int old_vfscanf(FILE *, const char *, va_list) __asm__("vfscanf");
int __isoc23_fscanf(FILE *f, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = old_vfscanf(f, fmt, ap);
    va_end(ap);
    return r;
}

/* 64-bit time structs as glibc's _TIME_BITS=64 ABI lays them out on 32-bit ARM. */
struct ts64 { int64_t tv_sec; int32_t tv_nsec; int32_t pad; };
struct tv64 { int64_t tv_sec; int64_t tv_usec; };

int __clock_gettime64(clockid_t c, struct ts64 *t)
{
    struct timespec s;
    int r = clock_gettime(c, &s);
    if (r == 0) { t->tv_sec = s.tv_sec; t->tv_nsec = s.tv_nsec; t->pad = 0; }
    return r;
}

int __gettimeofday64(struct tv64 *t, void *tz)
{
    struct timeval v;
    int r = gettimeofday(&v, tz);
    if (r == 0 && t) { t->tv_sec = v.tv_sec; t->tv_usec = v.tv_usec; }
    return r;
}

int __nanosleep64(const struct ts64 *req, struct ts64 *rem)
{
    struct timespec q = { (time_t)req->tv_sec, req->tv_nsec }, m;
    int r = nanosleep(&q, rem ? &m : 0);
    if (r != 0 && rem) { rem->tv_sec = m.tv_sec; rem->tv_nsec = m.tv_nsec; rem->pad = 0; }
    return r;
}

/* Only non-time ioctls (FIONREAD and the like) come through here; their argument is passed unchanged. */
int __ioctl_time64(int fd, unsigned long req, ...)
{
    va_list ap;
    va_start(ap, req);
    void *arg = va_arg(ap, void *);
    va_end(ap);
    return ioctl(fd, req, arg);
}

/* struct stat with 64-bit times (glibc 2.39 __stat64_t64 on arm), filled from the kernel's stat64 */
struct stat_t64 {
    uint64_t st_dev; uint64_t st_ino; uint32_t st_mode; uint32_t st_nlink; uint32_t st_uid; uint32_t st_gid;
    uint64_t st_rdev; int64_t st_size; int32_t st_blksize; int32_t __pad3; int64_t st_blocks;
    struct ts64 st_atim, st_mtim, st_ctim;
};
struct kstat64 {  /* arch/arm/include/uapi/asm/stat.h */
    unsigned long long st_dev; unsigned char __pad0[4]; unsigned long __st_ino; unsigned int st_mode;
    unsigned int st_nlink; unsigned long st_uid; unsigned long st_gid; unsigned long long st_rdev;
    unsigned char __pad3[4]; long long st_size; unsigned long st_blksize; unsigned long long st_blocks;
    unsigned long st_atime_, st_atime_nsec, st_mtime_, st_mtime_nsec, st_ctime_, st_ctime_nsec;
    unsigned long long st_ino;
};
static int fill(int r, const struct kstat64 *k, struct stat_t64 *s)
{
    if (r != 0)
        return r;
    memset(s, 0, sizeof *s);
    s->st_dev = k->st_dev; s->st_ino = k->st_ino; s->st_mode = k->st_mode; s->st_nlink = k->st_nlink;
    s->st_uid = k->st_uid; s->st_gid = k->st_gid; s->st_rdev = k->st_rdev; s->st_size = k->st_size;
    s->st_blksize = k->st_blksize; s->st_blocks = k->st_blocks;
    s->st_atim.tv_sec = k->st_atime_; s->st_atim.tv_nsec = k->st_atime_nsec;
    s->st_mtim.tv_sec = k->st_mtime_; s->st_mtim.tv_nsec = k->st_mtime_nsec;
    s->st_ctim.tv_sec = k->st_ctime_; s->st_ctim.tv_nsec = k->st_ctime_nsec;
    return 0;
}
int __fstat64_time64(int fd, struct stat_t64 *s) { struct kstat64 k; return fill(syscall(SYS_fstat64, fd, &k), &k, s); }
int __stat64_time64(const char *p, struct stat_t64 *s) { struct kstat64 k; return fill(syscall(SYS_stat64, p, &k), &k, s); }
int __lstat64_time64(const char *p, struct stat_t64 *s) { struct kstat64 k; return fill(syscall(SYS_lstat64, p, &k), &k, s); }

/* Kernel 3.10 has no getrandom(2): read /dev/urandom. */
int getentropy(void *buf, size_t n)
{
    if (n > 256) { errno = EIO; return -1; }
    int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return -1;
    size_t got = 0;
    while (got < n) {
        ssize_t r = read(fd, (char *)buf + got, n - got);
        if (r <= 0) { if (r < 0 && errno == EINTR) continue; close(fd); errno = EIO; return -1; }
        got += r;
    }
    close(fd);
    return 0;
}

uint32_t arc4random(void)
{
    uint32_t v = 0;
    if (getentropy(&v, sizeof v) != 0)
        v = (uint32_t)time(0) ^ (uint32_t)getpid();  /* shortcut: weak fallback, only if /dev/urandom fails */
    return v;
}

/* atexit lives in libc_nonshared.a, which the unit's sysroot does not have. */
extern void *__dso_handle;
extern int __cxa_atexit(void (*f)(void *), void *arg, void *dso);
int atexit(void (*f)(void)) { return __cxa_atexit((void (*)(void *))f, 0, __dso_handle); }

/* The sysroot's crt1.o is glibc 2.39's: it passes no init/fini to __libc_start_main, because since 2.34 libc runs
 * .init_array itself. glibc 2.18 does not, so no global constructor (std::cout's included) would run. Linked with
 * -Wl,--wrap=__libc_start_main, this hands 2.18 the init/fini that older crt1.o files passed (__libc_csu_init/fini). */
extern void (*__preinit_array_start[])(int, char **, char **) __attribute__((visibility("hidden")));
extern void (*__preinit_array_end[])(int, char **, char **) __attribute__((visibility("hidden")));
extern void (*__init_array_start[])(int, char **, char **) __attribute__((visibility("hidden")));
extern void (*__init_array_end[])(int, char **, char **) __attribute__((visibility("hidden")));
extern void (*__fini_array_start[])(void) __attribute__((visibility("hidden")));
extern void (*__fini_array_end[])(void) __attribute__((visibility("hidden")));

static void csu_init(int argc, char **argv, char **envp)
{
    for (size_t i = 0; i < (size_t)(__preinit_array_end - __preinit_array_start); i++)
        __preinit_array_start[i](argc, argv, envp);
    for (size_t i = 0; i < (size_t)(__init_array_end - __init_array_start); i++)
        __init_array_start[i](argc, argv, envp);
}

static void csu_fini(void)
{
    for (size_t i = __fini_array_end - __fini_array_start; i-- > 0;)
        __fini_array_start[i]();
}

typedef int (*main_fn)(int, char **, char **);
extern int __real___libc_start_main(main_fn, int, char **, void (*)(int, char **, char **), void (*)(void),
                                    void (*)(void), void *);
int __wrap___libc_start_main(main_fn main, int argc, char **argv, void (*init)(int, char **, char **),
                             void (*fini)(void), void (*rtld_fini)(void), void *stack_end)
{
    return __real___libc_start_main(main, argc, argv, init ? init : csu_init, fini ? fini : csu_fini, rtld_fini, stack_end);
}

/* glibc 2.18 exports stat/fstat/lstat and pthread_atfork only through libc_nonshared.a (missing from the sysroot):
 * the same wrappers here. _STAT_VER is 3 on arm. */
struct stat;
struct stat64;
extern int __xstat(int, const char *, struct stat *);
extern int __fxstat(int, int, struct stat *);
extern int __lxstat(int, const char *, struct stat *);
extern int __xstat64(int, const char *, struct stat64 *);
extern int __fxstat64(int, int, struct stat64 *);
extern int __lxstat64(int, const char *, struct stat64 *);
int stat(const char *p, struct stat *s) { return __xstat(3, p, s); }
int fstat(int fd, struct stat *s) { return __fxstat(3, fd, s); }
int lstat(const char *p, struct stat *s) { return __lxstat(3, p, s); }
int stat64(const char *p, struct stat64 *s) { return __xstat64(3, p, s); }
int fstat64(int fd, struct stat64 *s) { return __fxstat64(3, fd, s); }
int lstat64(const char *p, struct stat64 *s) { return __lxstat64(3, p, s); }
extern int __register_atfork(void (*)(void), void (*)(void), void (*)(void), void *);
int pthread_atfork(void (*prepare)(void), void (*parent)(void), void (*child)(void))
{
    return __register_atfork(prepare, parent, child, __dso_handle);
}

int __isoc23_sscanf(const char *s, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = old_vsscanf(s, fmt, ap);
    va_end(ap);
    return r;
}

int __utimensat64(int dirfd, const char *path, const struct ts64 t[2], int flags)
{
    struct timespec s[2];
    if (t) { for (int i = 0; i < 2; i++) { s[i].tv_sec = (time_t)t[i].tv_sec; s[i].tv_nsec = t[i].tv_nsec; } }
    return utimensat(dirfd, path, t ? s : 0, flags);
}

/* glibc 2.28+ headers map fcntl to fcntl64 when _FILE_OFFSET_BITS=64 (Dropbear's configure sets it); with that
 * define the lock commands are already the 64-bit ones, so 2.18's fcntl takes them as they are. */
extern int old_fcntl(int, int, ...) __asm__("fcntl");
int fcntl64(int fd, int cmd, ...)
{
    va_list ap;
    va_start(ap, cmd);
    void *arg = va_arg(ap, void *);
    va_end(ap);
    return old_fcntl(fd, cmd, arg);
}
