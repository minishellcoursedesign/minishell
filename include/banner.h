#ifndef BANNER_H
#define BANNER_H

#define C_RED     "\033[1;31m"
#define C_YELLOW  "\033[1;33m"
#define C_GREEN   "\033[1;32m"
#define C_MAGENTA "\033[1;35m"
#define C_CYAN    "\033[1;36m"
#define C_RESET   "\033[0m"
#define C_WHITE   "\033[1;37m"

#include "shell.h"

void print_banner(void);

#endif /* BANNER_H */