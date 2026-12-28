//Stubs to prevent linking against real implementation in libgcc, which costs about 10kB
#include "esp_system.h"


void _Unwind_Dummy(void)
{
    //this function my be called by main, to enforce linking to this object file!
}

void _Unwind_Resume(void)
{
    esp_restart();
}

void _Unwind_Resume_or_Rethrow(void)
{
    esp_restart();
}

void _Unwind_RaiseException(void)
{
    esp_restart();
}

void _Unwind_DeleteException(void)
{
    esp_restart();
}

void _Unwind_SetIP(void)
{
    esp_restart();
}

void _Unwind_SetGR(void)
{
    esp_restart();
}

void _Unwind_GetIPInfo(void)
{
    esp_restart();
}

void _Unwind_GetLanguageSpecificData(void)
{
    esp_restart();
}

void _Unwind_GetRegionStart(void)
{
    esp_restart();
}

void _Unwind_GetDataRelBase(void)
{
    esp_restart();
}

void _Unwind_GetTextRelBase(void)
{
    esp_restart();
}

