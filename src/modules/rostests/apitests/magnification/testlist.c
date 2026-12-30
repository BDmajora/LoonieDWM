#define STANDALONE
#include <apitest.h>

extern void func_Capture(void);
extern void func_MagnifierWindow(void);

const struct test winetest_testlist[] =
{
    { "Capture", func_Capture },
    { "MagnifierWindow", func_MagnifierWindow },
    { 0, 0 }
};
