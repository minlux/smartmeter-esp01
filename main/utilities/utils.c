//---------------------------------------------------------------------------------------------------------------------
/*!
   \file
   \brief Utility functions
*/
//---------------------------------------------------------------------------------------------------------------------


/* -- Includes ------------------------------------------------------------ */
#include <stdint.h>
#include <string.h>
#include "utils/utils.h"


/* -- Defines ------------------------------------------------------------- */

/* -- Types --------------------------------------------------------------- */

/* -- Global Variables ---------------------------------------------------- */
const char UTI_LOWER_HEX_DIGITS[16] =
{
   '0', '1', '2', '3', '4', '5', '6', '7',
   '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'
};
const char UTI_UPPER_HEX_DIGITS[16] =
{
   '0', '1', '2', '3', '4', '5', '6', '7',
   '8', '9', 'A', 'B', 'C', 'D', 'E', 'F'
};


//2 bits pre dit.
//          RES            DIT_5     DIT_4     DIT_3     DIT_2     DIT_1     DIT_0
// +-------------------+---------+---------+---------+---------+---------+---------+
// |       15:12       |  11:10  |   9:8   |   7:6   |   5:4   |   3:2   |   1:0   |
// +-------------------+---------+---------+---------+---------+---------+---------+
//DIT_x
//00 -> END
//01 -> 1 dit (Punkt)
//10 -> 3 dit (Strich)
//11 -> 7 dit (Pause dazwischen)
const uint16_t UTI_MORSE_ALPHABET[26 + 10] = //A-Z0-9<space>
{
   0x0009, //A (.-)
   0x0056, //B (-...)
   0x0066, //C (-.-.)
   0x0016, //D (-..)
   0x0001, //E (.)
   0x0065, //F (..-.)
   0x001A, //G (--.)
   0x0055, //H (....)
   0x0005, //I (..)
   0x00A9, //J (.---)
   0x0026, //K (-.-)
   0x0059, //L (.-..)
   0x000A, //M (--)
   0x0006, //N (-.)
   0x002A, //O (---)
   0x0069, //P (.--.)
   0x009A, //Q (--.-)
   0x0019, //R (.-.)
   0x0015, //S (...)
   0x0002, //T (-)
   0x0025, //U (..-)
   0x0095, //V (...-)
   0x0029, //W (.--)
   0x0096, //X (-..-)
   0x00A6, //Y (-.--)
   0x005A, //Z (--..)
   0x02AA, //0 (-----)
   0x02A9, //1 (.----)
   0x02A5, //2 (..---)
   0x0295, //3 (...--)
   0x0255, //4 (....-)
   0x0155, //5 (.....)
   0x0156, //6 (-....)
   0x015A, //7 (--...)
   0x016A, //8 (---..)
   0x01AA //9 (----.)
   //, 0x0003 //SPACE (       )
};


/* -- Function Prototypes ------------------------------------------------- */

/* -- Implementation ------------------------------------------------------ */



//alternative to the standard strcpy function.
//in contrast to the "original", this variant returns the number of the copied chars (without zero-termination)
unsigned int uti_strcpy(char * destination, const char * source)
{
   unsigned int len = 0;
   if (source != NULL)
   {
      char c;
      while ((c = *source++))
      {
         *destination++ = c;
         ++len;
      }
   }
   *destination = 0; //add zero termination to destination
   return len; //return number of chars copied (without the trailing zero)
}


//num must not be 0!!!
unsigned int uti_strncpy(char * destination, const char * source, unsigned int num)
{
   unsigned int len = 0;
   char c;

   //no source or no buffer
   if ((source == NULL) || ((int)num <= 0)) //signed interpretation of "num"!
   {
      return 0; //do nothing, if no buffer is given!
   }

   //copy from source to destination, but maximal num chars
   while ((c = *source++) && (len < num))
   {
      *destination++ = c;
      ++len;
   }
   //at least one bytes left for the zero termination?
   if (len < num)
   {
      *destination = 0; //add zero termination to destination
      return len; //return number of chars copied (without the trailing zero)
   }
   //otherwise: nothing left
   if (len > 0) //at least one char written?
   {
      --len; //overwrite the last char by a zero termination
      destination[-1] = 0;
      return len; //return number of chars copied (without the trailing zero)
   }
   //otherwise
   *destination = 0; //set zero termination
   return 0;
}


//write the ascii-hex representation of *num* bytes, given in *source* into the buffer given in *destination*
//each byte is separated by the *separator* character - which can also be 0, for the case if no separation is desired
//the resulting string in destination will be zero terminated.
//it returns the length of the resulting string (without the zero termination)
static unsigned int _uti_hexdump(char * destination, const uint8_t * source, unsigned int num, char separator, const char digits[16], int increment)
{
   unsigned int count = 0;
   if (num > 0) //at least one source byte
   {
      while (1)
      {
         unsigned int d = *source;
         source = source + increment; //increment is expected to by 1 or -1 -> move pointer forwared or backward
         destination[count++] = digits[d >> 4];
         destination[count++] = digits[d & 0xF];
         if (--num > 0) //at least one *more* source byte
         {
            if (separator != 0) //need to add an separator char?
            {
               destination[count++] = separator;
            }
            continue;
         }
         break; //otherwise, we are done
      }

   }
   destination[count] = 0; //zero termination
   return count; //return length of generated string
}

//write the ascii-hex representation of *num* bytes, given in *source* into the buffer given in *destination*
unsigned int uti_hexdump_lower(char * destination, const uint8_t * source, unsigned int num, char separator)
{
   return _uti_hexdump(destination, source, num, separator, UTI_LOWER_HEX_DIGITS, 1);
}
//as uti_hexdump_lower, but source bytes are read in reverse order
unsigned int uti_hexdump_reverse_lower(char * destination, const uint8_t * source, unsigned int num, char separator)
{
   return _uti_hexdump(destination, source, num, separator, UTI_LOWER_HEX_DIGITS, -1);
}

//write the ascii-hex representation of *num* bytes, given in *source* into the buffer given in *destination*
unsigned int uti_hexdump_upper(char * destination, const uint8_t * source, unsigned int num, char separator)
{
   return _uti_hexdump(destination, source, num, separator, UTI_UPPER_HEX_DIGITS, 1);
}
//as uti_hexdump_lower, but source bytes are read in reverse order
unsigned int uti_hexdump_reverse_upper(char * destination, const uint8_t * source, unsigned int num, char separator)
{
   return _uti_hexdump(destination, source, num, separator, UTI_UPPER_HEX_DIGITS, -1);
}


//find value (v) in list of comma separated values
//ignore leading whitespaces of the csv items.
//return (zero-based) index of v in csv. return -1 if v is not in csv
int uti_csv_index(const char * csv, const char * v)
{
   const char * start;
   const char * end;
   int index;
   char c;

   index = 0;
   start = csv;
   while (uti_is_whitespace(*start)) ++start;
   end = start;
   while ((c = *end) != 0) //until the end of the string
   {
      if (c == ',') //item delimiter
      {
         size_t len = (size_t)(end - start);
         if (len > 0)
         {
            int cmp = strncmp(start, v, len);
            if (cmp == 0) //item equals value ?
            {
               return index; //item found
            }
         }
         //otherwise ... try next item
         ++index;
         start = end + 1;
         while (uti_is_whitespace(*start)) ++start;
         end = start;
         continue;
      }
      ++end;
   }
   return -1; //not found
}




#if 0
//compare strings. ignore leading and trailing whitespaces of both strings
int uti_strcmp_iws(char * str1, const char * str2)
{
   //skip leading whitespaces
   while (uti_is_whitespace(*str1)) ++str1;
   while (uti_is_whitespace(*str2)) ++str2;
   //drop trailing whitespaces
   int len1 = strlen(str1);
   int len2 = strlen(str2);
   while ((len1 > 0) && uti_is_whitespace(str1[len1 - 1])) --len1;
   while ((len2 > 0) && uti_is_whitespace(str2[len2 - 1])) --len2;
   //do comparison
   int cmp = len1 - len2;
   if (cmp == 0)
   {
      return memcmp(str1, str2, len1);
   }
   return cmp;
}
#endif


//Bit-banding maps a complete word of memory onto a single bit in the bit-band region.
//Translate the given address of a bit (given by its data address and the respective bit offset)
//to its respective bit-banding address.
uint32_t * uti_translate_to_bitband_address(void * ptr, uint32_t bitOffset)
{
   uint32_t address = (uint32_t)ptr;
   if ((address & 0xFFF00000uL) == 0x20000000uL) //1st MB in SRAM
   {
      //bit banding address in SRAM
      uint32_t byteOffset = address - 0x20000000uL; //get address offset to SRAM base
      address = (32uL * byteOffset) + (4uL * bitOffset);
      return (uint32_t *)(0x22000000uL + address);
   }
   if ((address & 0xFFF00000uL) == 0x40000000uL) //1st MB in Peripheral
   {
      //bit banding address in Peripheral
      uint32_t byteOffset = address - 0x40000000uL; //get address offset to Peripheral base
      address = (32uL * byteOffset) + (4uL * bitOffset);
      return (uint32_t *)(0x42000000uL + address);
   }
   //otherwise
   return NULL;
}



//integer to decimal ascii
//add zero termination
//return number of chars (without the zero termination
int uti_int_to_decimal(char buffer[12], int32_t v)
{
   uint32_t value = (uint32_t)v;
   char decimal[12]; //max decimal size of a 32-bit value is 10 decimal digits + 1 sign-characer + zero-termination
   uint32_t len = 0;
   int minus = 0;

   if (value & (1uL << 31)) //negative value?
   {
      minus = 1;
      value = 0 - value; //make positive
   }

   //to ascii (in reverse order)
   while (value >= 10)
   {
      decimal[len++] = '0' + (value % 10);
      value = value / 10;
   }
   decimal[len++] = '0' + value;
   if (minus)
   {
      decimal[len++] = '-';
   }

   //swap into destination buffer
   for (uint32_t i = 0; i < len; ++i)
   {
      buffer[i] = decimal[len - i - 1];
   }
   buffer[len] = 0; //add zero termination
   return len;
}


//unsigned integer to decimal ascii
//add zero termination
//return number of chars (without the zero termination
int uti_uint_to_decimal(char buffer[12], uint32_t value)
{
   char decimal[12]; //max decimal size of a 32-bit value is 10 decimal digits + 1 sign-characer + zero-termination
   uint32_t len = 0;

   //to ascii (in reverse order)
   while (value >= 10)
   {
      decimal[len++] = '0' + (value % 10);
      value = value / 10;
   }
   decimal[len++] = '0' + value;

   //swap into destination buffer
   for (uint32_t i = 0; i < len; ++i)
   {
      buffer[i] = decimal[len - i - 1];
   }
   buffer[len] = 0; //add zero termination
   return len;
}



//Find in a (zero-terminated) string the string-value of a key-value pair, that follows json-notation.
//That means the key-value pair should look something like this: "foo": "bar".
//The key hast to be in quotation-marks followed by a colon. then there may be zero or multiple space-chars, followed by a string in quotation-marks.
//
//Parameter keyInQutationPlusColon must specify the key inclusive its surrounding quotation-marks and the following colon.
//for the example given above, the invokation should look something like this:
//```
// len = find_json_strval(str, "\"foo\":", &value);
//```
//
//If the key is found and has a proper string value (given in quotation-marks), the üarameter *value is set to to begin of the value (first value-char behind the leading quotation-mark)
//
//Returns
//- length of the value (without the encapsulating quotation-marks)
//- 0 if the key isn't found
unsigned int uti_find_json_strval(const char * str, const char * keyInQutationPlusColon, const char ** value)
{
   //get provisioning id
   const char * begin;
   const char * end;
   begin = strstr(str, keyInQutationPlusColon);
   if (begin != NULL)
   {
      begin += strlen(keyInQutationPlusColon); //go one char behind the the colon (':')
      while (*begin == ' ') ++begin; //swallow optional spaces between the key and the value
      if (*begin == '\"') //string value begins with quotation mark...
      {
         ++begin; //go one char further - to the actual begin
         //find the end of the string-value
         for (end = begin; *end != '\"'; ++end) //move forward to the trailing quotation mark
         {
            if (*end == 0) return 0; //end of string exception!
         }
         //otherwise - we have a finding...
         *value = begin;
         return (uint32_t)(end - begin); //return length of provisioning-id
      }
   }
   return 0; //not found
}


//convert an ascii hex digit to binary
//return -1 if the input chars isn't one of the expected digits [0-9A-Fa-f]
int uti_hex_to_bin(int c)
{
   if ((c >= '0') && (c <= '9')) return c - '0';
   if ((c >= 'A') && (c <= 'F')) return 10 + (c - 'A');
   if ((c >= 'a') && (c <= 'f')) return 10 + (c - 'a');
   return -1;
}


int uti_hexdump_to_bin(uint8_t * destination, const char * source, unsigned int num, char separator)
{
   int cnt = 0;
   while (num > 0)
   {
      unsigned int b;
      int c;
      //1st nibble
      c = uti_hex_to_bin(*source++);
      if (c < 0) break;
      b = c;
      //2nd nibble
      c = uti_hex_to_bin(*source++);
      if (c < 0) break;
      //combine
      b = (b << 4) | c;
      destination[cnt++] = (uint8_t)b;
      //seperator
      if (separator)
      {
         c = *source++;
         if (c != separator) break;
      }
   }
   return cnt;
}
