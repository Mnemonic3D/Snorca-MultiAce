/* Minimal declarations for building against the printer image's glibc 2.38 (aarch64).
 * The Buildroot image ships no headers, so only what we use is declared here.
 * Types follow the aarch64 Linux LP64 ABI. */
#ifndef MINI_H
#define MINI_H
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdbool.h>

typedef long ssize_t;
typedef long off_t;
typedef int pid_t;
typedef unsigned int mode_t;
typedef unsigned long pthread_t;
typedef struct { long __sig_align[8]; } pthread_attr_t; /* opaque, 64 bytes */
typedef struct { long __align[6]; } pthread_mutex_t;   /* 48 bytes on aarch64 glibc */

#define O_RDONLY   0
#define O_WRONLY   1
#define O_RDWR     2
#define O_CREAT    0100
#define O_TRUNC    01000
#define O_APPEND   02000
#define O_NONBLOCK 04000
#define O_CLOEXEC  02000000
#define AT_FDCWD   (-100)
#define RTLD_NEXT  ((void *)-1l)
#define RTLD_DEFAULT ((void *)0)
#define SEEK_SET 0
#define SEEK_END 2
#define AF_UNIX 1
#define SOCK_STREAM 1
#define SOCK_CLOEXEC 02000000
#define EINTR 4
#define EAGAIN 11

struct timespec { long tv_sec; long tv_nsec; };
struct sockaddr_un { unsigned short sun_family; char sun_path[108]; };
struct pollfd { int fd; short events; short revents; };
#define POLLIN 0x001
#define CLOCK_MONOTONIC 1

extern int *__errno_location(void);
#define errno (*__errno_location())

int open(const char *path, int flags, ...);
int openat(int dirfd, const char *path, int flags, ...);
int close(int fd);
ssize_t read(int fd, void *buf, size_t n);
ssize_t write(int fd, const void *buf, size_t n);
off_t lseek(int fd, off_t off, int whence);
int ioctl(int fd, unsigned long req, ...);
int unlink(const char *path);
int rename(const char *a, const char *b);
int access(const char *path, int mode);
int socket(int d, int t, int p);
int connect(int fd, const void *addr, unsigned int len);
int poll(struct pollfd *fds, unsigned long n, int timeout);
int usleep(unsigned int us);
unsigned int sleep(unsigned int s);
int clock_gettime(int clk, struct timespec *ts);
ssize_t readlink(const char *path, char *buf, size_t n);
pid_t getpid(void);

void *malloc(size_t n);
void *calloc(size_t a, size_t b);
void *realloc(void *p, size_t n);
void free(void *p);
void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strstr(const char *h, const char *n);
char *strchr(const char *s, int c);
char *getenv(const char *name);
int snprintf(char *buf, size_t n, const char *fmt, ...);
int vsnprintf(char *buf, size_t n, const char *fmt, va_list ap);
long strtol(const char *s, char **end, int base);
int atoi(const char *s);

void *dlsym(void *handle, const char *name);
int pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*fn)(void *), void *arg);
int pthread_detach(pthread_t t);
int pthread_mutex_lock(pthread_mutex_t *m);
int pthread_mutex_unlock(pthread_mutex_t *m);
#define PTHREAD_MUTEX_INITIALIZER {{0,0,0,0,0,0}}

/* uapi constants */
#define FBIOGET_VSCREENINFO 0x4600
#define FBIOPUT_VSCREENINFO 0x4601
#define FBIOGET_FSCREENINFO 0x4602
#define FBIOPAN_DISPLAY     0x4606
#define FBIOBLANK           0x4611

struct fb_bitfield { uint32_t offset, length, msb_right; };
struct fb_var_screeninfo {
    uint32_t xres, yres, xres_virtual, yres_virtual, xoffset, yoffset, bits_per_pixel, grayscale;
    struct fb_bitfield red, green, blue, transp;
    uint32_t nonstd, activate, height, width, accel_flags, pixclock, left_margin, right_margin,
             upper_margin, lower_margin, hsync_len, vsync_len, sync, vmode, rotate, colorspace, reserved[4];
};
struct fb_fix_screeninfo {
    char id[16]; unsigned long smem_start; uint32_t smem_len, type, type_aux, visual;
    uint16_t xpanstep, ypanstep, ywrapstep; uint32_t line_length; unsigned long mmio_start;
    uint32_t mmio_len, accel; uint16_t capabilities, reserved[2];
};
struct input_absinfo { int32_t value, minimum, maximum, fuzz, flat, resolution; };
#endif
