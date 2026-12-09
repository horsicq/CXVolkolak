#include "../src/app.h"

#include <stdio.h>
#include <string.h>

static void capture_report(void *context, const char *line)
{
    snprintf(context, 4096, "%s", line);
}

int main(int argc, char **argv)
{
    char input[4096], companion[4096], missing[4096], report[4096], error[4096];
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
    if (present != 1 || absent != 0 || inaccessible != -1) return 5;

    const char *missing_message = "Required companion file 'install.bin' was not found alongside 'input.exe'. Provide the matching original setup files.";
    const char *inaccessible_message = "Cannot inspect the input directory for required companion file 'install.bin'. Ensure the input directory is accessible.";
    cxvolkolak_request request = {.input = "input.exe", .unpack = 1, .companion_error = error, .companion_error_capacity = sizeof(error)};
    if (cxvolkolak_companion_check(&request, "install.bin", 0, capture_report, report) != 3 ||
        strcmp(report, missing_message) != 0 || strcmp(error, missing_message) != 0) return 6;
    if (cxvolkolak_companion_check(&request, "install.bin", -1, capture_report, report) != 1 ||
        strcmp(report, inaccessible_message) != 0 || strcmp(error, inaccessible_message) != 0) return 7;
    return 0;
}
