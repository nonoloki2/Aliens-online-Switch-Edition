#include "gl.h"

#define AOGL_DEF(ret, name, args) PFN_##name name;
AOGL_FUNCS(AOGL_DEF)
#undef AOGL_DEF

int aogl_load(void *(*getproc)(const char *), const char **missing)
{
#define AOGL_LOAD(ret, name, args) \
    name = (PFN_##name)getproc(#name); \
    if (!name) { if (missing) *missing = #name; return -1; }
    AOGL_FUNCS(AOGL_LOAD)
#undef AOGL_LOAD
    return 0;
}
