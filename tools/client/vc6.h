// Included before every file of the original client code.
// Today's windows.h has a type HSPRITE of its own, Visual C++ 6's had none.
#define NOMINMAX
#define HSPRITE HSPRITE_OF_WINDOWS
#include <windows.h>
#include <winsock.h>
#undef HSPRITE
#include "../logic/vc6.h"
#include <ctype.h>
