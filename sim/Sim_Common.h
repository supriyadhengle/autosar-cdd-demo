/* Parts shared by the two simulated chips.
 *
 * IMPORTANT: the frame format is INVENTED for this demo (see cdd/Cdd_Frame.h):
 * request 4 bytes (2 bytes command + 2 bytes PEC), answer 8 bytes (6 bytes data + 2 bytes PEC).
 * Real devices use their own commands, data layout and PEC; see the data sheet.
 * The simulated chips use the same PEC routine as the CDDs, as a real chip does the same math in hardware.
 */
#ifndef SIM_COMMON_H
#define SIM_COMMON_H

#include "Std_Types.h"
#include "Cdd_Frame.h"

#define SIM_TX_LEN  CDD_FRAME_TX_LEN
#define SIM_RX_LEN  CDD_FRAME_RX_LEN

#endif /* SIM_COMMON_H */
