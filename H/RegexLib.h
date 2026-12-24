/* ----------------------------------------------------------------------- *\
|
|									 RegexLib
|
|								Brian W Johnson
|					   12-Dec-27 (Regex separated from GREP)
|
\* ----------------------------------------------------------------------- */

// ----------------------------------------------------------------------------
// Exported Regex function prototypes
// ----------------------------------------------------------------------------

extern	void	RegexHelp		(void);
extern	void	RegexInit		(FILE *ofp, int, int, int, int);

extern	void	RegexCompile	(char *);
extern	int		RegexMatch		(char *);
extern	int		RegexMatchCount	(void);
extern	int		RegexMatchData	(int, int *, int *);
extern	char	AdjustCase		(char);

/* --------------------------------- EOF --------------------------------- */
