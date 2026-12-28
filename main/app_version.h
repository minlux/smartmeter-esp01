//---------------------------------------------------------------------------------------------------------------------
/*!
   \file
   \brief Software version of this executable!
*/
//---------------------------------------------------------------------------------------------------------------------
#ifndef _APP_VERSION_H_
#define _APP_VERSION_H_

/* -- Includes ------------------------------------------------------------ */
#include <stdint.h>
#include "utils/version.h"

#ifdef __cplusplus
extern "C" {
#endif

/* -- Defines ------------------------------------------------------------- */
// APP_VERSION_MAJOR / _MINOR / _RELEASE / _BUILD are injected as -D flags
// by main/CMakeLists.txt, which reads them from the top-level CMakeLists.txt.
// Do not set the numbers in parentheses (confuses stringification below) and
// do not prefix numbers with leading zeros (that would make them octal).
#ifndef APP_VERSION_MAJOR
#  error "APP_VERSION_MAJOR not defined — build via CMake"
#endif
#ifndef APP_VERSION_MINOR
#  error "APP_VERSION_MINOR not defined — build via CMake"
#endif
#ifndef APP_VERSION_RELEASE
#  error "APP_VERSION_RELEASE not defined — build via CMake"
#endif
#ifndef APP_VERSION_BUILD
#  error "APP_VERSION_BUILD not defined — build via CMake"
#endif


//do not modify this - expands to 0xMMmmRRbb (unsigned 32-bit integer, with MM ^= major, mm ^= minor, RR ^= release, bb ^= build)
#define APP_VERSION_NUMBER ( \
   (((uint32_t)APP_VERSION_MAJOR)   << 24) | \
   (((uint32_t)APP_VERSION_MINOR)   << 16) | \
   (((uint32_t)APP_VERSION_RELEASE) << 8)  | \
   ((uint32_t)APP_VERSION_BUILD) \
)


//do not modify this - expands to "<major>.<minor>.<release>.<build>"
#define APP_VERSION_STRING \
   _VERSION_XSTR(APP_VERSION_MAJOR) "."   \
   _VERSION_XSTR(APP_VERSION_MINOR) "."   \
   _VERSION_XSTR(APP_VERSION_RELEASE) "." \
   _VERSION_XSTR(APP_VERSION_BUILD)



/* -- Types --------------------------------------------------------------- */

/* -- Prototypes ---------------------------------------------------------- */

/* -- Implementation ------------------------------------------------------ */



#ifdef __cplusplus
} /* end of extern "C" */
#endif


#endif

