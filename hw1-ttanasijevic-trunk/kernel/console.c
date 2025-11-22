// Console input and output.
// Input is from the keyboard or serial port.
// Output is written to the screen and serial port.

#include "types.h"
#include "defs.h"
#include "traps.h"
#include "spinlock.h"
#include "file.h"
#include "memlayout.h"
#include "proc.h"
#include "x86.h"
#include "printf.h"

#include <stdarg.h>

static void consputc(int);

static int panicked = 0;

static struct {
	struct spinlock lock;
	int locking;
} cons;

// Print to the console. only understands %d, %x, %p, %s.
void
cprintf(char *fmt, ...)
{
	int locking;
	va_list args;

	locking = cons.locking;
	if(locking)
		acquire(&cons.lock);

	if (fmt == 0)
		panic("null fmt");

	va_start(args, fmt);

	fnvprintf(consputc, fmt, args);

	va_end(args);

	if(locking)
		release(&cons.lock);
}

void
panic(char *s)
{
	int i;
	uint pcs[10];

	cli();
	cons.locking = 0;
	// use lapiccpunum so that we can call panic from mycpu()
	cprintf("lapicid %d: panic: ", lapicid());
	cprintf(s);
	cprintf("\n");
	getcallerpcs(&s, pcs);
	for(i=0; i<10; i++)
		cprintf(" %p", pcs[i]);
	panicked = 1; // freeze other CPU
	for(;;)
		;
}

#define BACKSPACE 0x100
#define CRTPORT 0x3d4
static ushort *crt = (ushort*)P2V(0xb8000);  // CGA memory
ushort backupCrt[2000];
ushort bojaKonzole = 0x0700;

void pozicijaKursora(int *red, int *kol) {
    int pos;
    outb(CRTPORT, 14);
    pos = inb(CRTPORT+1) << 8;
    outb(CRTPORT, 15);
    pos |= inb(CRTPORT+1);

    *red = pos / 80;
    *kol = pos % 80;
}

				
static void
cgaputc(int c)
{
	int pos;

	// Cursor position: col + 80*row.
	outb(CRTPORT, 14);
	pos = inb(CRTPORT+1) << 8;
	outb(CRTPORT, 15);
	pos |= inb(CRTPORT+1);

	if(c == '\n')
		pos += 80 - pos%80;
	else if(c == BACKSPACE){
		if(pos > 0) --pos;
	} else
		crt[pos++] = (c&0xff) | bojaKonzole;  // black on white

	if(pos < 0 || pos > 25*80)
		panic("pos under/overflow");

	if((pos/80) >= 24){  // Scroll up.
		memmove(crt, crt+80, sizeof(crt[0])*23*80);
		pos -= 80;
		memset(crt+pos, 0, sizeof(crt[0])*(24*80 - pos));
		for(int i = 0; i < 25 * 80; i++) {
			char ch = crt[i] & 0x00FF;
			crt[i] = bojaKonzole | ch;
		}
	}

	outb(CRTPORT, 14);
	outb(CRTPORT+1, pos>>8);
	outb(CRTPORT, 15);
	outb(CRTPORT+1, pos);
	crt[pos] = ' ' | bojaKonzole;
}

void
consputc(int c)
{
	if(panicked){
		cli();
		for(;;)
			;
	}

	if(c == BACKSPACE){
		uartputc('\b'); uartputc(' '); uartputc('\b');
	} else
		uartputc(c);
	cgaputc(c);
}

#define INPUT_BUF 128
struct {
	char buf[INPUT_BUF];
	uint r;  // Read index
	uint w;  // Write index
	uint e;  // Edit index
} input;

#define C(x)  ((x)-'@')  // Control-x

char pocetak[12] = {'-', '-', '-', '-', '-', '-', '-', '-', '-', '-', '-','\0'};
char kraj[12] = {'-', '-', '-', '-', '-', '-', '-', '-', '-', '-', '-','\0'};

char niz1[12] = {'|', ' ','l', 'g', 'r', ' ', 'b', 'l', 'k',' ','|', '\0'};
char niz2[12] = {'|', ' ','m', 'g', 't', ' ', 'W', 'H', 'T',' ','|',  '\0'};
char niz3[12] = {'|', ' ','r', 'e', 'd', ' ', 'C', 'Y', 'N',' ','|',  '\0'};
char niz4[12] = {'|', ' ','W', 'H', 'T', ' ', 'Y', 'W', 'L',' ','|',  '\0'};
char nizCons[801];
char console[2000];
int red = 0;
int tableMode = 0;
int tabelaStartPos = 0;

void tabela() {
    int cursorRed, cursorKol;
    pozicijaKursora(&cursorRed, &cursorKol);

    
    if (cursorKol + 13 <= 80)
		cursorKol++;
    else if (cursorKol >= 13)
		cursorKol -= 13;

	if (cursorRed >= 4)
		cursorRed -= 4;
	else
	cursorRed = 0;
	

    tabelaStartPos = cursorRed * 80 + cursorKol;

    
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 11; j++) {
            crt[tabelaStartPos + i * 80 + j] = 0x0f00 | ' ';
        }
    }

    
    char *nizovi[4] = {niz1, niz2, niz3, niz4};

    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 11; j++) {
            crt[tabelaStartPos + i * 80 + j] = 0x0f00 | nizovi[i][j];
        }
    }
}

void osveziPozadinuKonzoleZaRed(int red) {
    ushort aktivna = 0x2000; 
    ushort neaktivna = 0x0f00; 
    char *nizovi[4] = {niz1, niz2, niz3, niz4};
 
    switch(red){
        case 0: bojaKonzole = 0x8000; break;
        case 1: bojaKonzole = 0x1F00; break;
        case 2: bojaKonzole = 0x4E00; break;
        case 3: bojaKonzole = 0xF600; break;
        default:bojaKonzole = 0x0700; break;
    }

    for(int i = 0; i < 25 * 80; i++) {
        char ch = crt[i] & 0x00FF;
        crt[i] = bojaKonzole | ch;
    }

	if(tableMode){
	for (int i = 0; i < 4; i++) {
        ushort boja = (i == red) ? aktivna : neaktivna;
        for (int j = 0; j < 11; j++) {
            crt[tabelaStartPos + i * 80 + j] = boja | nizovi[i][j];
        }
    }
	}
}


void
consoleintr(int (*getc)(void))
{
	int c, doprocdump = 0;
	extern int altPressed;
	extern int tableMode;

	acquire(&cons.lock);
	while((c = getc()) >= 0){
		if((c == 't' || c == 'T') && altPressed && !tableMode){
			tableMode = 1;
			for(int i = 0; i < 25*80; i++)
				backupCrt[i] = crt[i];
			tabela();
			osveziPozadinuKonzoleZaRed(red);
			continue;
		}
		
		if(tableMode){
			if(c == 'w' || c == 'w'){
				red = (red - 1 + 4) % 4;
				osveziPozadinuKonzoleZaRed(red);
			} else if(c == 's' || c == 'S'){
				red = (red + 1) % 4;
				osveziPozadinuKonzoleZaRed(red);
			} else if((c == '\n') || (altPressed && (c == 't' || c == 'T'))){
        		tableMode = 0;
        		for(int i = 0; i < 25*80; i++)
          		  crt[i] = backupCrt[i];
				osveziPozadinuKonzoleZaRed(red);
			}
			continue;
		}

		switch(c){
		case C('P'):  // Process listing.
			// procdump() locks cons.lock indirectly; invoke later
			doprocdump = 1;
			break;
		case C('U'):  // Kill line.
			while(input.e != input.w &&
			      input.buf[(input.e-1) % INPUT_BUF] != '\n'){
				input.e--;
				consputc(BACKSPACE);
			}
			break;
		case C('H'): case '\x7f':  // Backspace
			if(input.e != input.w){
				input.e--;
				consputc(BACKSPACE);
			}
			break;
		default:
			if(c != 0 && input.e-input.r < INPUT_BUF){
				c = (c == '\r') ? '\n' : c;
				input.buf[input.e++ % INPUT_BUF] = c;
				consputc(c);
				if(c == '\n' || c == C('D') || input.e == input.r+INPUT_BUF){
					input.w = input.e;
					wakeup(&input.r);
				}
			}
			break;
		}
	}

	release(&cons.lock);
	if(doprocdump) {
		procdump();  // now call procdump() wo. cons.lock held
	}
}

int
consoleread(struct inode *ip, char *dst, int n)
{
	uint target;
	int c;

	iunlock(ip);
	target = n;
	acquire(&cons.lock);
	while(n > 0){
		while(input.r == input.w){
			if(myproc()->killed){
				release(&cons.lock);
				ilock(ip);
				return -1;
			}
			sleep(&input.r, &cons.lock);
		}
		c = input.buf[input.r++ % INPUT_BUF];
		if(c == C('D')){  // EOF
			if(n < target){
				// Save ^D for next time, to make sure
				// caller gets a 0-byte result.
				input.r--;
			}
			break;
		}
		*dst++ = c;
		--n;
		if(c == '\n')
			break;
	}
	release(&cons.lock);
	ilock(ip);

	return target - n;
}

int
consolewrite(struct inode *ip, char *buf, int n)
{
	int i;

	iunlock(ip);
	acquire(&cons.lock);
	for(i = 0; i < n; i++)
		consputc(buf[i] & 0xff);
	release(&cons.lock);
	ilock(ip);

	return n;
}

void
consoleinit(void)
{
	initlock(&cons.lock, "console");

	devsw[CONSOLE].write = consolewrite;
	devsw[CONSOLE].read = consoleread;
	cons.locking = 1;

	ioapicenable(IRQ_KBD, 0);
}