#pragma once

#include <Windows.h>

namespace diagnostics
{
void Start(void* volatile* exitSlot, const wchar_t* path);

class Stage
{
public:
    explicit Stage(const char* name);
    ~Stage();
    Stage(const Stage&) = delete;
    Stage& operator=(const Stage&) = delete;

private:
    const char* previous;
};
}
