//---------------------------------------------------------------------------------------------------------------------
/*!
   \file
   \brief Utility functions
*/
//---------------------------------------------------------------------------------------------------------------------
#ifndef UTILS_DOT_H
#define UTILS_DOT_H

/* -- Includes ------------------------------------------------------------ */
#include <stdint.h>


#ifdef __cplusplus
extern "C" {
#endif


/* -- Defines and Macros -------------------------------------------------- */
#if 0
   //Unsigned extraction of a bitfield of given "width" out of "word", starting at bit position "lsb".
   //inline assembly, using ARM Cortex-M instruction set. "width" and "lsb" must be immediate constants.
   //note: this macro is using a language extension, to be able to return a value from a "({})" expresion (cf. Statements and Declarations in Expression)
   #define uti_get_bitfield(word, lsb, width) \
      ({ uint32_t _result; __asm("UBFX %0, %1, %[lsb], %[width]" : "=r"(_result) : "r"(word), [lsb]"I"(lsb), [width]"I"(width)); _result; })
#endif

#if 0
   //Rotate word right, by a (immediate const) number of bits.
   #define uti_rotate_right(word, immediate) \
      ({ uint32_t _result; __asm("ror %0, %1, %2" : "=r"(_result) : "r"(word), "I"(immediate)); _result; })
#endif


/* -- Types --------------------------------------------------------------- */


/* -- Global Variables ---------------------------------------------------- */
extern const char UTI_LOWER_HEX_DIGITS[16]; //0123456789abcdef
extern const char UTI_UPPER_HEX_DIGITS[16]; //0123456789ABCDEF
extern const uint16_t UTI_MORSE_ALPHABET[26 + 10]; //A-Z0-9

/* -- Prototypes ---------------------------------------------------------- */


//alternative to the standard strcpy function.
//in contrast to the "original", this variant returns the number of the copied chars (without zero-termination)
unsigned int uti_strcpy(char * destination, const char * source);


//alternative to the standard strncpy function.
//in contrast to the "original", this variant:
//- destination, source MUST NOT be NULL
//- num MUST NOT be 0
//- there is always a zero-termination written to destination (in case of "num-limit", the num-th char is '\0')
//- returns the number of the copied chars (without zero-termination)
unsigned int uti_strncpy(char * destination, const char * source, unsigned int num);


//write the ascii-hex representation of the *num* bytes, given in *source* into the buffer given in *destination*
//each byte is separated by the *separator* character - which can also be 0, for the case if no separation is desired
//the resulting string in destination will be zero terminated.
//it returns the length of the resulting string (without the zero termination)
unsigned int uti_hexdump_lower(char * destination, const uint8_t * source, unsigned int num, char separator);
unsigned int uti_hexdump_reverse_lower(char * destination, const uint8_t * source, unsigned int num, char separator); //source bytes are read in reverse order
unsigned int uti_hexdump_upper(char * destination, const uint8_t * source, unsigned int num, char separator);
unsigned int uti_hexdump_reverse_upper(char * destination, const uint8_t * source, unsigned int num, char separator); //source bytes are read in reverse order


//find value (v) in list of comma separated values
//ignore leading whitespaces of the csv items.
//return (zero-based) index of v in csv. return -1 if v is not in csv
int uti_csv_index(const char * csv, const char * v);


//Bit-banding maps a complete word of memory onto a single bit in the bit-band region.
//Translate the given address of a bit (given by its data address and the respective bit offset)
//to its respective bit-banding address.
uint32_t * uti_translate_to_bitband_address(void * ptr, uint32_t bitOffset);


#if 1 //requires utils_x.s
   //copy 1, 2 or 4 bytes resp. 8, 16 or 32 bit from value to destination.
   //Return 0, if num is not 1, 2 or 4 bytes
   //Otherwise, return (previousValue - value), which indicates if data was changed by this operation
   //Note: on return, R1 contains the previous value of *destination!
   uint32_t uti_memcpy_124(void * destination, uint32_t value, uint32_t num);


   //read-modify-write data - thread safe - with the given value, under a mask.
   //Return 0, if num is not 1, 2 or 4 bytes
   //Otherwise, return (previousValue - newValue), which indicates if data was changed by this operation
   //  with newValue =(previousValue & ~mask) | (value & mask)
   //Note: on return, R1 contains the previous value of *data!
   uint32_t uti_modify_124(void * data, uint32_t value, uint32_t mask, uint32_t num);
#endif


//convert integer to decimal ascii
//add zero termination
//return number of chars (without the zero termination
int uti_int_to_decimal(char buffer[12], int32_t v);
int uti_uint_to_decimal(char buffer[12], uint32_t value);


//Find in a (zero-terminated) string the string-value of a key-value pair, that follows json-notation.
//Eg: find a json sring that looks like this: {"foo":"bar"} -> len = uti_find_json_strval(json, "\"foo\":" &value);
//return pointer to the value and its length. return 0 if not found!
unsigned int uti_find_json_strval(const char * str, const char * keyInQutationPlusColon, const char ** value);


//convert an ascii hex digit to binary
//return -1 if the input chars isn't one of the expected digits [0-9A-Fa-f]
int uti_hex_to_bin(int c);


//parse a hexdump of bytes to binary.
//*source* is expected to a be a string containing *num* bytes, given as a sequence of ascii hex digits.
//there are always 2 digits per byte, seperated by an optional *seperator*
//the parsed data is written to *destination*.
//the function terminates when an unexpected char is found.
//it returns the number of completely parsed bytes
//
//For example: uti_hexdump_to_bin(buffer, "00-1D-63-8d-cc-24", 6, '-') will return 6
//For example: uti_hexdump_to_bin(buffer, "00-1d-63-8d-cc-2", 6, '-') will return 5 (as the last byte is not complete)
//For example: uti_hexdump_to_bin(buffer, "123456", 3, 0) will return 3
//For example: uti_hexdump_to_bin(buffer, "24 Nov 2023", 3, ' ') will return 1 (skip at unexpected char)
//For example: uti_hexdump_to_bin(buffer, "Hello World", (uint32_t)-1, ' ') will return 0 (skip at unexpected char)
//For example: uti_hexdump_to_bin(buffer, "001D638dcc24", (uint32_t)-1, 0) will return 6 (skip at unexpected char, especially at zero termination)
int uti_hexdump_to_bin(uint8_t * destination, const char * source, unsigned int num, char separator);


/* -- Implementation ------------------------------------------------------ */


//see https://en.cppreference.com/w/cpp/string/byte/isspace
// -0x09: horizontal tab ('\t')
// -0x0A: line feed ('\n')
// -0x0B: vertical tab ('\v')
// -0x0C: form feed ('\f')
// -0x0D: carriage return ('\r')
// -0x20: space (' ')
static inline int uti_is_whitespace(char c)
{
   if (((c >= 0x09) && (c <= 0x0D)) || (c == 0x20)) return 1;
   return 0;
}




//try to a aquire a byte semaphore.
//if the byte pointed by "semaphore" is zero, write "lock" into it. Return 0 to indicate success!
//otherwise, return 1 to indicate fail!
#if 1
   //use ARM Cortex-M load-/store-exclusive instructions to be thread safe
   inline int uti_aquire_byte_semaphore(uint8_t * semaphore, uint32_t lock)
   {
      uint32_t err = 1;
      __asm("LDREXB   %0, [%1]      \n"
            "CMP      %0, #0        \n"
            "IT       eq            \n"
            "STREXBeq %0, %2, [%1]  \n"
      : "=&r"(err) : "r"(semaphore), "r"(lock)); //when this statement returns 0, it is guaranteed, that no other thread as modified the semaphore between load-and-store
      return err;
   }
#else
   //dummy - ANSI C, but not thread safe!!!
   inline int uti_aquire_byte_semaphore(uint8_t * semaphore, uint32_t lock)
   {
      uint32_t s = *semaphore;
      if (s == 0)
      {
         *s = lock;
         return 0;
      }
      return 1;
   }
#endif


//translate ASCII char into morse pattern
static inline uint16_t uti_get_morse_pattern(char c)
{
   //0-9
   if ((c >= '0') && (c <= '9'))
   {
      return UTI_MORSE_ALPHABET[26 + (c - '0')];
   }
   //A-Z a-z
   c = c | 0x20; //to lower-case
   if ((c >= 'a') && (c <= 'z'))
   {
      return UTI_MORSE_ALPHABET[(c - 'a')];
   }
   //otherwise
   return 0;
}


#ifdef __cplusplus
} /* end of extern "C" */
#endif


#endif

