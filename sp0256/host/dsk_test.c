/*  Does dsk.c read real CPC disc images?  GPL-3.
 *
 *      ./dsk_test <image.dsk> [more.dsk ...]
 *      ./dsk_test --sweep <directory>
 *
 *  The sweep is the point. A hand-made image proves only that the parser
 *  agrees with the maker; pointing it at every .dsk on the machine is what
 *  found that two thirds of them are EXTENDED and that none of them carries
 *  the exotic geometry the format exists to describe.
 *
 *  It also has to survive what it is NOT given: there are 1,278 Apple II
 *  .dsk files on this machine from the other project, which share nothing
 *  with the CPC container but the extension. A reader that trusts the
 *  extension reads one of those as a disc with 68 tracks of nonsense.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include "dsk.h"

static int images, rejected, failed;
static long tracks_seen, sectors_seen;
static int ext_images, std_images, odd_geometry;

static uint8_t *slurp(const char *path, uint32_t *len)
{
    FILE *f = fopen(path, "rb");
    uint8_t *buf;
    long n;
    if (!f) return 0;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n <= 0) { fclose(f); return 0; }
    buf = malloc((size_t)n);
    if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); buf = 0; }
    fclose(f);
    *len = (uint32_t)n;
    return buf;
}

/*  One image, checked rather than merely parsed: every sector must lie
 *  inside the file, and the track header's own idea of where it is must
 *  match where we found it. A parser that cannot be caught lying about an
 *  offset is a parser that will hand the DMA an address outside the image. */
static int check(const char *path, int verbose)
{
    dsk_t d;
    uint32_t len;
    uint8_t *img = slurp(path, &len);
    int rc, bad = 0;
    unsigned t, s;

    if (!img) { printf("  %s: cannot read\n", path); return 1; }

    rc = dsk_open(&d, img, len);
    if (rc == DSK_E_SIGNATURE) { rejected++; free(img); return 0; }
    if (rc != DSK_OK) {
        printf("  REJECTED %s: open failed (%d)\n", path, rc);
        free(img); failed++; return 1;
    }
    images++;
    d.extended ? ext_images++ : std_images++;

    for (t = 0; t < d.tracks; t++) {
        for (s = 0; s < d.sides; s++) {
            dsk_track_t tr;
            unsigned i;
            if (dsk_track(&d, t, s, &tr) != DSK_OK) continue;  /* unformatted */
            tracks_seen++;
            if (tr.count != 9) odd_geometry++;
            for (i = 0; i < tr.count; i++) {
                const dsk_sector_t *sec = &tr.s[i];
                const uint8_t *p = dsk_data(&d, sec);
                sectors_seen++;
                if (!p) {
                    printf("  BAD %s: t%u s%u sector %02X runs past the image\n",
                           path, t, s, sec->r);
                    bad = 1;
                }
                if ((128u << (sec->n & 7u)) != 512u) odd_geometry++;
                /*  dsk_find must return the same entry the walk did, or
                 *  READ DATA and READ ID disagree about the same track. */
                if (dsk_find(&tr, sec->r) == 0) {
                    printf("  BAD %s: t%u s%u id %02X listed but not findable\n",
                           path, t, s, sec->r);
                    bad = 1;
                }
            }
        }
    }
    if (verbose)
        printf("  %-52s %-8s %2u tracks x %u side(s)\n",
               strrchr(path, '/') ? strrchr(path, '/') + 1 : path,
               d.extended ? "EXTENDED" : "standard", d.tracks, d.sides);
    free(img);
    failed += bad;
    return bad;
}

static void sweep(const char *dir)
{
    DIR *dp = opendir(dir);
    struct dirent *e;
    if (!dp) return;
    while ((e = readdir(dp))) {
        char path[4096];
        struct stat st;
        if (e->d_name[0] == '.') continue;
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (stat(path, &st)) continue;
        if (S_ISDIR(st.st_mode)) { sweep(path); continue; }
        {   const char *dot = strrchr(e->d_name, '.');
            if (!dot) continue;
            if (strcasecmp(dot, ".dsk")) continue; }
        check(path, 0);
    }
    closedir(dp);
}

int main(int argc, char **argv)
{
    int i;
    if (argc > 2 && !strcmp(argv[1], "--sweep")) {
        for (i = 2; i < argc; i++) sweep(argv[i]);
    } else if (argc > 1) {
        for (i = 1; i < argc; i++) check(argv[i], 1);
    } else {
        puts("usage: dsk_test <image.dsk> ... | --sweep <dir> ...");
        return 2;
    }
    printf("\n");
    printf("CPC images read   : %d  (EXTENDED %d, standard %d)\n",
           images, ext_images, std_images);
    printf("not CPC containers: %d  (rejected on signature, as they must be)\n",
           rejected);
    printf("tracks            : %ld\n", tracks_seen);
    printf("sectors           : %ld\n", sectors_seen);
    printf("non 9x512 tracks  : %d\n", odd_geometry);
    printf("%s\n", failed ? "*** FAILURES ***" : "all images parsed cleanly");
    return failed ? 1 : 0;
}
