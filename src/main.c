#include "app.h"

int main(int argc, char **argv)
{
    if (argc == 1) {
        char *help_argv[] = {argv[0], "--help", NULL};
        return cxvolkolak_cli_option(2, help_argv, "CXVolkolak");
    }
    return cxvolkolak_cli_option(argc, argv, "CXVolkolak");
}
