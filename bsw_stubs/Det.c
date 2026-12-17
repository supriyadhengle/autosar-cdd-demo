#include "Det.h"
#include <stdio.h>

static unsigned int Det_ErrorCount = 0u;

void Det_ReportError(uint16 ModuleId, uint8 InstanceId, uint8 ApiId, uint8 ErrorId)
{
    Det_ErrorCount++;
    printf("  [DET] module=%u instance=%u api=0x%02X error=0x%02X\n",
           (unsigned)ModuleId, (unsigned)InstanceId, (unsigned)ApiId, (unsigned)ErrorId);
}

unsigned int Det_GetErrorCount(void)
{
    return Det_ErrorCount;
}
