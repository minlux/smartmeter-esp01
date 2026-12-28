//---------------------------------------------------------------------------------------------------------------------
/*!
   \file
   \brief Wrapper for data objects exchanged in appliance services.
*/
//---------------------------------------------------------------------------------------------------------------------
#ifndef CJSON_PTR_H_
#define CJSON_PTR_H_

/* -- Includes ------------------------------------------------------------ */
#include <stdint.h>
#include <string.h>
#include <limits.h>
#include <math.h>
#include <cstddef> //nullptr, nullptr_t
#include "cJSON.h"


/* -- Defines ------------------------------------------------------------- */

/* -- Types --------------------------------------------------------------- */
class ConstCjsonPtr;
class CjsonPtr;
class CjsonObject;
class CjsonArray;


//helper class that automatically takes care to free the dynamically allocated memory
class CjsonPtrStr
{
friend class ConstCjsonPtr;
private:
   CjsonPtrStr(char * str) : str(str) { }
   CjsonPtrStr(const CjsonPtrStr&) = delete; //not copyable
   CjsonPtrStr& operator=(const CjsonPtrStr&) = delete; //not copyable

public:
   CjsonPtrStr(CjsonPtrStr&& rhs) { this->str = rhs.str; rhs.str = NULL; } //move constructor
   CjsonPtrStr& operator=(CjsonPtrStr&& rhs) { this->str = rhs.str; rhs.str = NULL; return *this; } //move assignment
   ~CjsonPtrStr() { if (str) cJSON_free(str); }

   inline operator const char *() const { return str ? str : ""; } //cast to const char *
   inline const char * cstr() const { return str ? str : ""; }
   inline unsigned int length() const { return str ? strlen(str) : 0; }

private:
   char * str;
};


//C++ class to manage cJSON pointer (similar like std::unique_ptr, but specifiy for some use-case)
class ConstCjsonPtr
{
public:
   ConstCjsonPtr() { _ptr = nullptr; }
   ConstCjsonPtr(const cJSON * json) { _ptr = (cJSON *)json; }
   inline operator bool() const { return (_ptr != nullptr); } //check if object is valid
   inline const cJSON * json() const { return (const cJSON *)((uintptr_t)_ptr & ~1uL); } //get read-only pointer (bit 0 clear)


   int saveToFile(const char * filename);


   //stringify _ptr object into a preallocated buffer (of given size)
   //return the length of the resulting string
   uint32_t toString(char * buffer, uint32_t size) const
   {
      *buffer = 0; //preset string termination
      if (_ptr)
      {
         cJSON_PrintPreallocated((cJSON *)json(), buffer, size, 0); //print into buffer (compact formated)
         return (uint32_t)strlen(buffer); //retrun the strings length
      }
      return 0; //otherwise
   }

   //return the length of the string returnd by "toString()" (without the final zero termination)
   // uint32_t stringLength() const
   // {
   //    return 0; //todo
   // }


   //print json object into dynamic memory
   CjsonPtrStr toDynamicString() const
   {
      constexpr unsigned int memgrow = 2048; //alloc dynamic memory in chunks of this size; higher value reduce reallocation effort but may waste unused memory
      return CjsonPtrStr(cJSON_PrintBuffered((cJSON *)json(), memgrow, 0)); //print in compact format
   }




   inline bool exists(const char * key) const
   {
      cJSON * item = cJSON_GetObjectItemCaseSensitive(json(), key);
      return (item != nullptr);
   }

   inline bool isUndef(const char * key) const
   {
      cJSON * item = cJSON_GetObjectItemCaseSensitive(json(), key);
      return (item == nullptr);
   }

   inline bool isNull(const char * key) const
   {
      cJSON * item = cJSON_GetObjectItemCaseSensitive(json(), key);
      if (item)
      {
         return (item->type == cJSON_NULL);
      }
      return false;
   }

   inline bool isUndefOrNull(const char * key) const
   {
      cJSON * item = cJSON_GetObjectItemCaseSensitive(json(), key);
      if (item)
      {
         return (item->type == cJSON_NULL);
      }
      return true;
   }


   inline bool isBoolean(const char * key) const
   {
      cJSON * item = cJSON_GetObjectItemCaseSensitive(json(), key);
      if (item)
      {
         return (item->type == cJSON_False) || (item->type == cJSON_True);
      }
      return false;
   }

   inline bool getBooleanValue(const char * key) const
   {
      cJSON * item = cJSON_GetObjectItemCaseSensitive(json(), key);
      if (item)
      {
         if ((item->type == cJSON_False) || (item->type == cJSON_True))
         {
            return (bool)(item->valueint);
         }
      }
      return false;
   }


   inline bool isString(const char * key) const
   {
      cJSON * item = cJSON_GetObjectItemCaseSensitive(json(), key);
      if (item)
      {
         return (item->type == cJSON_String);
      }
      return false;
   }

   inline const char * getStringValue(const char * key) const
   {
      cJSON * item = cJSON_GetObjectItemCaseSensitive(json(), key);
      if (item)
      {
         if (item->type == cJSON_String)
         {
            return item->valuestring;
         }
      }
      return nullptr;
   }


   inline bool isNumber(const char * key) const
   {
      cJSON * item = cJSON_GetObjectItemCaseSensitive(json(), key);
      if (item)
      {
         return (item->type == cJSON_Number);
      }
      return false;
   }

   inline int getIntegerValue(const char * key) const
   {
      cJSON * item = cJSON_GetObjectItemCaseSensitive(json(), key);
      if (item)
      {
         if (item->type == cJSON_Number)
         {
            return item->valueint;
         }
      }
      return 0;
   }

   inline double getDoubleValue(const char * key) const
   {
      cJSON * item = cJSON_GetObjectItemCaseSensitive(json(), key);
      if (item)
      {
         if (item->type == cJSON_Number)
         {
            return item->valuedouble;
         }
      }
      return 0;
   }


   inline ConstCjsonPtr getChildObject(const char * key) const
   {
      cJSON * item = cJSON_GetObjectItemCaseSensitive(json(), key);
      if (item)
      {
         if (item->type == cJSON_Object)
         {
            return ConstCjsonPtr(item);
         }
      }
      return ConstCjsonPtr();
   }


protected:
   friend CjsonPtr;
   friend CjsonObject;
   friend CjsonArray;
   cJSON * _ptr;
};





class CjsonPtr : public ConstCjsonPtr
{
private:
   //bit0 marks wheather the ownership of "_ptr" to this object.
   //- if bit0 = 0: "_ptr" doesn't belong to this object.
   //- if bit1 = 1: "_ptr" belongs to this object
   static inline cJSON * markOwnership(cJSON * json) { return (json ? (cJSON *)((uintptr_t)json | 1u) : nullptr); }

protected:
   inline bool owner() const { return (((uintptr_t)_ptr & 1u) != 0); } //check if i am owner of _ptr

public:
// protected:
   CjsonPtr() : ConstCjsonPtr() { }
   CjsonPtr(cJSON * json) { _ptr = markOwnership(json); } //get and own json
   CjsonPtr(const cJSON * json) : ConstCjsonPtr(json) { }
   CjsonPtr(const ConstCjsonPtr& json) : ConstCjsonPtr(json._ptr) { }
   CjsonPtr(const char * str) { _ptr = markOwnership(cJSON_Parse(str)); } //from string. take ownership

   CjsonPtr(const CjsonPtr&) = delete; //not copyable
   CjsonPtr& operator=(const CjsonPtr&) = delete; //not copyable

   CjsonPtr(CjsonPtr&& rhs) { this->_ptr = rhs._ptr; rhs._ptr = nullptr; } //move constructor
   inline CjsonPtr& operator=(CjsonPtr&& rhs) { if (owner()) cJSON_Delete(ptr()); this->_ptr = rhs._ptr; rhs._ptr = nullptr; return *this; } //move assignment

   ~CjsonPtr() { if (owner()) cJSON_Delete(ptr()); }

   inline cJSON * ptr() { return (cJSON *)((uintptr_t)_ptr & ~1uL); } //get read-write pointer (bit 0 clear)
   inline cJSON * release() { cJSON * j = (owner() ? ptr() : nullptr); _ptr = nullptr; return j; } //if i am owner of the json, move it to caller, otherwise return null. in every case, the json is gone afterwards
   inline CjsonPtr&& move() { return (CjsonPtr&&)*this; }

   int loadFromFile(const char * filename);


#if 1 //TBD - brauche ich das wirklich?
   //add a number (of given precision) to json object
   //the limitiation of this function is: the value of the number incl. its precision digits must fit into a 32-bit integer!!!
   static cJSON * cJSON_AddNum32ToObject(cJSON * const object, const char * const name, const double num32, uint32_t precision, bool trimTrailingZeros = true)
   {
      double number = num32;
      int32_t valueint;
      char decimal[32];

      //--------------------------------------------
      //"power-up" the number by the given precision
      //--------------------------------------------
      for (uint32_t power = 0; power < precision; ++power)
      {
         number = number * 10.0;
      }
      number = round(number);

      //-----------------------------------------------------------------------
      //get the integer representation of the product (with min/max-saturation)
      //-----------------------------------------------------------------------
      if (number >= (double)INT_MAX)
      {
         valueint = INT_MAX;
      }
      else if (number <= (double)INT_MIN)
      {
         valueint = INT_MIN;
      }
      else
      {
         valueint = (int32_t)number;
      }

      //---------------------------
      //convert into decimal string
      //---------------------------
      uint32_t value = (uint32_t)valueint;
      uint32_t len = 0;
      int minus = 0;
      if (value & (1uL << 31)) //negative value?
      {
         minus = 1;
         value = -value; //make positive
      }
      //to ascii (in reverse order)
      uint32_t power = precision;
      while ((value >= 10) || (power > 0))
      {
         decimal[len++] = '0' + (value % 10);
         if (len == precision)
         {
            decimal[len++] = '.'; //add decimal point
         }
         value = value / 10;
         if (power > 0) --power;
      }
      decimal[len++] = '0' + value;
      if (minus)
      {
         decimal[len++] = '-';
      }
      //swap buffer content
      for (uint32_t i = 0; i < (len / 2); ++i)
      {
         char tmp = decimal[i];
         decimal[i] = decimal[len - i - 1];
         decimal[len - i - 1] = tmp;
      }
      decimal[len] = 0; //add zero termination

      //------------------------------
      //trim trailing zeros (optional)
      //------------------------------
      if (trimTrailingZeros && (precision > 0))
      {
         while (precision > 0)
         {
            if (decimal[len - 1] == '0')
            {
               decimal[--len] = 0;
               --precision;
               continue;
            }
            goto _trimTrailingZerosEnd;
         }
         if (decimal[len - 1] == '.')
         {
            decimal[--len] = 0;
         }
      }
_trimTrailingZerosEnd:

      //-------------------------------------------
      //add number as new item to json object
      //-------------------------------------------
      cJSON * item = cJSON_AddRawToObject(object, name, decimal); //add "raw string" as new item to json object
      if(item)
      {
         //patch to number type
         //item->type = cJSON_Number; //no!!!
         //store int and double value
         item->valuedouble = num32;
         item->valueint = (int)num32;
      }
      return item;
   }
#endif

   bool setStringValue(const char * key, const char * value)
   {
      cJSON * obj = ptr();
      if (obj != nullptr)
      {
         cJSON_DeleteItemFromObjectCaseSensitive(obj, key);
         if (value != nullptr)
         {
            cJSON_AddStringToObject(obj, key, value);
         }
         else
         {
            cJSON_AddNullToObject(obj, key);
         }
         return true;
      }
      return false;
   }


   bool setIntegerValue(const char * key, int value)
   {
      cJSON * obj = ptr();
      if (obj != nullptr)
      {
         cJSON_DeleteItemFromObjectCaseSensitive(obj, key);
         cJSON_AddNumberToObject(obj, key, value);
         return true;
      }
      return false;
   }


   bool setBooleanValue(const char * key, bool value)
   {
      cJSON * obj = ptr();
      if (obj != nullptr)
      {
         cJSON_DeleteItemFromObjectCaseSensitive(obj, key);
         cJSON_AddBoolToObject(obj, key, value);
         return true;
      }
      return false;
   }
};



class CjsonObject : public CjsonPtr
{
public:
   CjsonObject() : CjsonPtr(cJSON_CreateObject()) { }

   CjsonObject(const CjsonObject&) = delete; // Copy constructor (not copyable)
   CjsonObject& operator=(const CjsonObject&) = delete; // Copy assignment operator (not copyable)

   CjsonObject(CjsonObject&& rhs) { this->_ptr = rhs._ptr; rhs._ptr = nullptr; } //move constructor
   CjsonObject& operator=(CjsonObject&& rhs) { if (owner()) cJSON_Delete(ptr()); this->_ptr = rhs._ptr; rhs._ptr = nullptr; return *this; } //move assignment

   inline CjsonObject& add(const char * key, int value)
   {
      cJSON_AddNumberToObject(this->ptr(), key, value);
      return *this;
   }

   inline CjsonObject& add(const char * key, unsigned int value)
   {
      cJSON_AddNumberToObject(this->ptr(), key, value);
      return *this;
   }

   inline CjsonObject& add(const char * key, double value)
   {
      cJSON_AddNumberToObject(this->ptr(), key, value);
      return *this;
   }

   inline CjsonObject& add(const char * key, double value, uint32_t precision)
   {
      cJSON_AddNum32ToObject(this->ptr(), key, value, precision, true); //trim trailing zeros
      return *this;
   }

   inline CjsonObject& add(const char * key, const char * value)
   {
      cJSON_AddStringToObject(this->ptr(), key, value);
      return *this;
   }

   inline CjsonObject& add(const char * key, bool value)
   {
      cJSON_AddBoolToObject(this->ptr(), key, (int)value);
      return *this;
   }

   inline CjsonObject& add(const char * key, nullptr_t nul)
   {
      cJSON_AddNullToObject(this->ptr(), key);
      return *this;
   }

   inline CjsonObject& addRaw(const char * key, const char * value)
   {
      cJSON_AddRawToObject(this->ptr(), key, value);
      return *this;
   }

   inline CjsonObject& add(const char * key, CjsonObject&& child)
   {
      cJSON_AddItemToObject(this->ptr(), key, child.release());
      return *this;
   }

   CjsonObject& add(const char * key, CjsonArray&& child);
};



class CjsonArray : public CjsonPtr
{
public:
   CjsonArray() : CjsonPtr(cJSON_CreateArray()) { }

   CjsonArray(const CjsonArray&) = delete; // Copy constructor (not copyable)
   CjsonObject& operator=(const CjsonObject&) = delete; // Copy assignment operator (not copyable)

   CjsonArray(CjsonArray&& rhs) { this->_ptr = rhs._ptr; rhs._ptr = nullptr; } //move constructor
   CjsonArray& operator=(CjsonArray&& rhs) { if (owner()) cJSON_Delete(ptr()); this->_ptr = rhs._ptr; rhs._ptr = nullptr; return *this; } //move assignment

   CjsonArray& add(CjsonObject&& child);

   inline CjsonArray& add(int value)
   {
      cJSON_AddItemToArray(this->ptr(), cJSON_CreateNumber(value));
      return *this;
   }

   inline CjsonArray& add(unsigned int value)
   {
      cJSON_AddItemToArray(this->ptr(), cJSON_CreateNumber(value));
      return *this;
   }

   inline CjsonArray& add(double value)
   {
      cJSON_AddItemToArray(this->ptr(), cJSON_CreateNumber(value));
      return *this;
   }
};









/* -- Global Variables ---------------------------------------------------- */

/* -- Function Prototypes ------------------------------------------------- */

/* -- Implementation ------------------------------------------------------ */




#endif
