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

/* M7 (part 1): PCX/HRG preview (P) for the highlighted .PCX file.
 * decodepcx()/pixeldump() ported from utilities-src/C/pcxshow.c
 * (dispcx.c). Opens by drive-letter-prefixed path ("D:NAME.EXT", CP/M's
 * F_PARSE convention). Monochrome (1 bit/pixel) only.
 *
 * M7 (part 2): F-key bindings, two static HRG icons (titlebar, pane
 * header), NDR name in the pane header. Only F1-F8 exist on this
 * keyboard (src/driver.mac). WBOARD's F6 code (STX, 0x02) equals K_UP1,
 * so F6 is unused; Move is on F4 instead. Letter keys (v/r/d/g/c/m)
 * still work alongside the F-keys.
 *
 * M6: E runs the highlighted .COM via BDOS 47 (Chain To Program, DRI's
 * own CP/M 3 Programmer's Manual): a null-terminated command line at the
 * default DMA buffer (0080h), C=47, E=0FFh to inherit the current
 * drive/user. Never returns on success -- control passes to CCP, which
 * loads and runs the target; a bad name is CCP's own error, not a hang.
 * No F-key free for it (F1-F8 all taken, F6 unusable), so letter-only.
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

/* F-key codes, NBOARD and WBOARD, from src/driver.mac. F6 is not used
 * anywhere -- WBOARD's F6 is STX (0x02), the same byte as K_UP1. */
#define KF1_N 0x80
#define KF1_W 0x16      /* SYN */
#define KF2_N 0x81
#define KF2_W 0x0E      /* SO */
#define KF3_N 0x82
#define KF3_W 0x07      /* BEL */
#define KF4_N 0x83
#define KF4_W 0x14      /* DC4 */
#define KF5_N 0x84
#define KF5_W 0x19      /* EM */
#define KF7_N 0x86
#define KF7_W 0x96
#define KF8_N 0x87
#define KF8_W 0x97

/* P4/P5, the driver's own dedicated page-up/page-down keys (src/driver.mac
 * TAB1S: "P4 = page up", "P5 = page down"). */
#define K_PGUP1 0x8B    /* NBOARD P4 */
#define K_PGUP2 0x12    /* WBOARD P4, DC2 */
#define K_PGDN1 0x8C    /* NBOARD P5 */
#define K_PGDN2 0x03    /* WBOARD P5, ETX */
#define K_PGUP3 ','     /* fallback: P4/P5 need a numeric keypad on the
                         * emulator (SDLK_KP_1..6), not present on every
                         * host keyboard */
#define K_PGDN3 '.'

#define MAXENT 200
#define PANEROWS 13     /* rows 3..17 usable before the pane border,
                         * leaving room for the titlebar/cmdline/F-key
                         * legend rows */
#define VISROWS (PANEROWS - 2)  /* entries visible per pane, after the
                                 * header row and the blank row under it */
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
    int scroll;     /* index of the first entry drawn -- move_cursor()
                     * keeps cursor inside [scroll, scroll+visible-1] */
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
    line(0, 449, 639, 449);                     /* titlebar top border */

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

/* Rectangle outline via 4 line() calls -- there is no fill primitive, so
 * every icon here is 1-bit outline by hardware necessity. */
void icon_box(int x1, int y1, int x2, int y2)
{
    line(x1, y1, x2, y1);
    line(x1, y2, x2, y2);
    line(x1, y1, x1, y2);
    line(x2, y1, x2, y2);
}

/* Titlebar icon, in the two columns left of "ZWEIFENSTER" (cols 0-1,
 * text now starts at col 2): two small window panes -- Zweifenster is
 * German for "two windows". */
void draw_title_icon(void)
{
    icon_box(2, 436, 6, 446);
    icon_box(9, 436, 13, 446);
}

/* Static chrome drawn once at startup: title bar and F-key legend. Free
 * space is per-pane instead (print_header()), since each pane's own
 * drive:user is what a copy/move into it actually has room for. */
void draw_chrome(void)
{
    static char *right = "GENIE IIIs -- HOLTE CP/M+";
    int pad, j;

    selwin(3, 0, 0, 2, 78);
    putchar(0x1A);
    fputs("ZWEIFENSTER", stdout);
    pad = 78 - 2 - 11 - strlen(right);
    for (j = 0; j < pad; j++) putchar(' ');
    fputs(right, stdout);
    draw_title_icon();

    selwin(5, 21, 21, 1, 78);
    putchar(0x1A);
    fputs("F1 Help F2 Goto F3 View F4 Move F5 Copy F7 Rename F8 Delete "
          "SPC swap ESC quit", stdout);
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
    p->scroll = 0;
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

/* BDOS 46 (Get Free Space): C=46, E=drive (0-based, A=0), current user
 * applies -- same bdos(CPMSUID,...) setup as file_size(). Free 128-byte
 * records come back at the DMA address, 3 bytes little-endian, same
 * layout as file_size()'s FCB field, just delivered via DMA instead. */
long free_space(int drive, int user)
{
    static char fsbuf[128];
    long recs;

    bdos(CPMSUID, user);
    bdos(CPMSDMA, fsbuf);
    bdos(CPMDFS, drive - 1);
    recs = (long)(unsigned char)fsbuf[0]
         | ((long)(unsigned char)fsbuf[1] << 8)
         | ((long)(unsigned char)fsbuf[2] << 16);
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

/* NDR name for a drive:user, trimmed, or "" if DEFAULT.NDR has no entry
 * for it. */
char *ndr_name_for(int drive, int user)
{
    static char nbuf[17];
    int i, j;

    for (i = 0; i < nndr; i++) {
        if (ndr[i].drive == drive && ndr[i].user == user) {
            memcpy(nbuf, ndr[i].name, 16); nbuf[16] = 0;
            for (j = 15; j >= 0 && nbuf[j] == ' '; j--) nbuf[j] = 0;
            return nbuf;
        }
    }
    return "";
}

/* Solid inverse header bar -- same ESC 'R'/'S' + pad-to-width technique
 * as a highlighted row, applied unconditionally instead of only on the
 * cursor row. Column 0 is left blank for the pane icon (drawn separately
 * on the HRG plane by draw_pane_icon()); "X:NN" starts at column 1, plus
 * the NDR name (" - NAME") when this drive:user has one, plus free space
 * in K. Built with sprintf() into a buffer so the pad width comes from
 * one strlen() instead of tracking each piece's length by hand. */
void print_header(struct pane *p)
{
    static char drvltr[] = "ABCDEFGH";
    static char buf[48];
    char *nm;
    long freek;
    int pad, j;

    putchar(ESC); putchar('R');
    putchar(' '); putchar(' ');
    nm = ndr_name_for(p->drive, p->user);
    freek = free_space(p->drive, p->user) / 1024L;
    if (nm[0])
        sprintf(buf, "%c:%-2d - %s  %ldK", drvltr[p->drive - 1], p->user, nm, freek);
    else
        sprintf(buf, "%c:%-2d  %ldK", drvltr[p->drive - 1], p->user, freek);
    fputs(buf, stdout);
    pad = ROWWIDTH - 2 - strlen(buf);
    for (j = 0; j < pad; j++) putchar(' ');
    putchar(ESC); putchar('S');
}

/* Pane header icon: small disk/cylinder glyph in column 0, the column
 * print_header() leaves blank. Row 3 (p->top) spans roughly y=390-410 --
 * see frame()'s row-layout comment for the pixel-per-row derivation.
 * Redrawn every draw_pane(), but it never changes shape, so redrawing
 * over itself is harmless. */
void draw_pane_icon(struct pane *p)
{
    int x1 = p->left * 8 + 3;
    int x2 = p->left * 8 + 12;

    icon_box(x1, 393, x2, 407);
    line(x1, 398, x2, 398);
    line(x1, 402, x2, 402);
}

/* Keep scroll such that cursor is inside [scroll, scroll+VISROWS-1] --
 * the same clamp after every place cursor or nents changes, rather than
 * repeating it at each call site. */
void clamp_scroll(struct pane *p)
{
    if (p->cursor < p->scroll) p->scroll = p->cursor;
    if (p->cursor >= p->scroll + VISROWS) p->scroll = p->cursor - VISROWS + 1;
    if (p->scroll < 0) p->scroll = 0;
}

void draw_pane(int idx)
{
    struct pane *p = &panes[idx];
    int i, last;

    selwin(p->winnum, p->top, p->bottom, p->left, p->right);
    putchar(0x1A);
    print_header(p);
    fputs("\r\n\r\n", stdout);

    last = p->scroll + VISROWS;
    if (last > p->nents) last = p->nents;
    for (i = p->scroll; i < last; i++) {
        print_row(p, i, idx == active && i == p->cursor);
    }
    draw_pane_icon(p);
}

/* delta is in entries, not rows -- +-1 for the arrow keys, +-VISROWS for
 * the page keys, same clamp either way. */
void move_cursor(int delta)
{
    struct pane *p = &panes[active];

    if (p->nents == 0) return;

    p->cursor += delta;
    if (p->cursor < 0) p->cursor = 0;
    if (p->cursor >= p->nents) p->cursor = p->nents - 1;
    clamp_scroll(p);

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
    if (n > VISROWS) n = VISROWS;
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
            p->scroll = 0;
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
    clamp_scroll(p);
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
    clamp_scroll(p);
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
    clamp_scroll(src);
    clamp_scroll(dst);
    draw_pane(0);
    draw_pane(1);
}

/* Run the highlighted .COM via BDOS 47. Builds "D:NAME" (no extension --
 * CCP appends .COM itself) at address 0080h, the default DMA buffer,
 * null-terminated. bdos(CPMSUID,...) first so E=0FFh's "inherit current
 * drive/user" picks up the pane's own user, not whatever was last set
 * elsewhere. Screen and HRG are torn down first, same as a normal quit
 * (main()'s own exit) -- the chain call hands off control for good, so
 * whatever CCP or the target program draws next lands on a clean screen
 * instead of over Zweifenster's own leftover chrome. Only reached past
 * bdos(CPMCHN,...) if the chain call itself couldn't even start (CP/M 3
 * spec: normally it never returns at all). */
void exec_file(int idx)
{
    struct pane *p = &panes[idx];
    static char drvltr[] = "ABCDEFGH";
    char nbuf[9], ebuf[4];
    char *cmd = (char *)0x80;

    if (p->nents == 0) return;
    format_name(&p->ents[p->cursor], nbuf, ebuf);
    if (strcmp(ebuf, "COM") != 0) return;

    bdos(CPMSUID, p->user);
    sprintf(cmd, "%c:%s", drvltr[p->drive - 1], nbuf);
    bdos(CPMSDMA, cmd);

    selwin(0, 0, 23, 0, 79);
    closepl();
    bdos(CPMCHN, 0xFF);

    /* only reached if the chain call failed outright */
    openpl();
    frame();
    draw_chrome();
    draw_pane(0);
    draw_pane(1);
    draw_cmdline();
}

/* Full-screen key-binding list, F1. Same take-over-the-screen-then-
 * restore pattern as preview_pcx(). */
void show_help(void)
{
    selwin(0, 0, 23, 0, 79);
    putchar(0x1A);
    fputs("ZWEIFENSTER -- key bindings\r\n\r\n", stdout);
    fputs("F1  Help\r\n", stdout);
    fputs("F2  Goto (drive:user switcher)\r\n", stdout);
    fputs("F3  View highlighted file\r\n", stdout);
    fputs("F4  Move highlighted file to the other pane\r\n", stdout);
    fputs("F5  Copy highlighted file to the other pane\r\n", stdout);
    fputs("F7  Rename highlighted file\r\n", stdout);
    fputs("F8  Delete highlighted file\r\n", stdout);
    fputs("P   Preview highlighted .PCX file\r\n", stdout);
    fputs("E   Execute highlighted .COM\r\n", stdout);
    fputs("P4/P5 or ,/.  Page up/down\r\n", stdout);
    fputs("SPACE  Swap active pane\r\n", stdout);
    fputs("ESC (BREAK)  Quit\r\n", stdout);
    fputs("\r\n-- any key to return --", stdout);
    rawkey();

    erase();
    frame();
    draw_chrome();
    draw_pane(0);
    draw_pane(1);
    draw_cmdline();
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
        case K_PGUP1: case K_PGUP2: case K_PGUP3:
            move_cursor(-VISROWS);
            break;
        case K_PGDN1: case K_PGDN2: case K_PGDN3:
            move_cursor(VISROWS);
            break;
        case K_SWAP:
            active = 1 - active;
            draw_pane(0);
            draw_pane(1);
            break;
        case KF1_N: case KF1_W:
            show_help();
            break;
        case KF2_N: case KF2_W:
        case 'g': case 'G':
            pick_location(active);
            break;
        case KF3_N: case KF3_W:
        case 'v': case 'V':
            view_file(active);
            break;
        case KF7_N: case KF7_W:
        case 'r': case 'R':
            rename_file(active);
            break;
        case KF8_N: case KF8_W:
        case 'd': case 'D':
            delete_file(active);
            break;
        case KF5_N: case KF5_W:
        case 'c': case 'C':
            copy_move_file(active, 0);
            break;
        case KF4_N: case KF4_W:
        case 'm': case 'M':
            copy_move_file(active, 1);
            break;
        case 'p': case 'P':
            preview_pcx(active);
            break;
        case 'e': case 'E':
            exec_file(active);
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
