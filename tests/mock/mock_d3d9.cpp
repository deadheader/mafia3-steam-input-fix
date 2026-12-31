// Stand-in for the d3d9.dll that sits in the prefix's system32 (under Proton that is
// DXVK's native DLL). One export with a real name and a recognisable return value,
// enough to check that the ASI loader forwards calls when it takes the d3d9.dll name.
#include <windows.h>

extern "C" __declspec(dllexport) DWORD WINAPI D3DPERF_GetStatus(void) { return 0x4D33; }
