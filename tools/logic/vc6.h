// Included before every file of the original server code: things Visual C++ 6 did that newer compilers do not.
#ifdef __cplusplus
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
// There was only abs( int ). Fractions were cut off, which the game's fans, trains and timers depend on.
#define abs( x ) abs( (int)( x ) )
#endif
