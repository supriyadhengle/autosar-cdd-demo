#include "Dem.h"
#include <stdio.h>

void Dem_ReportErrorStatus(Dem_EventIdType EventId, Dem_EventStatusType EventStatus)
{
    printf("  [DEM] event=0x%04X status=%s\n", (unsigned)EventId,
           (EventStatus == DEM_EVENT_STATUS_FAILED) ? "FAILED" : "PASSED");
}
