/* ----------------------------------------------------------------------- *\
|										  SED
|
|									16-Mar-93  msm  original
|								     9-Dec-26 (Regex imported from GREP)
|									18-Dec-26 (added -o option)
|
\* ----------------------------------------------------------------------- */

#include  <stdio.h>
#include  <io.h>
#include  <stdlib.h>
#include  <string.h>
#include  <ctype.h>

#include  "fWild.h"
#include  "regexlib.h"

/* ----------------------------------------------------------------------- */
	char *
firstdoc [] =
    {
    "Usage:  SED  [-?cdefgkno:O:rsvX]  [@]search-expr  replacement  [input_file_list]",
    "",
    "SED (stream editor) replaces a given text pattern in one or more files.",
    "",
    "-c      Observe case in patterns, else ignore case (toggles, default ignore)",
    "-d      Write ouput files in DOS, else UNIX format (toggles, default UNIX)",
    "-e      Only convert line endings                  (toggles, default off)",
    "-f      Don't print file names                     (toggles, default print)",
    "-g      Not global - replace only first occurrence in each line",
    "-k      Keep backup (input.bak) file               (toggles, default off)",
    "-n n    Process only nth occurrence, else all      (default ALL)",
	"-o <pathspec> Write output file(s) to pathspec     (default update in place)",
    "-r      SED a readonly file",
    "-s      Find shortest matches                      (toggles, default: shortest)",
    "-vv     Print verbose internal information",
	"-X <pathspec> e/X/clude (possibly wild) files matching pathspec",
	"-X @<xfile>   e/X/clude files that match pathspec(s) in xfile",
	"-X-       Disable default file exclusion(s)",
	"-X+       Show exclusion path(s)",
    "",
    "Input is from the file list.  Output replaces input.",
    "The input file list path names accept the wildcards '?', '*', and '**'.",
    "",
    "If the search-expression is preceeded by the character @, then the",
    "expression is taken to be the name of a file containing a regular",
    "expression.",
    "The concatenation of regular expressions is a regular expression.",
	NULL
    };

	char *
usagedoc [] =
	{
    "",
    "Version 2.0 Copyright (c) 1996-2026, J & M Software, Dallas TX - All Rights Reserved",
    NULL
    };

/* ----------------------------------------------------------------------- */

#define LMAX	(1024)	// Maximum length of line

static int		cflag	= 1;	// TRUE to ignore case (default ON)
static int		dflag	= 0;	// Output in DOS format, else unix format
static int		eflag	= 0;	// Only convert line endings; don't edit
static int		fflag	= 1;	// Report the filename to the console
static int		gflag	= 1;	// Replace all (1) or first (0) instance per line
static int		kflag	= 0;	// Keep backup file
static int		rflag	= 0;	// SED a readonly file
static int		sflag	= 1;	// Use shortest match, else longest

static int		instance = 0;	// Replacement instance, zero implies ALL

static int		dstSpec  = 0;	// Destination pathspec specified, default no
static int		fileCnt  = 0;	// Number of files to process
static int		smode	= FW_FILE;		// File search mode attributes
static int		debug	= 0;	// Increment for debug output

static char	*pszReplacement = NULL;	// Ptr to replacement string

static PHP		hp = NULL;		// FWILD instance pointer
static PEX		xp = NULL;		// FEX   instance pointer

static char		src [MAX_PATH];	// src file/pathspec to filepair()
static char		dst [MAX_PATH];	// dst file/pathspec to filepair()

/* ----------------------------------------------------------------------- */

void    process1        (char *);
void    process2        (char *, char *);
void	PairPath		(PHP, char *, char *);
void	SinglePath		(PHP, char *);
void    SED             (char *, FILE *, FILE *);
char   *MakeBakName     (char *fnp);
int		EnsureWritable  (int, char *fnp);
void	SetReadOnly		(char *fnp);
void	Replace			(int, char *, char *);
char   *fgetss			(char  *, int, FILE *);

/* ----------------------------------------------------------------------- */

/* ----------------------------------------------------------------------- *\
|  Program main
\* ----------------------------------------------------------------------- */
    void
main (
    int    argc,
    char  *argv [])

    {
static char	   *optstring = "?cCdDeEfFgGkKn:N:o:O:rRsSvVX:";

	char   *ap;						// Argument pointer
	char   *fnp = NULL;				// Input file name pointer
	int		option;					// Option character
	char   *pszPattern = NULL;		// Pointer to regular expression
	long   ltemp;					// Used for optvalue()


	if ((hp = fwOpen()) == NULL)
		exit(1);
	if ((xp = fExcludeOpen()) == NULL)
		exit(1);

    optenv = getenv("SED");

    while ((option = getopt(argc, argv, optstring)) != EOF)
        {
        switch (tolower(option))
            {
            case 'c':           cflag = !cflag;         break;
            case 'd':           dflag = !dflag;         break;
            case 'e':           eflag = !eflag;         break;
            case 'f':           fflag = !fflag;         break;
            case 'g':           gflag = !gflag;         break;
            case 'k':           kflag = !kflag;         break;
            case 'r':			rflag = !rflag;			break;
            case 's':           sflag = !sflag;			break;
            case 'v':           ++debug;                break;

            case 'n':			// Process only nth occurrence
				if (optvalue(optarg, &ltemp, 1, 100))
					{
					printf("Occurrence parm error - %s\n", optvalerror());
					usage();
					}
				instance = (int)(ltemp);
				break;

            case 'o':			// Specify output location
				pathCopy(dst, optarg, MAX_COPY);
				dstSpec = 1;

				if ((! isPhysical(dst))
				||  (fwValid(dst) != FWERR_NONE))
					fatalerr("Invalid destination file/path specification");

				if (isWild(dst))
					fatalerr("Destination cannot be wild");
				break;
			
            case 'x':
				if (option == 'x')
					usage();

				if (optarg[0] == '-')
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

	if (! eflag)	// Don't need patterns for only Line end conversion
		{
		if (optind >= argc)
			{
			printf("Search pattern missing\n");
			usage();
			}
		else
			{
			pszPattern = argv[optind++];
			if (cflag)
				strlwr(pszPattern);
        
			if (debug >= 2)
				fprintf(stderr, "Pattern: '%s'\n", pszPattern);
			}

		// Configure the RegexLib

		RegexInit(stdout, debug, cflag, sflag, FALSE);
		RegexCompile(pszPattern);

		if (optind >= argc)
			{
			printf("Replace content missing\n");
			usage();
			}
		else
			{
			pszReplacement = argv[optind++];
			}
		}

	fileCnt = (argc - optind);	// Number of filespecs provided
    if (fileCnt == 0)
		fatalerr("At least one filespec is required");

	if (eflag  &&  dstSpec)
		fatalerr("Line ends conversion can only be done in place");

	// if src is a single existing file, and dst is specified,
	// amd dst could be a valid filename after copying,
	// then treat it as a file copy with rename to the dst name

	if (fileCnt >= 1)
		pathCopy(src, argv[optind], MAX_COPY);

	// If copying to a specified destination path, must not be an existing file

	if (dstSpec  &&  (fnchkfil(dst) != FWERR_NONE))
		fatalerr("Destination directory cannot be an existing file");

	while (optind < argc)
		{
		ap = argv[optind++];

		if (dstSpec)
			PairPath(hp, ap, dst);
		else
			SinglePath(hp, ap);

		if (debug >= 1)
			printf("\n");
		} while ((fnp = fWild(hp)));

	xp = fExcludeClose(xp);					// Close the Exclusion instance
	hp = fwClose(hp);						// Close the fWild instance
    exit(0);
	}
	
/* ----------------------------------------------------------------------- */
// SinglePath ()
/* ----------------------------------------------------------------------- */
	void
SinglePath (
	PHP   hp,
	char *pSrcPath)			// Pointer to the pathname1 string

	{	
	char *fnp;				// Pointer to the pathname1 match string
	if (debug >= 3)
printf("FP srcp: \"%s\"\n", pSrcPath);

	if (fwInit(hp, pSrcPath, smode) != FWERR_NONE)	// Process the input list
		fwInitError(pSrcPath);
	fExcludeConnect(xp, hp);					// Connect the exclusion instance
	if ((fnp = fWild(hp)) == NULL)
		{
		cantopen(pSrcPath);
		}
	else
		{
		do  {                           		// Process one filespec
			if (debug >= 1)
				printf("File:   %s\n",fnp);
			if (debug < 4)
				process1(fnp);
			} while ((fnp = fWild(hp)) != NULL);
		}

	if (debug)
{
printf("done\n");
fflush(stdout);
}
	}

/* ----------------------------------------------------------------------- */
// PairPath () - |  Edit files to new files
/* ----------------------------------------------------------------------- */
	void
PairPath (					// Process the pathname pairs
	PHP   hp,
	char *pSrcPath,			// Pointer to the pathname1 string
	char *pDstPath)			// Pointer to the pathname2 string

	{
	int   CatIndex;			// Concatenation index of the path
	int   TermIndex;		// Termination index of the path (not used here)
	char *pSrcName;         // Pointer to the path1 filename
	char *pDstName;         // Pointer to the path2 filename
static char DstName [MAX_PATH];	// Constructed path2 filename

	if (debug >= 3)
{	
printf("FP srcp: \"%s\"\n", pSrcPath);
printf("FP dstp: \"%s\"\n", pDstPath);
}

	if (fnParse(pSrcPath, &CatIndex, &TermIndex) < 0)	/* Set pointer to construct path2 */
		fatalerr("src pathspec error");

	if (fwInit(hp, pSrcPath, smode) != FWERR_NONE)	// Process the src pattern
		fwInitError(pSrcPath);
	fExcludeConnect(xp, hp);						// Connect the exclusion instance

	if ((pSrcName = fWild(hp)) == NULL)				// Process files
		cantopen(pSrcPath);							// No files match the path

	else
		{
		fnreduce(pDstPath);

		do	{			/* Process all srcPath files */

			// pDstPath is the dst path, where the file(s) will be written

			if (debug >= 3)
{
printf("-pSrcPath  \"%s\"\n", pSrcPath);
printf("-pDstPath  \"%s\"\n", pDstPath);
printf("-pSrcName  \"%s\"\n", pSrcName);
printf("-CatIndex  [%d]  \"%s\"\n", CatIndex, (pSrcName + CatIndex));
}
			pDstName = DstName;					// Construct the destination name
			if ((_fncatpth(pDstName, pDstPath, (pSrcName + CatIndex))) != 0)
				fatalerr("dst pathspec error");
			if (debug > 3)
				{
printf("-pDstName  \"%s\"\n", pDstName);
				}

			if ( !_fnGetPath(pDstName)  ||  (fnMakePath() != 0))
				fatalerr("Can't build destination path");

			if (debug >= 3)
{	
printf("FP1 srcn: \"%s\"\n", pSrcName);
printf("FP1 dstn: \"%s\"\n", pDstName);
fflush(stdout);
}
			if (pnOverlap(pSrcName, pDstName))
				fatalerr("Source, destination overlap");

			if (debug < 4)
				process2(pSrcName, pDstName);
			} while ((pSrcName = fWild(hp)) != NULL);

		if (debug)
{
printf("done\n");
fflush(stdout);
}
		}
	}

/* ----------------------------------------------------------------------- *\
|  Edit file in place, possibly leaving a *.BAK file behind
\* ----------------------------------------------------------------------- */
    void
process1 (
	char *fnp)

    {
    FILE *      fpIn    = NULL;
    FILE *      fpOut   = NULL;
    char *      fnpBak  = NULL;

	char *wmode  = (dflag ? "w" : "wb");
	int   wasRO  = -1;				// Assume error

    if ((fnpBak=MakeBakName(fnp)) == NULL)
        fatalerr("Can't make bak name\n");

	if ((wasRO = EnsureWritable(TRUE, fnp)) < 0)	// Ensure input file is writable
        fatalerr("Can't check/open input file\n");

	EnsureWritable(FALSE, fnpBak);
	unlink(fnpBak);				// (delete backup file, if any)

	if (rename(fnp, fnpBak) != 0)
		fatalerr("Can't rename input to bak\n");

    if ((fpIn = fopen(fnpBak, "r")) == NULL)
        fatalerr("Can't open backup (bak) file\n");

    if ((fpOut = fopen(fnp, wmode)) == NULL)
        fatalerr("Can't open output file\n");

    SED(fnp, fpIn, fpOut);

    fclose(fpIn);
    fclose(fpOut);

	if (wasRO)
		SetReadOnly (fnp);	// Restore readonly attribute

    if ( ! kflag   &&   (unlink(fnpBak) != 0) )
        fatalerr("Can't delete backup (bak) file\n");
    }

/* ----------------------------------------------------------------------- *\
|  Edit file to new file, possibly in a specified directory
\* ----------------------------------------------------------------------- */
    void
process2 (
	char *fnpIn,
	char *fnpOut)

    {
    FILE *fpIn    = NULL;
    FILE *fpOut   = NULL;

	char *wmode  = (dflag ? "w" : "wb");
	int   wasRO  = -1;				// Assume error


    if ((fpIn = fopen(fnpIn, "r")) == NULL)
        fatalerr("Can't open input file\n");

	if ((wasRO = EnsureWritable(TRUE, fnpOut)) < 0)	// Ensure output file is writable
        fatalerr("Can't check/open output file\n");

    if ((fpOut = fopen(fnpOut, wmode)) == NULL)
        fatalerr("Can't open output file\n");

    SED(fnpIn, fpIn, fpOut);

    fclose(fpIn);
    fclose(fpOut);

	if (wasRO)
		SetReadOnly (fnpOut);	// Restore readonly attribute
    }

/* ----------------------------------------------------------------------- */

/* ----------------------------------------------------------------------- */
	void
SED (						// Scan the file for the pattern
	char  *fnp,				// Path/file name (for -f option)
	FILE  *fpIn,			// Input File to process from
	FILE  *fpOut)			// Output File to process to

	{
static char	lineIn      [LMAX];	// Line buffer for input
static char	lineInMatch [LMAX];	// Line buffer for match (lower case)
static char	lineOut     [LMAX];	// Line buffer for output

	int MatchCount = 0;

	while (fgetss(lineIn, sizeof(lineIn), fpIn))
		{
		if (debug >= 3)
			printf("INPUT:  %s\n", lineIn);

		if (eflag)
			{
			fprintf(fpOut, "%s\n", lineIn);			// Line unchanged
			}
		else // Processing match machinery
			{
			strcpy(lineInMatch, lineIn);
			if (cflag)
				strlwr(lineInMatch);				// ignoring case

			if (debug >= 3)
				printf("MATCH : %s\n", lineInMatch);

//			RegexMatch(lineInMatch);
//			if ((MatchCount = RegexMatchCount()) > 0)
			if ((MatchCount = RegexMatch(lineInMatch)) > 0)
				{
// printf("matchCount: %d\n", MatchCount);
				Replace(MatchCount, lineIn, lineOut);
				fprintf(fpOut, "%s\n", lineOut);	// Line changed
				}
			else if (pszReplacement != NULL)
				{
				fprintf(fpOut, "%s\n", lineIn);		// Line unchanged
				}
			}

		if (debug >= 3)
			{
			printf("%d matches\n", MatchCount);
			printf("OUTPUT: %s\n", lineOut);
			}
		}
	}

/* ----------------------------------------------------------------------- */
    void
Replace (						// Perform replacements
	int		matchCount,			// Number of match replacements
	char   *pLineInOrigin,		// Input line to copy from
	char   *pLineOutOrigin)		// Output line to process to

	{
	char *pLineIn    = pLineInOrigin;
	char *pLineOut   = pLineOutOrigin;
	int	  RepLength  = strlen(pszReplacement);
	int   IndexStart;
	int   IndexMax;
	int   length;
	
	if (instance > 0)			// If nonzero, replace only the specified instance
		{
		IndexStart = (instance - 1);	// (convert to 0-based)
		IndexMax   = instance;
		}
	else // (instance == 0)		// If zero, replace all instances
		{
		IndexStart = 0;
		IndexMax   = matchCount;
		}

	if (IndexStart < matchCount)	// (also implies IndexMax is valid)
		{
		for (int MatchIndex = IndexStart; (MatchIndex < IndexMax); ++MatchIndex)
			{
			int matchStart;		// Starting column of pLineInOrigin match region 
			int matchLength;	// Length of pLineInOrigin match region

			RegexMatchData(MatchIndex, &matchStart, &matchLength);

			char *pLineMatch = pLineInOrigin + matchStart;
			char *pLineEnd   = pLineMatch    + matchLength;
		
			// Copy unmatched input line up to match start
			// matchStart is relative to lineInOrigin

			length = (pLineMatch - pLineIn);
			if (length > 0)
				{
				strncpy(pLineOut, pLineIn, length);
				pLineOut += length;
				pLineIn  += length;
				}
	
			// Copy replacement to output line
			// Skip over replaced part of input line
			if ((matchLength > 0)  &&  (RepLength > 0))
				{
				strncpy(pLineOut, pszReplacement, RepLength);
				pLineOut += RepLength;
				pLineIn  += matchLength;
				}
			}
    	}

	// Copy any remainder of input line

	if ((length = strlen(pLineIn)) > 0)
		{
		strncpy(pLineOut, pLineIn, length);
//		pLineIn  += length;
		pLineOut += length;
		}

	*pLineOut = '\0';
    }

/* ----------------------------------------------------------------------- */

/* ----------------------------------------------------------------------- */
    char *
MakeBakName (char *fnp)
    {
static char     ofname [1024];
    char        drive  [1024];
    char        dir    [1024];
    char        fname  [1024];
    char        ext    [1024];

    _splitpath(fnp, drive, dir, fname, ext);
    _makepath(ofname, drive, dir, fname, "BAK");

    return (ofname);
    }

/* ----------------------------------------------------------------------- */
	int						// Return TRUE if readonly attribute was found and removed
EnsureWritable (			// Remove the /r attribute of the file, if set
	int   FileMustExist,	// TRUE if file must exist
	char *fnp)

	{
	int attrib  = fgetattr(fnp);
	int result  = -1;				// Assume no file, or other error

	if (attrib >= 0)				// Check If file attributes retrieved
		{
		if (!(attrib | _A_RDONLY))	// Check if writable
			result = FALSE;			// Yes, file was already writable
		else if (! rflag)			// Check if allowed to write anyway
			fprintf(stderr, "Input file is readonly: %s\n", fnp);		// No
		else						// Yes
			{
			attrib &= ~_A_RDONLY;	// Make it writable
			if (fsetattr(fnp, attrib) < 0)
				printf("Unable to remove readonly attribute: %s\n", fnp);
			else
				{
#if 0
				printf("readonly removed: %s\n", fnp);
#endif
				result = TRUE;		// File was readonly, now is writable
				}
			}
		}

	return (result);
	}

/* ----------------------------------------------------------------------- */
	void
SetReadOnly (				// Set the /r attribute of the file
	char *fnp)

	{
	int attrib  = fgetattr(fnp);

	if (attrib >= 0)				// If file attributes retrieved
		{
		if (! (attrib & _A_RDONLY))	// Check if writable
			{
			attrib |= _A_RDONLY;	// Make it readonly
		
			if (fsetattr(fnp, attrib) < 0)
				fprintf(stderr, "Unable to set readonly attribute: %s\n", fnp);
			}
		}
	}

/* ----------------------------------------------------------------------- */
	char *
fgetss (
	char  *buf,			// Return next line of file and remove newline, if present
	int    len,
	FILE  *fp)

	{
	char *p;
	char *q;

	if (p = fgets(buf, len, fp))
		{
		q = buf + strlen(buf) - 1;	// Remove final newline, if any
		if (*q == '\n')
			*q = '\0';				// Terminate the line
		}
	return (p);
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
