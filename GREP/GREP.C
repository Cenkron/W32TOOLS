/* ----------------------------------------------------------------------- *\
|
|									 GREP
|
|								Brian W Johnson
|								   18-Aug-90
|								   27-Dec-92
|								   20-Feb-93
|									6-Nov-93
|									3-Feb-96
|								   17-Aug-97 (Conversion to NT)
|								   14-Sep-97 (Addition of highlighting)
|								   30-Sep-97 (Addition of reverse (-r) option)
|								   31-Oct-97 (Long/short match (-m) modes)
|								   31-Oct-97 (Pattern from stdin or file)
|									4-Jan-98 (Region lines (-R) capability)
|								   14-Aug-00 (Long filename support)
|									4-Aug-10 (Add OR operator support)
|								   15-Sep-10 (Add multi-line pattern file support)
|								   16-Sep-10 (Separate -R [-/+]NN (before/after))
|								   29-Sep-10 (Add ability to mask unmatched text)
|								   29-Sep-10 (Add AND operator support, and AND/OR negation)
|									4-Oct-10 (Add :A#, :O#, :g operator support)
|									6-Oct-10 (Add directed output support)
|								   26-Oct-11 (Add tab metacharacter support)
|								   22-Nov-11 (Add match announcement line)
|								   18-Oct-13 (Add hex code match)
|								    9-Dec-26 (Regex separated from GREP)
|
| Copyright (c) 1985-2026 by J & M Software, Dallas TX - All Rights Reserved"
\* ----------------------------------------------------------------------- */

#include  <windows.h>
#include  <wincon.h>
#include  <stdio.h>
#include  <stdlib.h>
#include  <string.h>
#include  <ctype.h>
#include  <signal.h>
#include  <io.h>

#include  "fWild.h"
#include  "RegexLib.h"

/* ----------------------------------------------------------------------- */

char  *firstdoc [] =
{
"Usage:  grep  [%?acCfhilLmMnpOpPrRsStvwX] [-P path] [-R [-/+]NN] [-s NNN] [-t N]",
"              [%ct N] [-v+] [-w NNN] regexpr  [input_file_list]",
"",
"grep searches one or more files for a given regular expression pattern.",
"",
"    %ca      Print the match announcement line        (toggles, default off)",
"    %cc      Print only a count of matching lines     (toggles, default off)",
"    %cC      Observe upper and lower case             (toggles, default off)",
"    %cf      Print file names                         (toggles, default on )",
"    %ch      Highlight matched fields                 (toggles, default on )",
"    %ci      Indirectly read (possibly wild) pathnames from the input file(s)",
"                                                     (toggles, default off)",
"    %cl      List only the names of files containing a pattern match",
"                                                     (toggles, default off)",
"    %cL      List only the names of files NOT containing a pattern match",
"                                                     (toggles, default off)",
"    %cm      Use longest (shortest) match mode        (toggles, default short)",
"    %cM      Mask out unmatched text                  (toggles, default no masking)",
"    %cn      Precede each line by its line number     (toggles, default off)",
"    %cO <pathname> Write the output to the named file",
"    %cp      Read the regular expression from stdin",
"    %cP <pathname> Read the regular expression from the named file",
"    %cr      Print only NON-matching lines            (toggles, default off)",
"    %cR [-/+]NN Print NN lines before/after match lines  (max 99, default 0)",
"    %cs NNN  Set the matched field text color         (default yellow)",
"    %cS      Print region separators (if -R regioned) (toggles, default off)",
"    %ct N    Set the tab width increment              (default 8)",
"    %cvvv    Print verbose internal information       (cumulative)",
"    %cw NNN  Trim output to NNN columns               (default no limit)",
"    %cX <pathspec> e/X/clude (possibly wild) paths matching pathspec",
"    %cX @<xfile>   e/X/clude files that match pathspec(s) in xfile",
"    %cX-      Disable default file exclusion(s)",
"    %cX+      Show exclusion path(s)",
"    %cX=      Show excluded path(s)",
"",
"Input is from the file list, or standard input.  Output is to standard output.",
"The input file list path names accept the wildcards '?', '*', and '**'.",
"Upper and lower case are ignored by default.  Blank lines never match.",
"The concatenation of regular expressions is a regular expression.",
NULL
};

char  *usagedoc [] =
{
"Copyright (c) 1985-2026 by J & M Software, Dallas TX - All Rights Reserved",
NULL,
};

// ----------------------------------------------------------------------------
// General global definitions
// ----------------------------------------------------------------------------

#define MAX_LINE_LENGTH (16384)			// Maximum input file line length
#define MAX_EXT_PATTERN	 (1024)			// Maximum external pattern expression
#define PATHNAMESIZE	 (1024)			// Size of a pathname buffer

#define PRTFLUSH()						// 32 bit windows needs no flushing

// ----------------------------------------------------------------------------
// Global control flags
// ----------------------------------------------------------------------------

int		announceflag  = 0;		/* TRUE to print announcement line */
int		caseflag	  = 1;		/* TRUE to ignore case (default ON) */
int		cflag		  = 0;		/* TRUE to print match count only */
int		fonly		  = 0;		/* TRUE to list only filenames */
int		fronly		  = 0;		/* TRUE to list only non-match filenames */
int		fflag		  = 1;		/* TRUE to list filenames (default ON) */
int		iflag		  = 0;		/* Read pathnames from stdin */
int		nflag		  = 0;		/* TRUE to list line numbers */
int		rflag		  = 0;		/* TRUE to list non-matching lines */
int		width		  = 0;		/* The trim width */
int		tty_flag	  = 0;		/* TRUE if output is to the console */
int		tab_width	  = 8;		/* The tab width increment */
int		maskflag	  = 0;		/* TRUE to mask out unmatched text */
int		highlightflag = 1;		/* TRUE to enable highlighting (default ON) */
int		HighlightAllowed;		// TRUE if highlighting is allowed
int		shortestmatch = 1;		/* TRUE to use shortest match (default ON) */
int		debug		  = 0;		/* Increment for debug output */

char	pattern[MAX_EXT_PATTERN+1];	/* Pattern, if read from a file */

char   *pPattern = 0;			// Ptr to the pattern buffer

// ----------------------------------------------------------------------------
// File handling
// ----------------------------------------------------------------------------

void	InitializeColors (void);		// Color initialization system
int		SetHighlight (int Flag);		// Set TEXT FIELD highlighted
void	SetHighlightColor (int Color);	// Set highlighted field text color

FILE   *fout;					// The output file, defaults to stdout

char	swch = '-';				// The switch character

char	buffer [BUFSIZ];		// Buffer for stdout

PHP		hp = NULL;				// FWILD instance pointer
PEX		xp = NULL;				// FEX instance pointer

// ----------------------------------------------------------------------------
// Region line buffers
// ----------------------------------------------------------------------------

#define	 MAXREGION		 (99)					// Maximum region buffer count

int		RegionSeparator = FALSE;				// TRUE to print separator lines
int		RegionBefore	= 0;					// Number of match preceding lines
int		RegionAfter		= 0;					// Number of match succeeding lines

int		Remaining;								// Number of remaining lines to show
int		OldestLine;
int		CurrentLine;
char   *pCurrentLine;							// Ptr to the current input line
char   *LineArray [MAXREGION + 1];				// Ptrs to region line buffers

// ----------------------------------------------------------------------------
// Internal function prototypes
// ----------------------------------------------------------------------------

void	 procwild		(char *pp);
void	 process		(FILE *, char *);
void	 printFilename	(char *);
void	 trim			(char *);
BOOL	 linematch		(char *pLine, int PatIndex);
char	*fgetLine			(char *, int, FILE *);
void	 OutputLine		(int lno, BOOL RegionFlag, PCHAR pLine);

/* ----------------------------------------------------------------------- *\
|  Ctrl-c and Ctrl-Break handler
\* ----------------------------------------------------------------------- */
	void
Terminated (
	int signal)

	{
	SetHighlight(FALSE);
	exit(255);
	}

/* ----------------------------------------------------------------------- *\
|  getname () - Get the next pathname
\* ----------------------------------------------------------------------- */
	char *							/* Returns ptr to pathname */
getname (
	FILE *fp)						/* File descriptor pointer */

	{
	int	   ch;							/* Working char */
	char  *p;							/* Pointer into the path name buffer */

static char	 namebuffer [PATHNAMESIZE]; /* The path name buffer */


	p = &namebuffer[0];					/* Point the name buffer */
	namebuffer[0] = '\0';				/* Show the buffer empty */

	while (((ch = fgetc(fp)) != EOF)	/* Skip leading whitespace */
	&&	  (isspace(ch)))
		;

	while ((ch != EOF)					/* Construct the pathname */
	&&	  ( ! isspace(ch)))
		{
		if (p < &namebuffer[PATHNAMESIZE-1])/* Don't overflow the buffer */
			*(p++) = ch;
		ch = fgetc(fp);
		}

	*p = '\0';							/* Terminate the pathname */
	if (namebuffer[0] != '\0')			/* Return only valid path names */
		return (&namebuffer[0]);

	return (NULL);						/* There is no name */
	}

/* ----------------------------------------------------------------------- *\
|  Read the regular expression from the specified file
\* ----------------------------------------------------------------------- */
	void
ReadExpression (
	char  *pFilename)	// Ptr to the path/filename

	{
	FILE  *fp;

	if (pFilename == NULL)
		fp = stdin;
	else if ((fp = fopen(pFilename, "rt")) == NULL)
		{
		fprintf(fout, "Pattern file not found\n");
		usage();
// BWJ	(regexdoc);
		}

	memset(pattern, 0, sizeof(pattern));
	if (fread(pattern, 1, (MAX_EXT_PATTERN), fp) == 0)
		{
		fprintf(fout, "Pattern file read error\n");
		usage();
		}

	if (pFilename != NULL)
		fclose(fp);
	}

/* ----------------------------------------------------------------------- *\
|  Open the named output file
\* ----------------------------------------------------------------------- */
	void
OpenOutputFile (
	char  *pFilename)	// Ptr to the path/filename

	{
	FILE  *fp;

	if ((pFilename == NULL)
	|| ((fp = pfopen(pFilename, "wt")) == NULL))
		{
		printf("Can't open output file \"%s\"\n", pFilename);
		usage();
		}
	else
		fout = fp;	// OK, adopt it as the output file descriptor
	}

/* ----------------------------------------------------------------------- *\
|  Configure the output file as required
\* ----------------------------------------------------------------------- */
	void
ConfigureOutputFile (void)

	{
	tty_flag = ((fout == stdout)  &&  isatty(fileno(stdout)));
	if ( ! tty_flag)
		if (fout != stdout)
			setbuf(fout, buffer);
	}

/* ----------------------------------------------------------------------- *\
|  Initialize the necessary number of region buffers
\* ----------------------------------------------------------------------- */
	void
InitRegionBuffers (void)

	{
	int	 i;

	for (i = 0; (i <= RegionBefore); ++i)		// Build the region buffer array
		{
		if ((LineArray[i] = malloc(MAX_LINE_LENGTH + 4)) == NULL)
			{
			fprintf(fout, "Unable to allocate region buffer\n");
			exit(255);
			}
		}
	}

/* ----------------------------------------------------------------------- *\
|  main () - Program main
\* ----------------------------------------------------------------------- */
	void
main (
	int	   argc,
	char  *argv [])

	{
	int	   option;				/* Option character */
	long   ltemp;				/* optvalue() temporary */
	char  *fnp		= 0;		/* Pointer to filename */
	FILE  *ifp		= 0;		/* Indirect input file descriptor pointer */
	char  *ip		= 0;		/* Indirect input pathname */

static	char   *optstring = "?acCfFhHiIlLmMnNo:O:pP:rR:s:St:T:vVw:W:X:";

	if ((hp = fwOpen()) == NULL)
		exit(1);
	if ((xp = fExcludeOpen()) == NULL)
		exit(1);

	fout	 = stdout;			// The output file defaults to stdout
	swch	 = egetswch();
	optenv	 = getenv("GREP");

	while ((option = getopt(argc, argv, optstring)) != EOF)
		{
		switch (tolower(option))
			{
			case 'a':
				announceflag = !announceflag;
				break;

			case 'c':
				if (option == 'C')
					caseflag = !caseflag;
				else /* (option == 'c') */
					cflag = !cflag;
				break;

			case 'f':
				fflag = !fflag;
				break;

			case 'h':
				highlightflag = !highlightflag;
				break;

			case 'i':
				++iflag;
				break;

			case 'l':
				if (option == 'L')
					fronly = !fronly;
				else /* (option == 'l') */
					fonly = !fonly;
				break;

			case 'm':
				if (option == 'M')
					{
					if ((maskflag = !maskflag) != FALSE);
						highlightflag = 0;		// When masking, default highlighting off
					}
				else /* (option == 'm') */
					shortestmatch = !shortestmatch;
				break;

			case 'n':
				nflag = !nflag;
				break;

			case 'o':
				OpenOutputFile(optarg);
				break;

			case 'p':
				if (option == 'P')
					ReadExpression(optarg);
				else /* (option == 'p') */
					ReadExpression(NULL);
				break;

			case 'r':
				if (option == 'r')
					rflag = !rflag;
				else /* (option == 'R') */
					{
					int RegionType;

					switch (*optarg)
						{
						case '-':  RegionType = -1;	 ++optarg;	break;
						case '+':  RegionType =	 1;	 ++optarg;	break;
						default:   RegionType =	 0;				break;
						}

					if (optvalue(optarg, &ltemp, 0, MAXREGION))
						{
						fprintf(fout, "Region error - %s\n", optvalerror());
						usage();
						}

					if (RegionType	<= 0)
						RegionBefore = (int)(ltemp);

					if (RegionType	>= 0)
						RegionAfter	 = (int)(ltemp);
					}
				break;

			case 's':
				if (option == 's')
					{
					if (optvalue(optarg, &ltemp, 1, 255))
						{
						fprintf(fout, "Color error - %s\n", optvalerror());
						usage();
						}
					SetHighlightColor((int)(ltemp));
					}
				else /* (option == 'S') */
					RegionSeparator = !RegionSeparator;
				break;

			case 't':
				if (optvalue(optarg, &ltemp, 1, 8))
					{
					fprintf(fout, "Tab size error - %s\n", optvalerror());
					usage();
					}
				tab_width = (int)(ltemp);
				break;

			case 'v':
				++debug;
				break;

			case 'w':
				if (optvalue(optarg, &ltemp, 1, MAX_LINE_LENGTH))
					{
					fprintf(fout, "Width error - %s\n", optvalerror());
					usage();
					}
				width = (int)(ltemp);
				break;

			case 'x':
				if (option == 'x')
					usage();

				if      (optarg[0] == '-')
					fExcludeDefEnable(xp, FALSE);	// Disable default file exclusion(s)
				else if (optarg[0] == '+')
					fExcludeShowConf(xp, TRUE);		// Enable stdout of exclusion(s)
				else if (optarg[0] == '=')
					fExcludeShowExcl(xp, TRUE);		// Enable stdout of excluded path(s)
				else if (fExclude(xp, optarg))
					{
					printf("Exclusion string fault: \"%s\"\n", optarg);
					usage();
					}
				break;

			case '?':
				help();
				
			default:
				usage();
			}
		}

	ConfigureOutputFile();				// Handle file buffering and tty_flag
	InitRegionBuffers();				// Allocate the Region buffers

	if (pattern[0] != '\0')				// Process the expression pattern
		pPattern = pattern;				// ...from a pattern file
	else if (optind < argc)
		pPattern = argv[optind++];		// ...from the command line
	else
		{
		fprintf(fout, "Grep pattern missing\n");
		usage();
		}

	if (tty_flag)
		{
		InitializeColors();
		signal(SIGINT, Terminated);
		signal(SIGBREAK, Terminated);
		}
	HighlightAllowed = tty_flag;
	

	if (fronly)
		{
		fflag = FALSE;
		fonly = TRUE;
		}
	
	if (announceflag)
		fprintf(fout, "--- Matching \"%s\" ---\n", pPattern);

	// Configure RegexLib

	RegexInit(fout, debug, caseflag, shortestmatch, TRUE);
	RegexCompile(pPattern);

	if (optind >= argc)			/* check for input from stdin */
		{
		if (iflag)
			{
			while ((fnp = getname(stdin)) != NULL)
				procwild(fnp);
			}
		else
			{
			fflag = FALSE;
			process(stdin, "<stdin>");
			}
		}
	else		/* taking pathnames from the command line list */
		{
		while (optind < argc)
			{
			fnp = argv[optind++];
			if (iflag)
				{
				if (isWild(fnp))
					fprintf(fout, "Indirect file can't be wild: %s\n", fnp);
				else if (ifp = fopen(fnp, "r"))
					{
					while ((ip = getname(ifp)) != NULL)
						procwild(ip);
					fclose(ifp);
					}
				else
					fprintf(fout, "Unable to open indirect file: %s\n", fnp);
				}
			else
				procwild(fnp);
			}
		}

	if (tty_flag)
		SetHighlight(FALSE);

	if (fout != stdout)
		fclose(fout);

	xp = fExcludeClose(xp);				// Close the Exclusion instance
	hp = fwClose(hp);					// Close the fWild instance
	exit(0);
	}

/* ----------------------------------------------------------------------- *\
|  procwild () - Process the (possibly wild) pathname
\* ----------------------------------------------------------------------- */
	void
procwild (
	char  *pp)					/* Pointer to pathname specifier */

	{
	FILE  *fp;					/* Input file descriptor */
	char  *fnp;					/* The translated file name */
	int	   smode = FW_FILE;		/* File search mode attributes */



	if (fwInit(hp, pp, smode) != FWERR_NONE)	// Process the pattern
		fwInitError(pp);
	fExcludeConnect(xp, hp);					// Connect the exclusion instance
	if ((fnp = fWild(hp)) == NULL)
		{
		cantopen(pp);
		}
	else
		{
		do	{							/* Process one filespec */
			if (fp = fopen(fnp, "r"))
				{
				process(fp, fnp);
				fclose(fp);
				}
			else
				cantopen(fnp);
			} while ((fnp = fWild(hp)));
		}
	}

/* ----------------------------------------------------------------------- *\
|  process () - Process one file
\* ----------------------------------------------------------------------- */
	void
process (				/* Scan the file for the patterns in PatBuff[][] */
	FILE  *fp,			/* File to process */
	char  *fnp)			/* Path/file name (for -f option) */

	{
	int		lno = 0;
	int		count = 0;
	int		matched;
	BOOL	Showit;
	BOOL	Shown = 0;

	Remaining	 = -1;
	OldestLine	 = CurrentLine = 0;
	pCurrentLine = LineArray[CurrentLine];
	while (fgetLine(pCurrentLine, MAX_LINE_LENGTH, fp))
		{
		++lno;
		Showit = FALSE;
		matched = RegexMatch(pCurrentLine);
		if ((matched && !rflag)	 ||	 ((!matched) && rflag))
			{
			++count;
			if (!cflag)
				{
				if (fflag && fnp)
					{
					printFilename(fnp);
					fnp = NULL;
					}
				Showit = (! fonly);
				}
			}

		if (Showit)
			{
			while (OldestLine != CurrentLine)			// Flush the region buffer
				{
				int	 Delta = (CurrentLine - OldestLine);

				if (Delta < 0)
					Delta += (RegionBefore + 1);

				if (Shown == 0)							// Check if region separator needed
					Shown = 1;
				else if (RegionSeparator  &&  (Delta == RegionBefore))
					OutputLine(-1, TRUE, "--------");

				OutputLine((lno - Delta), TRUE, LineArray[OldestLine]);
				if (++OldestLine > RegionBefore)		// Advance oldest that we just showed
					OldestLine = 0;
				}

			OutputLine(lno, FALSE, pCurrentLine);		// Show the current (matched) line

			Remaining = RegionAfter;					// Establish any needed remaining count
			}
		else if (Remaining > 0)							// Only show (unmatched) if remaining not zero
			{
			Showit = TRUE;
			OutputLine(lno, TRUE, pCurrentLine);		// Show the region line
			--Remaining;
			}

		if (RegionBefore > 0)							// If regioning before...
			{
			if (++CurrentLine > RegionBefore)			// Advance current to the next line
				CurrentLine = 0;

			if (Showit)									// If line was shown, make it stay empty
				OldestLine = CurrentLine;

			else if ((OldestLine == CurrentLine)		// Else if overflow, push oldest to the next line
			&&	(++OldestLine > RegionBefore))
				OldestLine = 0;

			pCurrentLine = LineArray[CurrentLine];		// Also advance the line buffer pointer
			}
		}

	if (fronly && (count == 0) && (fnp != NULL))
		printFilename(fnp);

	if (cflag)
		{
		if (fflag && (fnp != NULL))
			printFilename(fnp);
		fprintf(fout, "%d\n", count);
		PRTFLUSH();
		}
	}

/* ----------------------------------------------------------------------- *\
|  OutputLine () - Output a line that is matched, or is region included
\* ----------------------------------------------------------------------- */
	void
OutputLine (
	int		Line,				// The line number
	BOOL	RegionFlag,			// TRUE if it is a region line
	PCHAR  pLine)				// Ptr to the line buffer

	{
	int	 Highlighted = FALSE;	// TRUE while in a highlighted string

	if (nflag  &&  (Line > 0))
		fprintf(fout, "%7d:", Line);

	trim(pLine);
	if (RegionFlag)
		fputs(pLine, fout);		// Just output the entire line

	else						// Output with highlighted/masked regions
		{
		char	ch;
		int		Highlight;
		int		Column    = 0;
		int		lineIndex = 0;

		char  *pIntoLine = pLine;		// Process every printable character of the line
		while ((ch = *pIntoLine) != '\0')
			{
			Highlight = FALSE;

			int matchCount = RegexMatchCount();
			if (matchCount > 0)
				{
				int matchIndex = 0;
				do  {
					int matchStart, matchLength;
					if (RegexMatchData(matchIndex, &matchStart, &matchLength) < 0)
						break;	// Invalid index
						
					if ((lineIndex >= matchStart)  && (lineIndex < (matchStart + matchLength)))
						{
						Highlight = TRUE;
						break;
						}
					} while (++matchIndex < matchCount);
				}

			if ((HighlightAllowed)
			&& (Highlighted != Highlight))
				Highlighted	 = SetHighlight(Highlight);

			if (ch == '\t')
				{
				if (Highlighted)
					fputc(0x7F, fout);
				else
					fputc(' ', fout);

				while ((++Column % tab_width) != 0)
					fputc(' ', fout);
				}

			else if ((! maskflag)  ||  Highlighted)
				{
				fputc(ch, fout);	// Output the character when not masking (highlighted or maskflag is FALSE)
				++Column;
				}

			else					// Output a blank when masking (maskflag TRUE and not in a match phrase)
				{
				fputc(' ', fout);
				++Column;
				}

			++lineIndex;
			++pIntoLine;
			}
		}

	if (Highlighted)
		SetHighlight(FALSE);
	fputc('\n', fout);
	PRTFLUSH();
	}

/* ----------------------------------------------------------------------- *\
|  file () - Print the file name when requested
\* ----------------------------------------------------------------------- */
	void
printFilename (				/* Print the file identification */
	char  *fnp)				/* Path/file name (for -f option) */

	{
	if (fonly || fronly)
		fprintf(fout, "%s\n", fnp);
	else
		fprintf(fout, "\nFile %s\n\n", fnp);
	PRTFLUSH();
	}

/* ----------------------------------------------------------------------- *\
|  trim () - Trim the output lines to a maximum length
\* ----------------------------------------------------------------------- */
	void
trim (						/* Trim the output line to 80 columns */
	char  *s)				/* Pointer to the string */

	{
	int	 col = 0;

	if (width == 0)
		return;

	if (nflag)					/* Allow for line numbers */
		col = 8;
	while (*s)
		{
		if (*s == '\t')			/* Handle tabs */
			{
			col = (col + 8) & ~7;
			}
		else
			++col;

		if (col >= width)
			{
			*s = '\0';
			return;
			}
		++s;
		}
	}

/* ----------------------------------------------------------------------- *\
|  fgetLine () - Read and prepare one line of an input file
\* ----------------------------------------------------------------------- */
	char *
fgetLine (
	char  *buf,
	int	   len,
	FILE  *fp)

	{
	char *p;
	char *q;

	if (p = fgets(buf, len, fp))
		{
		q = buf + strlen(buf) - 1;		/* Remove final newline, if any */
		if (*q == '\n')
			*q = '\0';
		}
	return (p);
	}

/* ----------------------------------------------------------------------- *\
|  Highlight subsystem - 32 bit
\* ----------------------------------------------------------------------- */

static	HANDLE	hConsole;				/* The stdout console handle */
static	WORD	HiLite;					/* The highlighted color value */
static	WORD	LoLite;					/* The unhighlighted color value */

/* ----------------------------------------------------------------------- *\
|  InitializeColors () - Set the highlight color
\* ----------------------------------------------------------------------- */
	void
InitializeColors (void)

	{
	if (tty_flag)
		{
		CONSOLE_SCREEN_BUFFER_INFO	ScreenInfo;		/* Current screen buffer info */

		hConsole = GetStdHandle(STD_OUTPUT_HANDLE);

		GetConsoleScreenBufferInfo(hConsole, &ScreenInfo);
		LoLite = ScreenInfo.wAttributes;

//		if (debug)
//			fprintf(fout, "Screen Colors: %04X\n", LoLite);

		if (HiLite == 0)
			HiLite = (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);

#if 0	// FOR SOME REASON THE BACKGROUND COLOR ISN'T AVAILABLE HERE
		if (LoLite & (BACKGROUND_RED | BACKGROUND_GREEN | BACKGROUND_BLUE))
			HiLite = (FOREGROUND_RED | FOREGROUND_INTENSITY);
		else
			HiLite = (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
//			HiLite = 0xAC;
//			HiLite = (BACKGROUND_RED | BACKGROUND_GREEN | BACKGROUND_BLUE);
//			HiLite = (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY | BACKGROUND_BLUE);
//			HiLite = (FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
#endif
		}
	}

/* ----------------------------------------------------------------------- *\
|  SetHighlightColor () - Set the highlight color
\* ----------------------------------------------------------------------- */
	void
SetHighlightColor (
	int	 Color)

	{
	HiLite = Color;
	}

/* ----------------------------------------------------------------------- *\
|  SetHighlight () - Set highlight active/inactive
\* ----------------------------------------------------------------------- */
	int
SetHighlight (
	int	 Highlight)

	{
	if (HighlightAllowed  &&  highlightflag)
		SetConsoleTextAttribute(hConsole, (WORD)(Highlight ? HiLite : LoLite));
	return (Highlight);
	}

/* ----------------------------------------------------------------------- *\
|  help ()
\* ----------------------------------------------------------------------- */
	void
help (void)

	{
	docprint(&firstdoc[0]);
	RegexHelp();
	docprint(&usagedoc[0]);
	exit(0);
	}

/* ----------------------------------------------------------------------- *\
|  usage ()
\* ----------------------------------------------------------------------- */
	void
usage (void)

	{
	docprint(&firstdoc[0]);
	putchar('\n');

//	RegexHelp();
	docprint(&usagedoc[0]);
	exit(2);
	}

/* --------------------------------- EOF --------------------------------- */
