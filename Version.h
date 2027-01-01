#pragma once

// The version of CCalc. This is the only place to change it: the program shows it, and CCalc.rc
// puts it in the details that Windows shows for the file. Both read this, so only macros can be here.
#define CCALC_MAJOR 1
#define CCALC_MINOR 6
#define CCALC_PATCH 0

#define CCALC_TEXT_OF(number) #number
#define CCALC_TEXT(number) CCALC_TEXT_OF(number)
#define CCALC_VERSION CCALC_TEXT(CCALC_MAJOR) "." CCALC_TEXT(CCALC_MINOR) "." CCALC_TEXT(CCALC_PATCH)

// As in LICENSE.txt.
#define CCALC_COPYRIGHT "Copyright (c) 2026 Robert Miller"
