// Empty color profile library: the one of Wine 9 lacks functions that Qt links to
#include <windows.h>
__declspec(dllexport) BOOL WINAPI CloseColorProfile(HANDLE h){return TRUE;}
__declspec(dllexport) BOOL WINAPI GetColorProfileFromHandle(HANDLE h,BYTE*b,DWORD*s){ if(s)*s=0; return FALSE;}
__declspec(dllexport) HANDLE WINAPI OpenColorProfileW(void*p,DWORD a,DWORD b,DWORD c){return NULL;}
__declspec(dllexport) HANDLE WINAPI WcsCreateIccProfile(HANDLE h,DWORD o){return NULL;}
