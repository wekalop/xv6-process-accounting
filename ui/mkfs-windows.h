// Lets mkfs/mkfs.c compile with MinGW. Used only by ui/build-windows.sh.
#include <fcntl.h>
#include <io.h>
#include <string.h>

// Windows opens files in text mode by default, which would corrupt fs.img.
#define open(path, flags, ...) open(path, (flags) | O_BINARY, ##__VA_ARGS__)
#define index(s, c)       strchr(s, c)
#define bzero(p, n)       memset(p, 0, n)
#define bcopy(from, to, n) memmove(to, from, n)
