/* Stub of the AUTOSAR Default Error Tracer. Development errors are printed. */
#ifndef DET_H
#define DET_H

#include "Std_Types.h"

#define DET_E_UNINIT       0x01u
#define DET_E_PARAM_POINTER 0x02u
#define DET_E_PARAM_VALUE  0x03u
#define DET_E_INVALID_TRANSITION 0x04u

void Det_ReportError(uint16 ModuleId, uint8 InstanceId, uint8 ApiId, uint8 ErrorId);

#endif /* DET_H */
