/********************************************************************************
 *                                                                              *
 *                           Z W E I F E N S T E R                             *
 *                                                                              *
 *              Norton Commander style dual-pane manager for the               *
 *                       Genie IIIs under Holte CP/M+                          *
 *                                                                              *
 *                          Egbert Schroeer   1994                             *
 *                                                                              *
 ********************************************************************************/

/* M2: real BDOS directory reads replace M1's hardcoded panes.
 * Left = C:9 HITECH, right = D:11 IMAGES.
 *
 * BDOS find-first/next (17/18) on a wildcard FCB enumerates names -- a
 * multi-extent file shows up once per extent, deduped by name+ext as
 * they're collected. Size comes from BDOS 35 (F_SIZE, Compute File Size):
 * point an exact FCB at the file, call it, read the record count back out
 * of the FCB's random-record field. No EXM, no DPB, no manual extent
 * summing -- BDOS already does that internally.
 *
 * No scrolling yet -- list is capped to what the pane fits.
 */

#include <stdio.h>
#include <conio.h>
#include <string.h>
#include <grafik.h>
#include <cpm.h>

#define ESC 0x1B
#define MAXENT 200
#define PANEROWS 17     /* rows 2..18 usable before the pane border */

struct dirent {
    char name[8];
    char ext[3];
};

static struct dirent ents[MAXENT];
static int nents;
static char dmabuf[128];
static struct fcb sfcb;

void selwin(char num, char top, char bottom, char left, char right)
{
    putchar(ESC); putchar('F'); putchar(num + 32);
    putchar(ESC); putchar('I'); putchar(top + 32);
    putchar(ESC); putchar('J'); putchar(bottom + 32);
    putchar(ESC); putchar('K'); putchar(left + 32);
    putchar(ESC); putchar('L'); putchar(right + 32);
}

void frame(void)
{
    line(0, 432, 639, 432);                    /* title rule */

    line(0,   30, 310,  30);                    /* left pane border */
    line(0,  410, 310,  410);
    line(0,   30,   0,  410);
    line(310,  30, 310,  410);

    line(330,  30, 639,  30);                   /* right pane border */
    line(330, 410, 639, 410);
    line(330,  30, 330,  410);
    line(639,  30, 639,  410);
}

/* Fill ents[]/nents with every unique filename for one drive+user.
 * drive: 1=A,2=B,3=C,4=D...  (FCB convention, 0 would mean "default"). */
void read_dir(int drive, int user)
{
    int rc, i, dup;
    char *e;
    char nm[8], xt[3];

    nents = 0;
    bdos(CPMSDMA, dmabuf);
    bdos(CPMSUID, user);

    memset(&sfcb, 0, sizeof(sfcb));
    sfcb.dr = drive;
    for (i = 0; i < 8; i++) sfcb.name[i] = '?';
    for (i = 0; i < 3; i++) sfcb.ft[i]   = '?';

    rc = bdos(CPMFFST, &sfcb);
    while (rc != 0xFF && nents < MAXENT) {
        e = dmabuf + (rc & 3) * 32;
        if ((e[0] & 0x7F) <= 15) {              /* skip label/timestamp slots */
            for (i = 0; i < 8; i++) nm[i] = e[1 + i] & 0x7F;
            for (i = 0; i < 3; i++) xt[i] = e[9 + i] & 0x7F;

            dup = 0;
            for (i = 0; i < nents; i++) {
                if (memcmp(ents[i].name, nm, 8) == 0 &&
                    memcmp(ents[i].ext,  xt, 3) == 0) { dup = 1; break; }
            }
            if (!dup) {
                memcpy(ents[nents].name, nm, 8);
                memcpy(ents[nents].ext,  xt, 3);
                nents++;
            }
        }
        rc = bdos(CPMFNXT, &sfcb);
    }
}

/* BDOS 35 on an exact (non-wildcard) FCB: records come back in the FCB's
 * random-record field, 3 bytes little-endian. *128 for bytes. */
long file_size(int drive, int user, char *nm, char *xt)
{
    struct fcb f;
    long recs;

    memset(&f, 0, sizeof(f));
    f.dr = drive;
    memcpy(f.name, nm, 8);
    memcpy(f.ft,   xt, 3);
    bdos(CPMSUID, user);
    bdos(CPMCFS, &f);
    recs = (long)f.ranrec[0] | ((long)f.ranrec[1] << 8) | ((long)f.ranrec[2] << 16);
    return recs * 128L;
}

/* Print a long right-padded to 6 columns -- fixed-width column, no libc
 * dependency for it beyond fputs. */
void put_long6(long v)
{
    char buf[7];
    int i;

    for (i = 5; i >= 0; i--) {
        buf[i] = '0' + (v % 10);
        v /= 10;
    }
    for (i = 0; i < 5 && buf[i] == '0'; i++) buf[i] = ' ';
    buf[6] = 0;
    fputs(buf, stdout);
}

void list_pane(int drive, int user)
{
    int i, j, printed;
    long bytes;
    char nbuf[9], ebuf[4];

    printed = 0;
    for (i = 0; i < nents && printed < PANEROWS; i++) {
        bytes = file_size(drive, user, ents[i].name, ents[i].ext);

        memcpy(nbuf, ents[i].name, 8); nbuf[8] = 0;
        memcpy(ebuf, ents[i].ext, 3);  ebuf[3] = 0;
        /* trim trailing spaces */
        for (j = 7; j >= 0 && nbuf[j] == ' '; j--) nbuf[j] = 0;
        for (j = 2; j >= 0 && ebuf[j] == ' '; j--) ebuf[j] = 0;

        printf("%s.%-3s ", nbuf, ebuf);
        put_long6(bytes);
        fputs("\r\n", stdout);
        printed++;
    }
}

int main(void)
{
    putchar(0x1A);
    openpl();
    frame();

    selwin(1, 2, 20, 1, 38);
    putchar(0x1A);
    printf("C:9  HITECH\r\n\r\n");
    read_dir(3, 9);
    list_pane(3, 9);

    selwin(2, 2, 20, 41, 78);
    putchar(0x1A);
    printf("D:11  IMAGES\r\n\r\n");
    read_dir(4, 11);
    list_pane(4, 11);

    selwin(1, 2, 20, 1, 38);
    getch();

    selwin(0, 0, 23, 0, 79);
    closepl();
    return 0;
}
