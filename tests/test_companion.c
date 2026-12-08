#include "../src/app.h"

#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    char input[4096], companion[4096], missing[4096];
    FILE *file;
    if (argc != 2 || snprintf(input, sizeof(input), "%s/input.exe", argv[1]) >= (int)sizeof(input) ||
        snprintf(companion, sizeof(companion), "%s/InStAlL.BiN", argv[1]) >= (int)sizeof(companion) ||
        snprintf(missing, sizeof(missing), "%s/nonexistent-directory/input.exe", argv[1]) >= (int)sizeof(missing)) return 1;
    if (cxvolkolak_companion_present(NULL, "install.bin") != -1 ||
        cxvolkolak_companion_present(input, "") != -1 ||
        cxvolkolak_companion_present(input, "install.bin") != 0) return 2;
    file = fopen(companion, "rb");
    if (file) { fclose(file); return 3; }
    file = fopen(companion, "wb");
    if (!file || fclose(file) != 0) return 3;
    int present = cxvolkolak_companion_present(input, "install.bin");
    int absent = cxvolkolak_companion_present(input, "_MSSETUP._Q_");
    int inaccessible = cxvolkolak_companion_present(missing, "install.bin");
    if (remove(companion) != 0) return 4;
    return present == 1 && absent == 0 && inaccessible == -1 ? 0 : 5;
}
