//---------------------------------------------------------------------------------------------------------------------
/*!
   \file
   \brief Utility to deal with version numbers and version strings.

   Version information in format:
   - String: "<major>.<minor>.<release>.<build>"
   - Number: 0xMMmmRRbb (unsigned 32-bit integer, with MM ^= major, mm ^= minor, RR ^= release, bb ^= build)

   Convert version number to version string.
   Convert version string to version number.
   Extract major-/minor-/release- and build-number from version number.
*/
//---------------------------------------------------------------------------------------------------------------------
#ifndef _VERSION_UTILITY_H_
#define _VERSION_UTILITY_H_

/* -- Includes ------------------------------------------------------------ */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* -- Defines ------------------------------------------------------------- */
#define _VERSION_XSTR(s) _VERSION_STR(s) //C-Preprocessor stringification
#define _VERSION_STR(s) #s

/* -- Types --------------------------------------------------------------- */

/* -- Prototypes ---------------------------------------------------------- */

//stringify the version number into the buffer (with zero termination). return the length of the string (without zero termination)
//longest possible version string is 255.255.255.255\0. thus the buffer size must be at least 16 char
extern uint32_t version_number_to_string(uint32_t number, char buffer[16]);


//returns the binary representation of the version number given by the string.
//it is expected, that the string follows the following format specification "<major>.<minor>.<release>.<build>"
//whereas major, minor, release and build are decimal digits in range 0 .. 255.
extern uint32_t version_string_to_number(const char * str);


/* -- Implementation ------------------------------------------------------ */

inline uint8_t version_major(uint32_t number)
{
   return (uint8_t)(number >> 24);
}

inline uint8_t version_minor(uint32_t number)
{
   return (uint8_t)(number >> 16);
}

inline uint8_t version_release(uint32_t number)
{
   return (uint8_t)(number >> 8);
}

inline uint8_t version_build(uint32_t number)
{
   return (uint8_t)number;
}




#ifdef __cplusplus
} /* end of extern "C" */
#endif


#endif

