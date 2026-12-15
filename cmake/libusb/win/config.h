/* libusb's config.h for a MinGW-w64 build (fpvDESK; libusb ships one only for MSVC and for autotools) */
#define DEFAULT_VISIBILITY __attribute__((visibility("default")))
#define ENABLE_LOGGING 1
#define PLATFORM_WINDOWS 1
#define PRINTF_FORMAT(a, b) __attribute__((__format__(__printf__, a, b)))
#define HAVE_STDINT_H 1
#define HAVE_SYS_TIME_H 1
#define _GNU_SOURCE 1
