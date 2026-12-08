#include "apple_assets.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    char error[256] = {0};
    int ok = 0;
    if (argc == 4 && !strcmp(argv[1], "import")) {
        ok = d2r_apple_asset_import(argv[2], argv[3], NULL, NULL, error, sizeof error);
    } else if (argc == 3 && !strcmp(argv[1], "scan")) {
        d2r_apple_asset_report report;
        ok = d2r_apple_assets_scan(argv[2], &report, error, sizeof error);
        printf("present=%x missing=%x invalid=%x\n", report.present, report.missing, report.invalid);
    } else return 2;
    if (!ok) fprintf(stderr, "%s\n", error);
    return ok ? 0 : 1;
}
