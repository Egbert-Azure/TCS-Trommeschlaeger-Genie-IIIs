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

/* M7 (part 1): PCX/HRG preview (P), on the cursor-highlighted entry when
 * its extension is .PCX. Header struct, decodepcx() and pixeldump() are
 * ported from utilities-src/C/pcxshow.c (dispcx.c). Interactive prompts
 * (invert? offset? clear first?) are replaced with fixed defaults. Opens
 * by a drive-letter-prefixed path ("D:NAME.EXT", CP/M's F_PARSE
 * convention) against the highlighted pane's own drive/user. Monochrome
 * (1 bit/pixel) only.
 */

#include <stdio.h>
#include <string.h>
#include <grafik.h>
#include <cpm.h>

#define PCX_YMAX 449    /* Genie IIIs HRG: xmax=639, ymax=449, same as m5's
                         * own frame() bounds -- see pcxshow.c */
#define PCX_XMAX 639

struct pcxheader {
    char manufact;
    char version;
    char encode;
    char bpp;
    int  xmin, ymin, xmax, ymax;
    int  hres, vres;
    char colormap[48];
    char reserved;
    char ebene;
    int  bpline;
    int  paletinfo;
    char blank[58];
};
static struct pcxheader pcxhdr;
static int pcx_eof_flag = 0;

/* Ported from pcxshow.c's decodepcx() -- RLE-decode one scanline. */
int decodepcx(char *decodebuff, int bytesline, FILE *fp)
{
    int data, cnt;

    while (bytesline > 0) {
        cnt = 1;
        if (EOF == (data = getc(fp))) return EOF;
        if (0xc0 == (0xc0 & data)) {
            cnt = 0x3f & data;
            if (EOF == (data = getc(fp))) return EOF;
        }
        while (cnt--) {
            if (data == 0x1A) pcx_eof_flag = 1; else pcx_eof_flag = 0;
            if (pcx_eof_flag && data == 0x1A) data = 0;
            *decodebuff = data;
            ++decodebuff;
            --bytesline;
        }
    }
    return 0;
}

/* Ported from pcxshow.c's pixeldump() -- expand one decoded scanline (1
 * bit per pixel, monochrome) onto the HRG plane via point(). xoff fixed
 * at pcxhdr.xmin, no invert, no oversize-shrink. */
void pcx_pixeldump(char *rdbuff, int bytes, int line_)
{
    unsigned x;
    unsigned char byte, loop;

    bytes = bytes * 8;
    for (x = pcxhdr.xmin; x < (unsigned)bytes + pcxhdr.xmin; ++rdbuff) {
        byte = *rdbuff;
        for (loop = 0x80; loop > 0; loop >>= 1) {
            if (loop & byte) point(x, PCX_YMAX - line_);
            ++x;
        }
    }
}

#define ESC     0x1B
/* Both NBOARD's and WBOARD's arrow codes -- either table can be active at
 * runtime, so both are matched everywhere below. */
#define K_UP1   0x02    /* STX, NBOARD's UP-ARROW */
#define K_UP2   0x05    /* ENQ, WBOARD's UP-ARROW (WordStar diamond ^E) */
#define K_DOWN1 0x0A    /* LF,  NBOARD's DOWN-ARROW */
#define K_DOWN2 0x18    /* CAN, WBOARD's DOWN-ARROW (WordStar diamond ^X) */
#define K_SWAP  ' '
#define K_PICK_OK 0x0D  /* CR, the NEWLINE key */
#define K_QUIT  0x1B    /* ESC, i.e. BREAK key */

#define MAXENT 200
#define PANEROWS 13     /* rows 3..17 usable before the pane border,
                         * leaving room for the titlebar/cmdline/F-key
                         * legend rows */
#define ROWWIDTH 35     /* columns inside one pane, for the highlight bar --
                         * text sits 2 cols in from the border each side */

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

/* BDOS 10, buffered console input: echo, backspace/line-edit and the CR
 * termination all come for free. buf[0]=max on entry, buf[1]=count typed
 * on return, buf[2..]=the characters (no terminator). */
struct conbuf { unsigned char max, len; char buf[64]; };
static struct conbuf cbuf;

int read_line(char *out, int maxlen)
{
    int i;

    cbuf.max = maxlen;
    bdos(CPMRCOB, &cbuf);
    for (i = 0; i < cbuf.len; i++) out[i] = cbuf.buf[i];
    out[cbuf.len] = 0;
    fputs("\r\n", stdout);
    return cbuf.len;
}

/* Row layout (24 text rows, 0-23, top to bottom -- unrelated to HRG's own
 * Y-axis, which is pixel space and increases upward): titlebar row 0,
 * panes rows 3-17, command line row 19, F-key legend row 21. HRG borders
 * placed at the pixel Y for each row boundary (450px tall / 24 rows =
 * 18.75px/row): titlebar bottom border y=432 (row~1, unchanged from M1),
 * pane top y=410 (row~2, unchanged), pane bottom / cmdline top y=112
 * (row~18), cmdline bottom y=75 (row~20). */
void frame(void)
{
    line(0, 432, 639, 432);                    /* titlebar bottom border */
    line(0, 432,   0, 449);                     /* titlebar left/right */
    line(639, 432, 639, 449);

    line(0, 112, 639, 112);                     /* panes bottom / cmdline top,
                                                  * full width, shared */

    line(0,  410, 310,  410);                   /* left pane top/sides */
    line(0,  112,   0,  410);
    line(310, 112, 310,  410);

    line(330, 410, 639,  410);                  /* right pane top/sides */
    line(330, 112, 330,  410);
    line(639, 112, 639,  410);

    line(0,   75, 639,   75);                   /* cmdline bottom/sides */
    line(0,  112,   0,   75);
    line(639, 112, 639,  75);
}

/* Static chrome drawn once at startup: title bar and F-key legend. Free
 * space isn't shown -- BDOS 46 (F_FREESPC)'s calling convention isn't
 * documented in this toolchain, so it's omitted rather than guessed. */
void draw_chrome(void)
{
    static char *right = "GENIE IIIs -- HOLTE CP/M+";
    int pad, j;

    selwin(3, 0, 0, 1, 78);
    putchar(0x1A);
    fputs("ZWEIFENSTER", stdout);
    pad = 78 - 1 - 11 - strlen(right);
    for (j = 0; j < pad; j++) putchar(' ');
    fputs(right, stdout);

    selwin(5, 21, 21, 1, 78);
    putchar(0x1A);
    fputs("V view  R rename  D delete  G goto  C copy  M move  "
          "P preview  SPACE swap  ESC quit", stdout);
}

/* Command-line style prompt for the active pane, redrawn after every key
 * so it always reflects the current drive:user. Static cursor glyph, not a
 * real blink -- that would need a timed redraw loop, out of scope here. */
void draw_cmdline(void)
{
    struct pane *p = &panes[active];
    static char drvltr[] = "ABCDEFGH";

    selwin(4, 19, 19, 1, 78);
    putchar(0x1A);
    printf("%c:%-2d>_", drvltr[p->drive - 1], p->user);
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

/* Space-padded raw name/ext -> trimmed, null-terminated display strings. */
void format_name(struct dirent *e, char *nbuf, char *ebuf)
{
    int j;

    memcpy(nbuf, e->name, 8); nbuf[8] = 0;
    memcpy(ebuf, e->ext, 3);  ebuf[3] = 0;
    for (j = 7; j >= 0 && nbuf[j] == ' '; j--) nbuf[j] = 0;
    for (j = 2; j >= 0 && ebuf[j] == ' '; j--) ebuf[j] = 0;
}

/* "name.ext" or "name" text -> 8+3 space-padded uppercase FCB fields. */
void parse_name(char *in, char *nm, char *xt)
{
    int n;

    nm[0]=' ';nm[1]=' ';nm[2]=' ';nm[3]=' ';nm[4]=' ';nm[5]=' ';nm[6]=' ';nm[7]=' ';
    xt[0]=' ';xt[1]=' ';xt[2]=' ';

    n = 0;
    while (*in && *in != '.' && n < 8) {
        nm[n++] = (*in >= 'a' && *in <= 'z') ? *in - 32 : *in;
        in++;
    }
    while (*in && *in != '.') in++;
    if (*in == '.') {
        in++;
        n = 0;
        while (*in && n < 3) {
            xt[n++] = (*in >= 'a' && *in <= 'z') ? *in - 32 : *in;
            in++;
        }
    }
}

void print_row(struct pane *p, int i, int highlight)
{
    struct dirent *e = &p->ents[i];
    char nbuf[9], ebuf[4];
    long bytes;
    int j, len, pad;

    format_name(e, nbuf, ebuf);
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

/* Solid inverse header bar -- same ESC 'R'/'S' + pad-to-width technique
 * as a highlighted row, applied unconditionally instead of only on the
 * cursor row. */
void print_header(struct pane *p)
{
    static char drvltr[] = "ABCDEFGH";
    int pad, j;

    putchar(ESC); putchar('R');
    printf("%c:%-2d", drvltr[p->drive - 1], p->user);
    pad = ROWWIDTH - 4;   /* "X:NN" is always exactly 4 columns */
    for (j = 0; j < pad; j++) putchar(' ');
    putchar(ESC); putchar('S');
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
        case K_UP1: case K_UP2:
            if (sel > 0) sel--;
            break;
        case K_DOWN1: case K_DOWN2:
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

/* Paged raw dump of the highlighted file. CR and LF both print unmodified
 * -- see the file header for why neither alone is "next line" here.
 * Stops at ^Z, CP/M's text EOF marker. */
void view_file(int idx)
{
    struct pane *p = &panes[idx];
    struct fcb f;
    static char vbuf[128];
    char nbuf[9], ebuf[4];
    int rc, i, lines, done, key;
    char ch;

    if (p->nents == 0) return;
    format_name(&p->ents[p->cursor], nbuf, ebuf);

    memset(&f, 0, sizeof(f));
    f.dr = p->drive;
    memcpy(f.name, p->ents[p->cursor].name, 8);
    memcpy(f.ft,   p->ents[p->cursor].ext, 3);
    bdos(CPMSUID, p->user);
    if (bdos(CPMOPN, &f) == 0xFF) return;

    selwin(p->winnum, p->top, p->bottom, p->left, p->right);
    putchar(0x1A);
    printf("%s.%s\r\n\r\n", nbuf, ebuf);
    lines = 2;

    done = 0;
    while (!done) {
        bdos(CPMSDMA, vbuf);
        rc = bdos(CPMREAD, &f);
        if (rc != 0) break;   /* 0 = ok, nonzero = EOF/error */

        for (i = 0; i < 128 && !done; i++) {
            ch = vbuf[i];
            if (ch == 0x1A) { done = 1; break; }
            putchar(ch);
            if (ch == '\n') {
                lines++;
                if (lines >= PANEROWS - 2) {
                    fputs("-- more (ESC=stop) --", stdout);
                    key = rawkey();
                    putchar(0x1A);
                    lines = 0;
                    if (key == K_QUIT) done = 1;
                }
            }
        }
    }
    bdos(CPMCLS, &f);

    fputs("\r\n-- end (any key) --", stdout);
    rawkey();

    draw_pane(idx);
}

/* Rename the highlighted file. New name typed via BDOS 10 -- backspace,
 * echo and CR-termination all come from the BDOS call itself. */
void rename_file(int idx)
{
    struct pane *p = &panes[idx];
    struct fcb f;
    char nbuf[9], ebuf[4];
    char input[32];
    char nm[8], xt[3];
    int n;

    if (p->nents == 0) return;
    format_name(&p->ents[p->cursor], nbuf, ebuf);

    selwin(p->winnum, p->top, p->bottom, p->left, p->right);
    putchar(0x1A);
    printf("rename %s.%s\r\nnew name: ", nbuf, ebuf);

    n = read_line(input, 20);
    if (n == 0) { draw_pane(idx); return; }
    parse_name(input, nm, xt);

    memset(&f, 0, sizeof(f));
    f.dr = p->drive;
    memcpy(f.name, p->ents[p->cursor].name, 8);
    memcpy(f.ft,   p->ents[p->cursor].ext, 3);
    memcpy(f.dm,     nm, 8);   /* dm[16] is where F_RENAME expects the new name */
    memcpy(f.dm + 8, xt, 3);
    bdos(CPMSUID, p->user);
    bdos(CPMREN, &f);

    read_dir(p);
    if (p->cursor >= p->nents) p->cursor = p->nents > 0 ? p->nents - 1 : 0;
    draw_pane(idx);
}

/* Delete the highlighted file, y/n confirmed first. */
void delete_file(int idx)
{
    struct pane *p = &panes[idx];
    struct fcb f;
    char nbuf[9], ebuf[4];
    int key;

    if (p->nents == 0) return;
    format_name(&p->ents[p->cursor], nbuf, ebuf);

    selwin(p->winnum, p->top, p->bottom, p->left, p->right);
    putchar(0x1A);
    printf("delete %s.%s ?\r\n\r\ny/n: ", nbuf, ebuf);

    key = rawkey();
    if (key != 'y' && key != 'Y') { draw_pane(idx); return; }

    memset(&f, 0, sizeof(f));
    f.dr = p->drive;
    memcpy(f.name, p->ents[p->cursor].name, 8);
    memcpy(f.ft,   p->ents[p->cursor].ext, 3);
    bdos(CPMSUID, p->user);
    bdos(CPMDEL, &f);

    read_dir(p);
    if (p->cursor >= p->nents) p->cursor = p->nents > 0 ? p->nents - 1 : 0;
    draw_pane(idx);
}

/* Preview the highlighted .PCX file full-screen via HRG; does nothing if
 * the extension doesn't match. Opened by "D:NAME.EXT" -- the drive-letter
 * prefix sets the FCB's dr field directly, so this works regardless of
 * which drive is currently logged in. The user area is still selected
 * explicitly first, since a path string carries no user number. */
void preview_pcx(int idx)
{
    struct pane *p = &panes[idx];
    static char drvltr[] = "ABCDEFGH";
    char nbuf[9], ebuf[4];
    char path[20];
    FILE *fp;
    static char decodebuff[200];
    char *loader;
    int i, bytesline, line_, status;

    if (p->nents == 0) return;
    format_name(&p->ents[p->cursor], nbuf, ebuf);
    if (strcmp(ebuf, "PCX") != 0) return;

    sprintf(path, "%c:%s.%s", drvltr[p->drive - 1], nbuf, ebuf);
    bdos(CPMSUID, p->user);
    fp = fopen(path, "rb");
    if (fp == NULL) return;

    loader = (char *)&pcxhdr;
    for (i = 0; i < 128; i++) *loader++ = (char)fgetc(fp);
    bytesline = pcxhdr.bpline;

    selwin(0, 0, 23, 0, 79);
    putchar(0x1A);
    erase();

    line_ = pcxhdr.ymin;
    status = 0;
    while (status != EOF) {
        status = decodepcx(decodebuff, bytesline, fp);
        if (status == EOF) break;
        pcx_pixeldump(decodebuff, bytesline, line_);
        ++line_;
    }
    fclose(fp);

    selwin(4, 19, 19, 1, 78);
    putchar(0x1A);
    fputs("-- end preview (any key) --", stdout);
    rawkey();

    erase();     /* clear the previewed image off the HRG plane -- frame()
                  * only draws new lines, it doesn't clear old ones */
    frame();
    draw_chrome();
    draw_pane(0);
    draw_pane(1);
    draw_cmdline();
}

int dst_has(struct pane *p, char *nm, char *xt)
{
    int i;
    for (i = 0; i < p->nents; i++) {
        if (memcmp(p->ents[i].name, nm, 8) == 0 &&
            memcmp(p->ents[i].ext,  xt, 3) == 0) return 1;
    }
    return 0;
}

/* Copy (or, if do_move, copy-then-delete-original) the highlighted file
 * from the active pane to the other pane's current drive:user. Plain
 * sequential BDOS open/read/write/close, 128 bytes at a time -- same DMA
 * buffer discipline as read_dir()/view_file(). Progress is one period per
 * record, printed on the command-line row. */
void copy_move_file(int idx, int do_move)
{
    struct pane *src = &panes[idx];
    struct pane *dst = &panes[1 - idx];
    struct fcb sf, df;
    static char cbuf2[128];
    char nbuf[9], ebuf[4];
    static char drvltr[] = "ABCDEFGH";
    int rc, key;

    if (src->nents == 0) return;
    format_name(&src->ents[src->cursor], nbuf, ebuf);

    if (dst_has(dst, src->ents[src->cursor].name, src->ents[src->cursor].ext)) {
        selwin(4, 19, 19, 1, 78);
        putchar(0x1A);
        printf("%s.%s exists on %c:%-2d, overwrite? y/n: ",
               nbuf, ebuf, drvltr[dst->drive - 1], dst->user);
        key = rawkey();
        if (key != 'y' && key != 'Y') { draw_cmdline(); return; }
    }

    selwin(4, 19, 19, 1, 78);
    putchar(0x1A);
    printf("%s %s.%s -> %c:%-2d ",
           do_move ? "move" : "copy", nbuf, ebuf,
           drvltr[dst->drive - 1], dst->user);

    memset(&sf, 0, sizeof(sf));
    sf.dr = src->drive;
    memcpy(sf.name, src->ents[src->cursor].name, 8);
    memcpy(sf.ft,   src->ents[src->cursor].ext, 3);
    bdos(CPMSUID, src->user);
    if (bdos(CPMOPN, &sf) == 0xFF) { draw_pane(idx); return; }

    memset(&df, 0, sizeof(df));
    df.dr = dst->drive;
    memcpy(df.name, src->ents[src->cursor].name, 8);
    memcpy(df.ft,   src->ents[src->cursor].ext, 3);
    bdos(CPMSUID, dst->user);
    bdos(CPMDEL, &df);              /* clear any same-named file first */
    if (bdos(CPMMAKE, &df) == 0xFF) {
        bdos(CPMSUID, src->user);
        bdos(CPMCLS, &sf);
        draw_pane(idx);
        return;
    }

    for (;;) {
        bdos(CPMSDMA, cbuf2);
        bdos(CPMSUID, src->user);
        rc = bdos(CPMREAD, &sf);
        if (rc != 0) break;
        bdos(CPMSUID, dst->user);
        bdos(CPMWRIT, &df);
        putchar('.');
    }

    bdos(CPMSUID, src->user);
    bdos(CPMCLS, &sf);
    bdos(CPMSUID, dst->user);
    bdos(CPMCLS, &df);

    if (do_move) {
        memset(&sf, 0, sizeof(sf));
        sf.dr = src->drive;
        memcpy(sf.name, src->ents[src->cursor].name, 8);
        memcpy(sf.ft,   src->ents[src->cursor].ext, 3);
        bdos(CPMSUID, src->user);
        bdos(CPMDEL, &sf);
    }

    read_dir(src);
    read_dir(dst);
    if (src->cursor >= src->nents) src->cursor = src->nents > 0 ? src->nents - 1 : 0;
    draw_pane(0);
    draw_pane(1);
}

int main(void)
{
    unsigned char c;
    int quit;

    putchar(ESC); putchar('N');   /* select NBOARD keyboard table */
    putchar(0x1A);
    openpl();
    frame();

    init_pane(0, 3, 9,  1, 3, 18, 2,  37);
    init_pane(1, 4, 11, 2, 3, 18, 42, 77);
    read_dir(&panes[0]);
    read_dir(&panes[1]);
    load_ndr();

    active = 0;
    draw_chrome();
    draw_pane(0);
    draw_pane(1);
    draw_cmdline();

    quit = 0;
    while (!quit) {
        c = rawkey();
        switch (c) {
        case K_UP1: case K_UP2:
            move_cursor(-1);
            break;
        case K_DOWN1: case K_DOWN2:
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
        case 'v': case 'V':
            view_file(active);
            break;
        case 'r': case 'R':
            rename_file(active);
            break;
        case 'd': case 'D':
            delete_file(active);
            break;
        case 'c': case 'C':
            copy_move_file(active, 0);
            break;
        case 'm': case 'M':
            copy_move_file(active, 1);
            break;
        case 'p': case 'P':
            preview_pcx(active);
            break;
        case K_QUIT:
            quit = 1;
            break;
        }
        if (!quit) draw_cmdline();
    }

    selwin(0, 0, 23, 0, 79);
    closepl();
    return 0;
}
