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

/* M3: navigation. Arrow-key highlight bar, SPACE swaps the active pane,
 * G opens an NDR-aware drive:user switcher for the active pane.
 *
 * Highlight is ESC 'R'/'S', the driver's inverse-display-mode toggle
 * (src/driver.mac TAB2E), not a colour attribute -- this hardware is
 * monochrome HRG. Redraws the whole active pane on every move.
 *
 * Genie IIIs has no Tab key (src/driver.mac's NBOARD table: letters,
 * digits, arrows, F1-F8, P1-P5, no HT slot). SPACE swaps panes instead;
 * G opens the switcher rather than an F-key.
 *
 * Arrow codes are WBOARD's (ENQ=up, CAN=down, DC3=left, EOT=right), not
 * NBOARD's (STX/LF/SOH/ACK) -- this Holte boot comes up with WBOARD
 * active. Left/right unused this milestone. BREAK sends ESC -- quit.
 *
 * G opens the switcher: Z3PLUS's own DEFAULT.NDR, read straight out of
 * C:0's Z3PLUS.LBR. An .LBR is a small uncompressed archive: a 32-byte
 * directory (member name/ext, start sector, length in 128-byte sectors)
 * followed by the member data. Z3PLUS rewrites NDR by appending a fresh
 * copy and marking the old entry deleted (status 0xFE), so only status
 * 0x00 entries are live. NDR records are 18 bytes (drive, user, name[16])
 * and are not sector-aligned, so the member is read whole into one buffer
 * first and parsed after.
 */

#include <stdio.h>
#include <string.h>
#include <grafik.h>
#include <cpm.h>

#define ESC     0x1B
#define K_UP    0x05    /* ENQ, WBOARD's UP-ARROW (WordStar diamond ^E) */
#define K_DOWN  0x18    /* CAN, WBOARD's DOWN-ARROW (WordStar diamond ^X) */
#define K_SWAP  ' '
#define K_PICK_OK 0x0D  /* CR, the NEWLINE key */
#define K_QUIT  0x1B    /* ESC, i.e. BREAK key */

#define MAXENT 200
#define PANEROWS 17     /* rows 2..18 usable before the pane border */
#define ROWWIDTH 37     /* columns inside one pane, for the highlight bar */

#define NDR_DRIVE 3     /* C: -- Z3PLUS.LBR lives on C:0 */
#define NDR_USER  0
#define MAXNDR 40
#define NDRBUFSZ 1024   /* 8 sectors; DEFAULT.NDR was 5 (640 bytes) as seen */

struct ndrent {
    unsigned char drive, user;
    char name[16];
};

static struct ndrent ndr[MAXNDR];
static int nndr;
static char ndrbuf[NDRBUFSZ];

struct dirent {
    char name[8];
    char ext[3];
};

struct pane {
    int drive, user;
    int winnum;
    int top, bottom, left, right;
    struct dirent ents[MAXENT];
    int nents;
    int cursor;
};

static struct pane panes[2];
static int active;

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

/* BDOS 6, direct console I/O (E=0FFH): raw unbuffered single-key read, no
 * echo or line editing. HI-TECH's getch() doesn't return arrow-key
 * control codes intact; BDOS 6 does. */
int rawkey(void)
{
    int c;

    do {
        c = bdos(CPMDCIO, 0xFF);
    } while (c == 0);
    return c & 0xFF;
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

void init_pane(int idx, int drive, int user, int winnum,
               int top, int bottom, int left, int right)
{
    struct pane *p = &panes[idx];
    p->drive = drive;
    p->user  = user;
    p->winnum = winnum;
    p->top = top; p->bottom = bottom; p->left = left; p->right = right;
    p->nents = 0;
    p->cursor = 0;
}

/* Fill p->ents/p->nents with every unique filename in p's drive+user. */
void read_dir(struct pane *p)
{
    int rc, i, dup;
    char *e;
    char nm[8], xt[3];

    p->nents = 0;
    bdos(CPMSDMA, dmabuf);
    bdos(CPMSUID, p->user);

    memset(&sfcb, 0, sizeof(sfcb));
    sfcb.dr = p->drive;
    for (i = 0; i < 8; i++) sfcb.name[i] = '?';
    for (i = 0; i < 3; i++) sfcb.ft[i]   = '?';

    rc = bdos(CPMFFST, &sfcb);
    while (rc != 0xFF && p->nents < MAXENT) {
        e = dmabuf + (rc & 3) * 32;
        if ((e[0] & 0x7F) <= 15) {              /* skip label/timestamp slots */
            for (i = 0; i < 8; i++) nm[i] = e[1 + i] & 0x7F;
            for (i = 0; i < 3; i++) xt[i] = e[9 + i] & 0x7F;

            dup = 0;
            for (i = 0; i < p->nents; i++) {
                if (memcmp(p->ents[i].name, nm, 8) == 0 &&
                    memcmp(p->ents[i].ext,  xt, 3) == 0) { dup = 1; break; }
            }
            if (!dup) {
                memcpy(p->ents[p->nents].name, nm, 8);
                memcpy(p->ents[p->nents].ext,  xt, 3);
                p->nents++;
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

/* Print a long right-padded to 6 columns. */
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

void print_row(struct pane *p, int i, int highlight)
{
    struct dirent *e = &p->ents[i];
    char nbuf[9], ebuf[4];
    long bytes;
    int j, len, pad;

    memcpy(nbuf, e->name, 8); nbuf[8] = 0;
    memcpy(ebuf, e->ext, 3);  ebuf[3] = 0;
    for (j = 7; j >= 0 && nbuf[j] == ' '; j--) nbuf[j] = 0;
    for (j = 2; j >= 0 && ebuf[j] == ' '; j--) ebuf[j] = 0;

    bytes = file_size(p->drive, p->user, e->name, e->ext);

    if (highlight) { putchar(ESC); putchar('R'); }

    printf("%s.%-3s ", nbuf, ebuf);
    put_long6(bytes);

    len = strlen(nbuf) + 5 + 6;     /* name + '.' + ext(3) + ' ' + size(6) */
    pad = ROWWIDTH - len;
    for (j = 0; j < pad; j++) putchar(' ');

    if (highlight) { putchar(ESC); putchar('S'); }
    fputs("\r\n", stdout);
}

void print_header(struct pane *p)
{
    static char drvltr[] = "ABCDEFGH";
    printf("%c:%-2d ", drvltr[p->drive - 1], p->user);
}

void draw_pane(int idx)
{
    struct pane *p = &panes[idx];
    int i, n;

    selwin(p->winnum, p->top, p->bottom, p->left, p->right);
    putchar(0x1A);
    print_header(p);
    fputs("\r\n\r\n", stdout);

    n = p->nents;
    if (n > PANEROWS - 2) n = PANEROWS - 2;
    for (i = 0; i < n; i++) {
        print_row(p, i, idx == active && i == p->cursor);
    }
}

void move_cursor(int delta)
{
    struct pane *p = &panes[active];
    int n = p->nents;

    if (n > PANEROWS - 2) n = PANEROWS - 2;   /* not scrolled into view yet */
    if (n == 0) return;

    p->cursor += delta;
    if (p->cursor < 0) p->cursor = 0;
    if (p->cursor >= n) p->cursor = n - 1;

    draw_pane(active);
}

static char lbrsect[128];   /* static, not local -- HI-TECH C's IX+d stack
                             * addressing uses a signed 8-bit offset
                             * (-128..127); a 128-byte local here
                             * overflows it. */

/* Find "DEFAULT NDR" (name padded to 8, ext padded to 3) in the given
 * .LBR's own directory, skipping any deleted (status != 0) copies. Returns
 * the member's start sector and length in 128-byte sectors, both 0 if not
 * found. Assumes the .LBR is already open on f. */
void lbr_find(struct fcb *f, char *nm, char *xt, int *start, int *len)
{
    int dirsecs, i, n, sec;
    char *e;

    *start = 0; *len = 0;

    f->ranrec[0] = 0; f->ranrec[1] = 0; f->ranrec[2] = 0;
    bdos(CPMSDMA, lbrsect);
    if (bdos(CPMRRAN, f) != 0) return;
    dirsecs = (unsigned char)lbrsect[14] | ((unsigned char)lbrsect[15] << 8);

    for (i = 0; i < dirsecs; i++) {
        sec = i;
        f->ranrec[0] = sec & 0xFF; f->ranrec[1] = (sec >> 8) & 0xFF; f->ranrec[2] = 0;
        if (bdos(CPMRRAN, f) != 0) break;
        for (n = 0; n < 4; n++) {
            e = lbrsect + n * 32;
            if (e[0] == 0x00 && memcmp(e + 1, nm, 8) == 0 && memcmp(e + 9, xt, 3) == 0) {
                *start = (unsigned char)e[12] | ((unsigned char)e[13] << 8);
                *len   = (unsigned char)e[14] | ((unsigned char)e[15] << 8);
            }
        }
    }
}

/* Load Z3PLUS's DEFAULT.NDR (Named Directory Register) out of C:0's
 * Z3PLUS.LBR into ndr[]/nndr. Returns nndr. */
int load_ndr(void)
{
    struct fcb f;
    int start, len, i, sec, nbytes, j;

    nndr = 0;

    memset(&f, 0, sizeof(f));
    f.dr = NDR_DRIVE;
    memcpy(f.name, "Z3PLUS  ", 8);
    memcpy(f.ft,   "LBR", 3);
    bdos(CPMSUID, NDR_USER);
    if (bdos(CPMOPN, &f) == 0xFF) return 0;

    lbr_find(&f, "DEFAULT ", "NDR", &start, &len);
    if (len == 0) { bdos(CPMCLS, &f); return 0; }
    if (len * 128 > NDRBUFSZ) len = NDRBUFSZ / 128;

    nbytes = 0;
    for (i = 0; i < len; i++) {
        sec = start + i;
        f.ranrec[0] = sec & 0xFF; f.ranrec[1] = (sec >> 8) & 0xFF; f.ranrec[2] = 0;
        bdos(CPMSDMA, ndrbuf + nbytes);
        if (bdos(CPMRRAN, &f) != 0) break;
        nbytes += 128;
    }
    bdos(CPMCLS, &f);

    for (j = 0; j + 18 <= nbytes && nndr < MAXNDR; j += 18) {
        unsigned char d = ndrbuf[j];
        if (d == 0) break;   /* zero-fill padding past the last real record */
        ndr[nndr].drive = d;
        ndr[nndr].user  = ndrbuf[j + 1];
        memcpy(ndr[nndr].name, ndrbuf + j + 2, 16);
        nndr++;
    }
    return nndr;
}

/* NDR picker for the active pane: highlight-list like draw_pane, confirm
 * with the NEWLINE key, cancel with BREAK. No scrolling, same limit as the
 * file lists -- caps at what the pane fits. */
void pick_location(int idx)
{
    struct pane *p = &panes[idx];
    static char drvltr[] = "ABCDEFGH";
    char nbuf[17];
    int sel, n, i, j, pad, key, done;

    n = nndr;
    if (n > PANEROWS - 2) n = PANEROWS - 2;
    if (n == 0) return;

    sel = 0;
    done = 0;
    while (!done) {
        selwin(p->winnum, p->top, p->bottom, p->left, p->right);
        putchar(0x1A);
        fputs("go to:\r\n\r\n", stdout);

        for (i = 0; i < n; i++) {
            memcpy(nbuf, ndr[i].name, 16); nbuf[16] = 0;
            for (j = 15; j >= 0 && nbuf[j] == ' '; j--) nbuf[j] = 0;

            if (i == sel) { putchar(ESC); putchar('R'); }
            printf("%-16s %c:%-2d", nbuf, drvltr[ndr[i].drive - 1], ndr[i].user);
            pad = ROWWIDTH - 16 - 1 - 4;
            for (j = 0; j < pad; j++) putchar(' ');
            if (i == sel) { putchar(ESC); putchar('S'); }
            fputs("\r\n", stdout);
        }

        key = rawkey();
        switch (key) {
        case K_UP:
            if (sel > 0) sel--;
            break;
        case K_DOWN:
            if (sel < n - 1) sel++;
            break;
        case K_PICK_OK:
            p->drive = ndr[sel].drive;
            p->user  = ndr[sel].user;
            read_dir(p);
            p->cursor = 0;
            done = 1;
            break;
        case K_QUIT:
            done = 1;
            break;
        }
    }
    draw_pane(idx);
}

int main(void)
{
    unsigned char c;
    int quit;

    putchar(0x1A);
    openpl();
    frame();

    init_pane(0, 3, 9,  1, 2, 20, 1,  38);
    init_pane(1, 4, 11, 2, 2, 20, 41, 78);
    read_dir(&panes[0]);
    read_dir(&panes[1]);
    load_ndr();

    active = 0;
    draw_pane(0);
    draw_pane(1);

    quit = 0;
    while (!quit) {
        c = rawkey();
        switch (c) {
        case K_UP:
            move_cursor(-1);
            break;
        case K_DOWN:
            move_cursor(1);
            break;
        case K_SWAP:
            active = 1 - active;
            draw_pane(0);
            draw_pane(1);
            break;
        case 'g': case 'G':
            pick_location(active);
            break;
        case K_QUIT:
            quit = 1;
            break;
        }
    }

    selwin(0, 0, 23, 0, 79);
    closepl();
    return 0;
}
