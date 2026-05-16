#ifndef HYDRAHAZARD_TOOLS_PORTABILITY_H
#define HYDRAHAZARD_TOOLS_PORTABILITY_H

#include <sys/stat.h>

#if defined(_WIN32) || defined(_WIN64) || defined(__CYGWIN__)
    #include <direct.h>
    #include <io.h>
    #define HH_MKDIR(path, mode) _mkdir(path)
    #ifndef S_ISDIR
        #define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
    #endif
    #ifndef S_IFDIR
        #define S_IFDIR _S_IFDIR
    #endif
    #ifndef S_IFMT
        #define S_IFMT _S_IFMT
    #endif
#else
    #include <unistd.h>
    #define HH_MKDIR(path, mode) mkdir(path, mode)
#endif

/* Fallback for S_ISDIR if not defined by sys/stat.h */
#ifndef S_ISDIR
    #ifdef S_IFDIR
        #define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
    #else
        #define S_ISDIR(m) 0
    #endif
#endif

#endif /* HYDRAHAZARD_TOOLS_PORTABILITY_H */
