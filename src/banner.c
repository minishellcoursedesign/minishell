#include <stdio.h>
#include <unistd.h>

#include "banner.h"

void print_banner(void) {
    if (!isatty(STDIN_FILENO)) {
        return;
    }

    printf("\n");
    printf(C_WHITE"+-----------------------------------------------+\n");
    printf(C_WHITE"|                                               |\n");

    /* 第 1 行 */
    printf("|      "
           C_RED     "__  __"
           C_YELLOW  "_"
           "       "
           C_MAGENTA "_"
           "  "
           C_CYAN    "____  _          _ _"
           "    "
           C_WHITE   "|\n");

    /* 第 2 行 */
    printf("|     "
           C_RED     "/  \\/ "
           C_YELLOW  "(_)"
           C_GREEN   "____"
           " "
           C_MAGENTA "(_)"
           C_CYAN    "/ ___|| |__   ___| | |"
           "   "
           C_WHITE   "|\n");

    /* 第 3 行 */
    printf("|    "
           C_RED     "/ /\\  /"
           C_YELLOW  "| |"
           " "
           C_GREEN   "'_ \\"
           C_MAGENTA "| |"
           C_CYAN    "\\___ \\| '_ \\ / _ \\ | |"
           "   "
           C_WHITE   "|\n");

    /* 第 4 行 */
    printf("|   "
           C_RED     "/ /  \\ \\"
           C_YELLOW  "| |"
           " "
           C_GREEN   "| | |"

           C_MAGENTA " |"
           C_CYAN    " ___) | | | |  __/ | |"
           "   "
           C_WHITE   "|\n");

    /* 第 5 行 */
    printf("|  "
           C_RED     "/_/    \\_"
           C_YELLOW  "\\_|"

           C_GREEN   "_| |_|"

           C_MAGENTA "_|"
           C_CYAN    "|____/|_| |_|\\___|_|_|"
           "   "
           C_WHITE   "|\n");

    printf("|                                               |\n");
    printf("|  fork / exec / pipe / dup2                    |\n");
    printf("|  Type 'exit' to quit                          |\n");
    printf("+-----------------------------------------------+\n");
    printf(C_RESET "\n");

    fflush(stdout);
}
