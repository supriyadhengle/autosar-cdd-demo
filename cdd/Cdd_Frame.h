/* Frame handling shared by the CDDs (demo version; the layout is invented, not a real chip's).
 *
 * Request (TX), 4 bytes:   [command byte 0, command byte 1, PEC high, PEC low]
 *                          PEC = 16-bit checksum over the 2 command bytes.
 * Answer (RX), 8 bytes:    [status word (2 bytes), value word (2 bytes), reserved word (2 bytes),
 *                           PEC high, PEC low]
 *                          PEC = 16-bit checksum over the 6 data bytes.
 * The chip ignores a request whose PEC is wrong, as real devices do.
 */
#ifndef CDD_FRAME_H
#define CDD_FRAME_H

#include "Std_Types.h"

#define CDD_FRAME_TX_LEN    4u     /* 2 bytes command + 2 bytes PEC */
#define CDD_FRAME_RX_LEN    8u     /* 6 bytes data + 2 bytes PEC */
#define CDD_FRAME_DATA_LEN  6u

uint16         Cdd_Frame_Pec16(const uint8 *Data, uint8 Length);
void           Cdd_Frame_BuildRequest(uint8 *Tx, uint8 Command, uint8 Parameter);
Std_ReturnType Cdd_Frame_CheckRequest(const uint8 *Tx);                 /* used by the simulated chips */
void           Cdd_Frame_BuildAnswer(uint8 *Rx, uint16 Value);          /* used by the simulated chips */
Std_ReturnType Cdd_Frame_CheckAnswer(const uint8 *Rx, uint16 *Value);   /* PEC ok and status word 0 */

#endif /* CDD_FRAME_H */
