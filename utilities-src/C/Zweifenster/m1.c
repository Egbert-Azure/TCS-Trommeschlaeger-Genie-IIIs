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

/* M1: HRG frame + one hardcoded text window. No directory reads yet.
 *
 * Window selection is raw ESC F/I/J/K/L, not HOLTE.LIB's window(): window()
 * resets to full-screen/window 0 on return (keycode() in WINDOW.C), which
 * doesn't work for a pane held open across several printf()s.
 *
 * HRG placement below: 640/80 px per column, 450/25 px per row.
 */

#include <stdio.h>
#include <conio.h>
#include <grafik.h>

#define ESC 0x1B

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
    /* title bar rule */
    line(0, 432, 639, 432);

    /* left pane border */
    line(0,   30, 310,  30);
    line(0,  410, 310,  410);
    line(0,   30,   0,  410);
    line(310,  30, 310,  410);

    /* right pane border -- chrome only, empty for M1 */
    line(330,  30, 639,  30);
    line(330, 410, 639, 410);
    line(330,  30, 330,  410);
    line(639,  30, 639,  410);
}

int main(void)
{
    putchar(0x1A);   /* SUB -- clear screen first, no stale banner bleed */
    openpl();
    frame();

    selwin(1, 2, 20, 1, 38);
    putchar(0x1A);   /* SUB -- clear the window */

    printf("ZWEIFENSTER -- M1\r\n");
    printf("HRG chrome + one text window\r\n\r\n");
    printf("C.COM        19456\r\n");
    printf("CGEN.COM     44288\r\n");
    printf("ALIEN.COM     4917\r\n");
    printf("FREMD.COM     1280\r\n");

    getch();

    selwin(0, 0, 23, 0, 79);   /* restore full screen before exit */
    closepl();
    return 0;
}
