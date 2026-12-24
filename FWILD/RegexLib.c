/* ----------------------------------------------------------------------- *\
|
|									 RegexLib
|
|								Brian W Johnson
|								    7-Dec-26 (Regex separated from GREP)
|
| Copyright (c) 1985-2026 by J & M Software, Dallas TX - All Rights Reserved"
\* ----------------------------------------------------------------------- */

#include  <windows.h>
#include  <stdio.h>
#include  <stdlib.h>
#include  <string.h>
#include  <ctype.h>

#include  "fWild.h"
#include  "RegexLib.h"

/* ----------------------------------------------------------------------- */

char  *regexdoc[] =
{
"",
"Search syntax:",
"",
"    x   Any character not mentioned below matches that character;",
"    \\   quotes any non-white character; \"\\.\" matches a \".\";",
"    .   matches any character;",
"    :a  matches any alphabetic character;",
"    :b  matches any binary digit character;",
"    :c  matches any control character;",
"    :d  matches any decimal digit character;",
"    :g  matches any graphic (non-white) character;",
"    :n  matches any alphanumeric character;",
"    :p  matches any punctuation character;",
"    :s  matches any space, tab, or other white space character;",
"    :t  matches the tab character;",
"    :x  matches any hexadecimal digit character;",
"    :Xnn  matches the specified hexadecimal character code;",
"    :[  beginning an expression matches the beginning of a line;",
"    :]  ending an expression matches the end of a line;",
"    *   following an expression matches zero or more occurences",
"        of that expression: \"fo*\" matches \"f\", \"fo\", \"foo\"",
"    +   following an expression matches one or more occurences",
"        of that expression: \"fo+\" matches \"fo\", \"foo\", etc;",
"    -   following an expression optionally matches the expression;",
"  [xyz] A string enclosed in square brackets matches any character in that",
"        string, but no others.  If the first character in the string is a",
"        \"!\", the expression matches any character except the characters",
"        in the string.  For example, \"[xyz]\" matches \"xx\" and \"zyx\",",
"        while \"[!xyz]\" matches \"abc\" but not \"xzy\".  A range of",
"        characters may be specified by two characters separated by \"-\".",
"        Note that \"[a-z]\" matches alphas, while \"[z-a]\" matches nothing.",
"    :A  begins an \"AND\"     clause;",
"    :A# begins an \"AND\"     clause (but do not print);",
"    :A! begins an \"AND NOT\" clause;",
"    :O  begins an \"OR\"      clause;",
"    :O# begins an \"OR\"      clause (but do not print);",
"    :O! begins an \"OR NOT\"  clause;",
"",
NULL
};

// ----------------------------------------------------------------------------
// Internal definitions
// ----------------------------------------------------------------------------

// BWJ This really should be conditional
#define PRTFLUSH()						// 32 bit windows needs no flushing

// ----------------------------------------------------------------------------
// Pattern compiler object types
// ----------------------------------------------------------------------------

typedef enum matchclass
{
	C_ENDARRAY	= 0,	// Not really needed
	C_ENDPAT	= 256,	// Rest of classes are in high byte
	C_CHR,
	C_BOL,
	C_EOL,
	C_ANY,
	C_CLASS,
	C_NCLASS,
	C_STAR,
	C_PLUS,
	C_MINUS,
	C_ALPHA,
	C_BINARY,
	C_DIGIT,
	C_ALPHANUM,
	C_PUNCT,
	C_SPACE,
	C_TAB,
	C_CTRL,
	C_HEX,
	C_GRAPHIC,
	C_RANGE
} MatchClass, *PMatchClass, **PPMatchClass;

typedef enum matchtype
	{
	M_FIRST,	// First clause
	M_OR,		// OR  clause
	M_ORNOT,	// OR  not clause
	M_AND,		// AND clause
	M_ANDNOT	// AND not clause
	} MatchType;

// Match pattern buffer struture

#define MAX_PATTERN_COUNT	  (16)					// Maximum number of patterns
#define MAX_PATTERN_LENGTH (16384)					// Max length of a pattern

typedef
	struct _matchPattern
		{
		MatchType	PatType;						// Pattern type
		BOOL		PatPrint;						// Print on :A and :O
		MatchClass	PatBuff [MAX_PATTERN_LENGTH];	// Pattern buffer
		} MatchPattern, *PMatchPattern;

typedef
	struct _patternList
		{
		int				PatCount;					// Number of configured patterns
		MatchPattern	Pattern [MAX_PATTERN_COUNT];// MatchPattern structures
		} PatternList, *PPatternList;

static PatternList Patterns;

// ----------------------------------------------------------------------------
// Match descriptor buffers
// ----------------------------------------------------------------------------

#define	 MatchItemLimit (256)				// Number of match buffers supported

typedef
	struct _match
		{
		int	   PatIndex;
		char  *Begin;
		char  *End;
		} MATCHITEM;

static MATCHITEM  MatchItems [MatchItemLimit];	// Array of match item structures
static int		  MatchItemCount = 0;			// Count of active matchitems

/* ----------------------------------------------------------------------- *\
|  Regex Internal variables
\* ----------------------------------------------------------------------- */

#define  CASE_TABLE_SIZE        (256)
#define	 CaseTableMask			(CASE_TABLE_SIZE -1)

static char	CaseAdjustTable [CASE_TABLE_SIZE];


static char   *pLineBase;			// Match starting point
static FILE   *fdisp;				// The output file for errors, likely stdout
static int		RegexDbg = 0;		// TRUE to debug the pattern table
static int		shortest_match;		// TRUE to use shortest match
static int		overlap_allowed;	// FALSE to ensure distinct regions

/* ----------------------------------------------------------------------- *\
|  RexHelp () - Print Regex help
\* ----------------------------------------------------------------------- */
	void
RegexHelp (void)
	{	
	docprint(&regexdoc[0]);
	}

/* ----------------------------------------------------------------------- *\
|  AdjustCase () - Adjust case in search
\* ----------------------------------------------------------------------- */
	void
BuildCaseTable (
	int  ignorecase)

	{
	for (int i = 0; (i < CASE_TABLE_SIZE); ++i)
		{
		CaseAdjustTable[i] = (ignorecase)
			? (tolower((char)(i)))
			: (char)(i);
		}
	}


	char
AdjustCase (
	char ch)

	{
	return (CaseAdjustTable[(ch & CaseTableMask)]);
	}

/* ----------------------------------------------------------------------- *\
|  Receive parameters from parent, and Initialize Regex
\* ----------------------------------------------------------------------- */
	void
RegexInit (
	FILE *ofp,
	int set,
	int ignoreflag,
	int shortflag,
	int	overlapflag)

	{
	fdisp	 = ofp;						// Use caller's FILE pointer
	RegexDbg = set;						// Use caller's debug level
	shortest_match  = shortflag;		// Use shortest (vs longest) match
	overlap_allowed = overlapflag;		// Permit match pverlap
	Patterns.PatCount = 0;				// Initialize the pattern table

	BuildCaseTable(ignoreflag);			// Build the character case table
	};		


/* ----------------------------------------------------------------------- *\
|  badpat () - Report a fatal pattern error
\* ----------------------------------------------------------------------- */
	void
badpat (
	char  *message,			/* Error message */
	char  *source,			/* Pattern start */
	char  *stop)			/* Pattern end */

	{
	fprintf(fdisp, "Pattern error (%s), pattern is \"%s\"\n", message, source);
	fprintf(fdisp, "  stopped at character %d: '%c'\n", (int)(stop - source), stop[-1]);
	exit(1);
	}

/* ----------------------------------------------------------------------- *\
|  typename () - Translate a pattern clause type to its text name
\* ----------------------------------------------------------------------- */
	char *
typename (
	int	   type)

	{
	char  *p;

	switch (type)
		{
		case M_FIRST:		p = "First  ";			break;
		case M_OR:			p = "OR     ";			break;
		case M_ORNOT:		p = "OR NOT ";			break;
		case M_AND:			p = "AND    ";			break;
		case M_ANDNOT:		p = "AND NOT";			break;
		default:			p = "<UNK>  ";			break;
		}

	return (p);
	}

/* ----------------------------------------------------------------------- *\
|  patname () - Translate a pattern compiler type to its text name
\* ----------------------------------------------------------------------- */
	char *
patname (
	int	   type)

	{
	char  *p;

	switch (type)
		{
		case C_ENDARRAY:	p = "<NUL>";			break;
		case C_ENDPAT:		p = "<ENDPAT>";			break;
		case C_CHR:			p = "<CHAR>";			break;
		case C_BOL:			p = "<BOL>";			break;
		case C_EOL:			p = "<EOL>";			break;
		case C_ANY:			p = "<ANY>";			break;
		case C_CLASS:		p = "<CLASS>";			break;
		case C_NCLASS:		p = "<NCLASS>";			break;
		case C_STAR:		p = "<STAR>";			break;
		case C_PLUS:		p = "<PLUS>";			break;
		case C_MINUS:		p = "<MINUS>";			break;
		case C_ALPHA:		p = "<ALPHA>";			break;
		case C_BINARY:		p = "<BINARY>";			break;
		case C_DIGIT:		p = "<DIGIT>";			break;
		case C_ALPHANUM:	p = "<ALPHANUM>";		break;
		case C_PUNCT:		p = "<PUNCT>";			break;
		case C_SPACE:		p = "<SPACE>";			break;
		case C_TAB:			p = "<TAB>";			break;
		case C_CTRL:		p = "<CTRL>";			break;
		case C_HEX:			p = "<HEX>";			break;
		case C_GRAPHIC:		p = "<GRAPHIC>";		break;
		case C_RANGE:		p = "<RANGE>";			break;
		default:			p = "<unknown>";		break;
		}

	return (p);
	}

/* ----------------------------------------------------------------------- *\
|  COMPILE PATTERN Section                                                  |
|* ----------------------------------------------------------------------- *|
|  RegexCoompile() is the external entry call									|
\* ----------------------------------------------------------------------- */

/* ----------------------------------------------------------------------- *\
|  debugpatterns () - Print the pattern table                               |
\* ----------------------------------------------------------------------- */
	void
debugpatterns (void)

	{
	fprintf(fdisp, "%d pattern(s) compiled\n", Patterns.PatCount);
	for (int PatIndex = 0; (PatIndex < Patterns.PatCount); ++PatIndex)
		{
		PMatchPattern pMPat     = &Patterns.Pattern[PatIndex];
		PMatchClass   pPatBegin = pMPat->PatBuff;
		PMatchClass   pPatEnd   = pPatBegin + MAX_PATTERN_LENGTH;

		// Show the pattern index and type
		fprintf(fdisp, "PATTERN %d: [%s] ", PatIndex, typename(pMPat->PatType));

		MatchClass cls;
		for (PMatchClass pMC = pPatBegin; ((pMC < pPatEnd)  &&  ((cls = *pMC) != C_ENDARRAY)); ++pMC)
			{
			if ((cls >= C_ENDPAT)  ||  (cls == C_ENDARRAY))
				fprintf(fdisp, "[%s] ", patname(cls));	// Show an operator
			else
				fprintf(fdisp, "[%c] ", cls);			// Show a character
			}
		fprintf(fdisp, " [end]\n");
		}
	PRTFLUSH();
	}

/* ----------------------------------------------------------------------- *\
|  store () - Store the compiled elements into the current PatBuff[]
\* ----------------------------------------------------------------------- */
	void
store (
	MatchClass	    opchar,			// The operator/character to be stored
	PPMatchClass  ppCurrent,		// Ptr to ptr to beginning of current pattern buffer
	PMatchClass    pEnd)			// Ptr        to end       of current pattern buffer

	{
	if (*ppCurrent >= pEnd)
		{
		fprintf(fdisp, "Grep pattern too complex");
		exit(1);
		}
	**ppCurrent = opchar;			// Store caller's operator or character into the pattern
	++(*ppCurrent);					// Advance caller's pattern buffer pointer
	}

/* ----------------------------------------------------------------------- *\
|  cclass () - Compile a character class (within the [] construct)
\* ----------------------------------------------------------------------- */
	char *
cclass (
	char         *pClassSrc,		// Ptr to src class pattern start (for error message)
	char         *pClassDef,		// Ptr to class definition text
	PPMatchClass  ppPatBegin,		// Ptr to ptr to beginning of current pattern buffer
	PMatchClass    pPatEnd)			// Ptr        to end       of current pattern buffer

	{
	int           c;				// Current character
	int           Length;			// Length of the class
	MatchClass    MatchType;		// Determined pattern object type
	PMatchClass  pPatLengthField;	// Ptr into compiled pattern, length byte field

	MatchType = C_CLASS;
	if (*pClassDef == '!')
		{
		++pClassDef;
		MatchType = C_NCLASS;
		}
	store(MatchType, ppPatBegin, pPatEnd);								// Store the object type

	pPatLengthField = *ppPatBegin;										// (N)CLASS is delimited by byte count, not by ENDPAT
	Length			= 0;												// Init the class pattern byte count to zero
	store((MatchClass)(Length), ppPatBegin, pPatEnd);

	while (((c = *pClassDef++) != '\0')  &&  (c != ']'))
		{
		if (c == '\\')													// Store quoted char
			{
			if ((c = *pClassDef++) == '\0')								// Gotta get something
				badpat("pattern class terminates badly", pClassSrc, pClassDef);
			else
				store((MatchClass)(AdjustCase(c)), ppPatBegin, pPatEnd);
			}
		else if ((c == '-')  &&  ((*ppPatBegin - pPatLengthField) > 1)  &&  (*pClassDef != ']')  &&  (*pClassDef != '\0'))
			{
			c = (*ppPatBegin)[-1];										// Insert RANGE type before the range start character
			(*ppPatBegin)[-1] = C_RANGE;
			store((MatchClass)(c), ppPatBegin, pPatEnd);// Re-store the range start character
			c = *pClassDef++;											// Store the range end char
			store((MatchClass)(AdjustCase(c)), ppPatBegin, pPatEnd);
			}
		else
			store((MatchClass)(AdjustCase(c)), ppPatBegin, pPatEnd);	// Store normal char for class
		}

	if (c != ']')
		badpat("pattern class unterminated", pClassSrc, pClassDef);
	if ((Length = (int)(*ppPatBegin - pPatLengthField)) >= 256)
		badpat("pattern class too large", pClassSrc, pClassDef);
	if (Length == 0)
		badpat("pattern class empty", pClassSrc, pClassDef);

	*pPatLengthField = (char)(Length);
	return	(pClassDef);
	}

/* ----------------------------------------------------------------------- *\
|  RegexCompile () - Compile the pattern(s) into the PatBuff and PatType arrays
\* ----------------------------------------------------------------------- */
	void
RegexCompile (
	char  *pSrcPattern)			/* Ptr to pattern to compile */

	{
	char       *pSrc = pSrcPattern;	// Ptr into source pattern
	MatchType  matchType = M_FIRST; // Type for the initial pattern entry
	BOOL       printType = TRUE;	// Print type for the current pattern

//	Patterns.PatCount = 0;		// This is done initially in RegexInit()

	if (RegexDbg)
		{
		fprintf(fdisp, "Pattern = \"%s\"\n", pSrc);
		PRTFLUSH();
		}

	do	{						/* Compile each OR'ed or AND'ed pattern */
		int c;					/* Current character */
		int cmod;				/* Current modifier character for :A and :O */
		int o;					/* Temporary */

		if (Patterns.PatCount >= MAX_PATTERN_COUNT)
			{
			badpat("too many patterns", pSrcPattern, pSrc);
			break;
			}

		PMatchPattern pMPat     = &Patterns.Pattern[Patterns.PatCount];
		PMatchClass   pPatBegin = pMPat->PatBuff;
		PMatchClass   pPatEnd   = pPatBegin + MAX_PATTERN_LENGTH;
		PMatchClass   pPatCur   = pPatBegin;
		PMatchClass   pPatPrev  = pPatBegin;
		PMatchClass   pPatSaved;

		pMPat->PatType  = matchType;	// (and initialized to M_FIRST for the initial clause)
		pMPat->PatPrint = printType;	// (and initialized to TRUE for the initial clause)

		while ((c = *pSrc++) != '\0')
			{
			if ( ! isprint(c))			// Ignore CR, LF, and all other control characters
				continue;

			/* STAR, PLUS, and MINUS are special operators */

			if ((c == '*')  ||  (c == '+')  ||  (c == '-'))
				{
				if ((pPatCur == pPatBegin)  ||  ((o = pPatCur[-1]) == C_BOL)  ||  (o == C_EOL)
				||	 (o == C_STAR)  ||  (o == C_PLUS)  ||  (o == C_MINUS))
					{
					badpat("illegal occurence of pattern opcode", pSrcPattern, pSrc);
					break;
					}
				store(C_ENDPAT, &pPatCur, pPatEnd);
				store(C_ENDPAT, &pPatCur, pPatEnd);
				pPatSaved = pPatCur;					/* Save current pattern end */
				while (--pPatCur > pPatPrev)			/* Move pattern down */
					*pPatCur = pPatCur[-1];				/* one byte */
				*pPatCur     = (((char)(c) == '*')
					? C_STAR : (((char)(c) == '-')
					? C_MINUS
					: C_PLUS));
				pPatCur = pPatSaved;					/* Restore pattern end */
				continue;
				}

			pPatPrev = pPatCur;							// All the others, remember the start
			switch (c)
				{
#if 0  // These were problematic
				case '^':								// The Microsoft shell escape character
					store(C_BOL, &pPatCur, pPatEnd);
					break;

				case '$':
					store(C_EOL, &pPatCur, pPatEnd);
					break;
#endif
				case '.':
					store(C_ANY, &pPatCur, pPatEnd);
					break;

				case '[':
					pSrc = cclass(pSrcPattern, pSrc, &pPatCur, pPatEnd);
					break;

				case ':':								// Special operator sequence
					if ( ! isprint(*pSrc))
						{
						badpat(":x type missing", pSrcPattern, pSrc);
						break;
						}
					c = *pSrc++;						// Get the colon operator type code

					if (c == 'A')			// Process the 'AND' operators
						{
						cmod = *pSrc;					// Get any possible modifier
						if		(cmod == '!')			// Check for NAND
							{
							++pSrc;
							matchType = M_ANDNOT;
							printType = FALSE;
							}
						else if (cmod == '#')			// Check for no print option
							{
							++pSrc;
							matchType = M_AND;
							printType = FALSE;
							}
						else							// else must be a plain M_AND
							{
							matchType = M_AND;
							printType = TRUE;
							}
						goto patterndone;
						}

					if (c == 'O')			// Process the 'OR' operators
						{
						cmod = *pSrc;					// Get any possible modifier
						if		(cmod == '!')			// Check for NOR
							{
							++pSrc;
							matchType = M_ORNOT;
							printType = FALSE;
							}
						else if (cmod == '#')			// Check for no print option
							{
							++pSrc;
							matchType = M_OR;
							printType = FALSE;
							}
						else							// else must be a plain M_OR
							{
							matchType = M_OR;
							printType = TRUE;
							}
						goto patterndone;
						}

					switch (c)				// Process the pattern operators
						{
						case ':':
							store(C_CHR, &pPatCur, pPatEnd);	// Secondary escape for ':'
							store((MatchClass)(':'), &pPatCur, pPatEnd);
							break;

						case 'a':
						case 'A':
							store(C_ALPHA, &pPatCur, pPatEnd);
							break;

						case 'b':
						case 'B':
							store(C_BINARY, &pPatCur, pPatEnd);
							break;

						case 'c':
						case 'C':
							store(C_CTRL, &pPatCur, pPatEnd);
							break;

						case 'd':
						case 'D':
							store(C_DIGIT, &pPatCur, pPatEnd);
							break;

						case 'g':
						case 'G':
							store(C_GRAPHIC, &pPatCur, pPatEnd);
							break;

						case 'n':
						case 'N':
							store(C_ALPHANUM, &pPatCur, pPatEnd);
							break;

						case 'p':
						case 'P':
							store(C_PUNCT, &pPatCur, pPatEnd);
							break;

						case 's':
						case 'S':
							store(C_SPACE, &pPatCur, pPatEnd);
							break;

						case 't':
						case 'T':
							store(C_TAB, &pPatCur, pPatEnd);
							break;

						case 'x':
							store(C_HEX, &pPatCur, pPatEnd);
							break;

						case 'X':
							{
							int  c;		// Working character
							char code;	// Assembled hex code byte

							c = toupper(*(pSrc++));
// printf("char %02X, pSrc: %08lX\n", c, pSrc);
// printf("pattern: %08lx, string %s\n", pSrcPattern, pSrcPattern); // BWJ
							if (isxdigit(c))
								code = (((c <= '9') ? (c - '0') : (c - 'A' + 10)) << 4);
							else
								{
// printf("char %02X, pSrc: %0xlX\n", c, pSrc);
								badpat("invalid hex character", pSrcPattern, pSrc);
								break;
								}

							c = toupper(*(pSrc++));
// printf("char %02X, pSrc: %08lX\n", c, pSrc);
// printf("pattern: %08lx, string %s\n", pSrcPattern, pSrcPattern);
							if (isxdigit(c))
								code |= ((c <= '9') ? (c - '0') : (c - 'A' + 10));
							else
								{
// printf("char %02X\n", c);
								badpat("invalid hex character", pSrcPattern, pSrc);
								break;
								}
							store(C_CHR,	&pPatCur, pPatEnd);
// printf("char %02X\n", code);
							store((MatchClass)(code), &pPatCur, pPatEnd);
							break;
							}

						case '[':
							store(C_BOL, &pPatCur, pPatEnd);
							break;

						case ']':
							store(C_EOL, &pPatCur, pPatEnd);
							break;

						default:
							badpat(":x type unknown", pSrcPattern, pSrc);
							break;
						}
					break;

				case '\\':						// The grep escape character
					if ( ! isprint(*pSrc))
						{
						badpat("\\x escape missing", pSrcPattern, pSrc);
						break;
						}
					store(C_CHR, &pPatCur, pPatEnd);
					store((MatchClass)(AdjustCase(*pSrc++)), &pPatCur, pPatEnd);
					break;

				default:						// Ordinary character
					store(C_CHR, &pPatCur, pPatEnd);
					store((MatchClass)(AdjustCase(c)), &pPatCur, pPatEnd);
				}
			}

patterndone:
		if (pPatCur != pPatBegin)
			++Patterns.PatCount;				// Count the pattern, if not empty
		store(C_ENDPAT, &pPatCur, pPatEnd);
		store(C_ENDARRAY, &pPatCur, pPatEnd);

		if (c == '\0')		// Not NUL signifies an additional OR'ed or AND'ed pattern */
			break;
		} while (TRUE);

	if (RegexDbg)
		debugpatterns();
	}

/* ----------------------------------------------------------------------- *\
|  MATCH PATTERN TEST Section                                               |
|* ----------------------------------------------------------------------- *|
|  RegexMatch() is the external entry call									|
\* ----------------------------------------------------------------------- */

/* ----------------------------------------------------------------------- *\
|  debugmatches () - Print the match item list
\* ----------------------------------------------------------------------- */
	void
debugmatches (
	char  *pLine)				// Ptr to current line

	{
	int	 MatchIndex;

	fprintf(fdisp, "%d match item(s)\n", MatchItemCount);
	for (MatchIndex = 0; (MatchIndex < MatchItemCount); ++MatchIndex)
		{
		MATCHITEM  *pMatchItem = &MatchItems[MatchIndex];

		fprintf(fdisp, "MATCH %2d: Pattern %2d, (int)(offset %2d, length %2d\n",
			MatchIndex,
			pMatchItem->PatIndex,
			(int)((pMatchItem->Begin - pLine)),
			(int)((pMatchItem->End - pMatchItem->Begin)));
		}
	PRTFLUSH();
	}

/* ----------------------------------------------------------------------- *\
|  positionmatch () - Match one pattern against one input line starting position
\* ----------------------------------------------------------------------- */
	char *						/* Returns ptr to next char, or NULL */
positionmatch (
	char          *pLine,		/* (partial) line to match */
	PMatchClass    pPatBuff)		/* (partial) pattern to match */

	{
	char         *pCurChar;		/* Current pointer into the line */
	char         *pPrevChar;	/* Saved previous current pointer */
	char           ch;			/* Current character */
	char        *spMatchEnd;	/* End for STAR and PLUS match */
	MatchClass     matchType;	/* Pattern operation */
	int	           nClass;		/* Class counter */
	PMatchClass   pPatCur;		/* Current pattern pointer */
	PMatchClass   pNextPat;		/* Ptr to next pattern */


	if (RegexDbg > 2)
		{
		fprintf(fdisp, "positionmatch(\"%s\")\n", pLine);
		PRTFLUSH();
		}

	pCurChar = pLine;
	pPatCur  = pPatBuff;
	while ((matchType = *pPatCur++) != C_ENDPAT)
		{
		if (RegexDbg > 3)
			{
			fprintf(fdisp, "byte[%d] = 0x%02X, '%c', matchType = %s\n",
				(int)(pCurChar - pLine),
				*pCurChar,
				*pCurChar,
				 patname(matchType));
			PRTFLUSH();
			}

		switch (matchType)
			{
			case C_CHR:
				ch = *pCurChar++;
// printf("ch %02X\n", ch);
				if (AdjustCase(ch) != *pPatCur++)
					return	(NULL);
				break;

			case C_BOL:
				if (pCurChar != pLineBase)
					return	(NULL);
				break;

			case C_EOL:
				if (*pCurChar != '\0')
					return	(NULL);
				break;

			case C_ANY:
				if (*pCurChar++ == '\0')
					return	(NULL);
				break;

			case C_BINARY:
				ch = *pCurChar++;
				if ((ch != '0')  &&  (ch != '1'))
					return	(NULL);
				break;

			case C_DIGIT:
				ch = *pCurChar++;
				if ( ! isdigit(ch))
					return	(NULL);
				break;

			case C_ALPHA:
				ch = *pCurChar++;
				if ( ! isalpha(ch))
					return	(NULL);
				break;

			case C_ALPHANUM:
				ch = *pCurChar++;
				if ( ! isalnum(ch))
					return	(NULL);
				break;

			case C_PUNCT:
				ch = *pCurChar++;
				if ( ! ispunct(ch))
					return	(NULL);
				break;

			case C_SPACE:
				ch = *pCurChar++;
				if ( ! isspace(ch))
					return	(NULL);
				break;

			case C_TAB:
				ch = *pCurChar++;
				if (ch != '\t')
					return	(NULL);
				break;

			case C_CTRL:
				ch = *pCurChar++;
				if ( ! iscntrl(ch))
					return	(NULL);
				break;

			case C_HEX:
				ch = *pCurChar++;
				if ( ! isxdigit(ch))
					return	(NULL);
				break;

			case C_GRAPHIC:
				ch = *pCurChar++;
				if ( ! isgraph(ch))
					return	(NULL);
				break;

			case C_CLASS:
			case C_NCLASS:
				ch = *pCurChar++;
				ch = AdjustCase(ch);
				nClass = *pPatCur++ & 0xFF;
				do	{
					if (*pPatCur == C_RANGE)
						{
						pPatCur += 3;
						nClass -= 2;
						if ((ch >= pPatCur[-2])  &&  (ch <= pPatCur[-1]))
							break;
						}
					else if (ch == *pPatCur++)
						break;
					} while (--nClass > 1);

				if ((matchType == C_CLASS) == (nClass <= 1))
					return	(NULL);
				if (matchType == C_CLASS)
					pPatCur += nClass - 2;
				break;

			case C_MINUS:
				spMatchEnd = positionmatch(pCurChar, pPatCur);	/* Look for a match		*/
				while (*pPatCur++ != C_ENDPAT);					/* Skip over pattern	*/
					if (spMatchEnd)								/* Got a match?			*/
						pCurChar = spMatchEnd;					/* Yes, update string	*/
				break;											/* Always succeeds		*/

			case C_PLUS:										/* One or more ...		*/
				if ((pCurChar = positionmatch(pCurChar, pPatCur)) == NULL)
					return (NULL);								/* Gotta have a match	*/
			// NOTE: Intentional fallthrough to the STAR subcase

			case C_STAR:										/* Zero or more ...		*/
				{
				if (shortest_match)
					{	// (looking for shortest match)
					for (pNextPat = pPatCur; (*pNextPat++ != C_ENDPAT); )
						;										/* Skip over the STAR pattern */
					do	{										/* Try to match rest */
						if (spMatchEnd = positionmatch(pCurChar, pNextPat))
							return (spMatchEnd);				/* Success */
						}  while (*pCurChar  &&  (pCurChar = positionmatch(pCurChar, pPatCur))); /* Advance STAR by one */
					}
				else /* (looking for longest match) */
					{
					pPrevChar = pCurChar;						/* Remember the line position start */
					while (*pCurChar  &&  (spMatchEnd = positionmatch(pCurChar, pPatCur)))
						pCurChar = spMatchEnd;					/* Get longest match */
					while (*pPatCur++ != C_ENDPAT)				/* Skip over pattern */
						;
					while (pCurChar >= pPrevChar)				/* Try to match rest */
						{
						if (spMatchEnd = positionmatch(pCurChar, pPatCur))
							return (spMatchEnd);
						--pCurChar;								/* Nope, try earlier */
						}
					}
				return (NULL);									/* Nothing worked */
				}

			default:
				fprintf(fdisp, "Bad grep pattern opcode (program error) %d\n", matchType);
				exit(1);
			}
		}

	return (pCurChar);
	}

/* ----------------------------------------------------------------------- *\
|  linematch () - Match one pattern against one input line
\* ----------------------------------------------------------------------- */
	BOOL						/* Return TRUE if match found, else FALSE */
linematch (
	char        *pLine,			/* Ptr to line to match in */
	int	          PatIndex)		/* Index of the pattern buffer */

	{
	char        *pTryMatch;		/* Ptr into the line */
	char        *pEndMatch;		/* The positionmatch() result */
	PMatchClass  pPatBuff;		/* Ptr to the pattern buffer */
	BOOL          MatchResult;	/* Match result */


	MatchResult = FALSE;
	pPatBuff	= Patterns.Pattern[PatIndex].PatBuff;

	for (pTryMatch = pLine; (*pTryMatch != 0); )
		{
		if ((pEndMatch = positionmatch(pTryMatch, pPatBuff)) == NULL)
			{
			++pTryMatch;
			continue;
			}

		MatchResult = TRUE;
		if (MatchItemCount >= MatchItemLimit)
			{
			fprintf(fdisp, "Too many matches (%d)\n", MatchItemCount);
			PRTFLUSH();
			break;	/* Too many matches */
			}

		MATCHITEM  *pMatchItem = &MatchItems[MatchItemCount++];
		pMatchItem->PatIndex   = PatIndex;
		pMatchItem->Begin	   = pTryMatch;
		pMatchItem->End		   = pEndMatch;

		if (overlap_allowed)
			++pTryMatch;
		else
			pTryMatch = pEndMatch;

		if (RegexDbg > 2)
			{
			fprintf(fdisp, "Matched pattern %d\n", PatIndex);
			PRTFLUSH();
			}
		}

	return	(MatchResult);
	}

/* ----------------------------------------------------------------------- *\
|  RegexMatch () - Perform full matching on one line                             |
\* ----------------------------------------------------------------------- */
	int							// Return number of successful matches
RegexMatch (
	char  *pLine)				// Ptr to line to match in

	{
	if (RegexDbg > 1)
		{
		fprintf(fdisp, "LINE(\"%s\")\n", pLine);
		PRTFLUSH();
		}

	pLineBase = pLine;			// Remember starting point (global)

	BOOL MatchResult = FALSE;
	MatchItemCount   = 0;		// (Global)

	for (int PatIndex = 0; (PatIndex < Patterns.PatCount); ++PatIndex)
		{
		PMatchPattern  pMPat = &Patterns.Pattern[PatIndex];
		int	   StartingMatchIndex;	// Match item count before scanning each pattern
		BOOL   PrintMask = pMPat->PatPrint;
		BOOL   Matched;				// TRUE to show the match
		BOOL   ShowIt;				// TRUE to cause a match to be shown

		StartingMatchIndex = MatchItemCount;

		Matched = linematch(pLine, PatIndex);

		switch (pMPat->PatType)
			{
			case M_FIRST:
			default:
				MatchResult = Matched;
				ShowIt		= Matched;
				break;

			case M_OR:
				MatchResult = (MatchResult ||  Matched);
				ShowIt		= PrintMask && Matched;
				break;

			case M_ORNOT:
				MatchResult = (MatchResult || !Matched);
				ShowIt		= PrintMask;
				break;

			case M_AND:
				MatchResult = (MatchResult &&  Matched);
				ShowIt		= PrintMask && Matched;
				break;

			case M_ANDNOT:
				MatchResult = (MatchResult && !Matched);
				ShowIt		= PrintMask;
				break;
			}

		if ( ! MatchResult)
			MatchItemCount = 0;							// Discard all matches from all patterns
		else if ( ! ShowIt)
			MatchItemCount = StartingMatchIndex;		// Discard the matches from this pattern
		}

	if ( ! MatchResult)
		MatchItemCount = 0;

	if (RegexDbg > 1)
		debugmatches(pLine);

	return	(MatchItemCount);
	}

/* ----------------------------------------------------------------------- *\
|  RegexMatchCount () - Return count of matches found on the line
\* ----------------------------------------------------------------------- */
	int					// Return nonzero if match successful, else 0
RegexMatchCount (void)

	{
	return (MatchItemCount);
	}

/* ----------------------------------------------------------------------- *\
|  RegexMatchData () - Return start and length of match found on the line
\* ----------------------------------------------------------------------- */
	int					// Return nonzero if match successful, else 0
RegexMatchData (
	int  index,			// The match index
	int *pStart,			// The returned match starting index
	int *pLength)		// The returned match length
	
	{
	if (index >= MatchItemCount)
		return (-1);		// Invalid match index value

	MATCHITEM *p = &MatchItems[index];
	*pStart  = (int)(p->Begin - pLineBase);
	*pLength = (int)(p->End   - p->Begin);

	return (0);
	}

/* --------------------------------- EOF --------------------------------- */
