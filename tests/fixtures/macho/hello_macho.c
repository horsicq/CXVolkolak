/* Source of the UPX Mach-O smoke-test fixtures; see make_fixtures.sh. */
#include <stdio.h>
#include <string.h>
static char big[200000] = {1};
int main(int argc, char **argv) {
    for (int i = 0; i < (int)sizeof big; i++) big[i] = (char)(i * 7);
    printf("Hello from Mach-O sample, argc=%d sum=%d\n", argc, big[12345]);
    return 0;
}
