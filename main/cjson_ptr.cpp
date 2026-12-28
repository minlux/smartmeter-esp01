//---------------------------------------------------------------------------------------------------------------------
/*!
   \file
   \brief Wrapper for data objects exchanged in appliance services.
*/
//---------------------------------------------------------------------------------------------------------------------


/* -- Includes ------------------------------------------------------------ */
#include <stdio.h>
#include <stdlib.h>
#include "cjson_ptr.h"


/* -- Defines ------------------------------------------------------------- */

/* -- Types --------------------------------------------------------------- */

/* -- (Module-)Global Variables ------------------------------------------- */

/* -- Function Prototypes ------------------------------------------------- */

/* -- Implementation ------------------------------------------------------ */


CjsonObject& CjsonObject::add(const char * key, CjsonArray&& child)
{
   cJSON_AddItemToObject(this->ptr(), key, child.release());
   return *this;
}


CjsonArray& CjsonArray::add(CjsonObject&& child)
{
   cJSON_AddItemToArray(this->ptr(), child.release());
   return *this;
}

