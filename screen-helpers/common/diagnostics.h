/* The firmware creates /run as a root-owned, boot-scoped directory.
 * mkdir never opens an existing entry, including any symbolic link.
 * Record only one bit per crash. Omit paths and payloads from the marker.
 */
#define CRASH_ONE "/run/snorca-ace-label-crash-1"
#define CRASH_TWO "/run/snorca-ace-label-crash-2"
#define EEXIST 17
int mkdir(const char *path, mode_t mode);
static volatile int crash_armed;
static void crash_handler(int sig)
{
    if (crash_armed) {
        crash_armed = 0;
        if (mkdir(CRASH_ONE, 0700) == -1 && errno == EEXIST)
            (void)mkdir(CRASH_TWO, 0700);
    }
    raise(sig);
}

/* Use the existing diagnostic stream. No log files or path overrides. */
static void logf_(const char *fmt, ...)
{
    char buf[512];
    const char prefix[] = "ace-label: ";
    memcpy(buf, prefix, sizeof prefix - 1);
    va_list args;
    va_start(args, fmt);
    int count = vsnprintf(buf + sizeof prefix - 1, sizeof buf - sizeof prefix, fmt, args);
    va_end(args);
    if (count < 0) return;
    size_t used = (size_t)count;
    if (used >= sizeof buf - sizeof prefix) used = sizeof buf - sizeof prefix - 1;
    used += sizeof prefix - 1;
    buf[used++] = '\n';
    (void)write(2, buf, used);
}
