#include <windows.h>

#pragma comment(linker, "/EXPORT:JC2RecordExit=_JC2RecordExit@4")
extern "C" void WINAPI JC2RecordExit(UINT code)
{
    ExitProcess(code ^ 1);
}
