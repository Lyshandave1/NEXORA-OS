/*
 * Mawax OS - Isolated POSIX / musl C Runtime Verification App
 *
 * Uses standard ISO C / POSIX headers (<stdio.h>, <stdlib.h>, <string.h>,
 * <unistd.h>, <sys/utsname.h>) and dynamically links against the isolated
 * /opt/mawax-runtime/lib/ld-musl-x86_64.so.1 runtime.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/utsname.h>

int main(void)
{
    struct utsname uts;
    char *heap_buf = (char *)malloc(128);
    if (!heap_buf) {
        fprintf(stderr, "MAWAX-RUNTIME: malloc failed\n");
        return 1;
    }

    if (uname(&uts) == 0) {
        snprintf(heap_buf, 128, "Mawax OS musl-1.2.5 runtime OK (%s %s %s, uid=%u)",
                 uts.sysname, uts.release, uts.machine, (unsigned)getuid());
    } else {
        snprintf(heap_buf, 128, "Mawax OS musl-1.2.5 runtime OK (uid=%u)",
                 (unsigned)getuid());
    }

    printf("MAWAX-RUNTIME: %s\n", heap_buf);
    free(heap_buf);
    return 0;
}
