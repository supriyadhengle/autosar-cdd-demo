/* Stub of the AUTOSAR Diagnostic Event Manager. Production errors are printed. */
#ifndef DEM_H
#define DEM_H

#include "Std_Types.h"

typedef uint16 Dem_EventIdType;
typedef uint8  Dem_EventStatusType;

#define DEM_EVENT_STATUS_PASSED  0u
#define DEM_EVENT_STATUS_FAILED  1u

void Dem_ReportErrorStatus(Dem_EventIdType EventId, Dem_EventStatusType EventStatus);

#endif /* DEM_H */
