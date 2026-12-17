#include "Cdd_Frame.h"

/* 16-bit PEC, polynomial 0x1021, start value 0xFFFF (a stand-in for the real PEC algorithm of a chip) */
uint16 Cdd_Frame_Pec16(const uint8 *Data, uint8 Length)
{
    uint16 pec = 0xFFFFu;
    uint8 i;
    uint8 bit;

    for (i = 0u; i < Length; i++) {
        pec ^= (uint16)((uint16)Data[i] << 8);
        for (bit = 0u; bit < 8u; bit++) {
            if ((pec & 0x8000u) != 0u) {
                pec = (uint16)((uint16)(pec << 1) ^ 0x1021u);
            } else {
                pec = (uint16)(pec << 1);
            }
        }
    }
    return pec;
}

void Cdd_Frame_BuildRequest(uint8 *Tx, uint8 Command, uint8 Parameter)
{
    uint16 pec;

    Tx[0] = Command;
    Tx[1] = Parameter;
    pec = Cdd_Frame_Pec16(Tx, 2u);
    Tx[2] = (uint8)(pec >> 8);
    Tx[3] = (uint8)(pec & 0xFFu);
}

Std_ReturnType Cdd_Frame_CheckRequest(const uint8 *Tx)
{
    uint16 pec = Cdd_Frame_Pec16(Tx, 2u);
    return ((Tx[2] == (uint8)(pec >> 8)) && (Tx[3] == (uint8)(pec & 0xFFu))) ? E_OK : E_NOT_OK;
}

void Cdd_Frame_BuildAnswer(uint8 *Rx, uint16 Value)
{
    uint16 pec;

    Rx[0] = 0x00u;                             /* status word: no chip-internal fault */
    Rx[1] = 0x00u;
    Rx[2] = (uint8)(Value >> 8);               /* value word */
    Rx[3] = (uint8)(Value & 0xFFu);
    Rx[4] = 0x00u;                             /* reserved word */
    Rx[5] = 0x00u;
    pec = Cdd_Frame_Pec16(Rx, CDD_FRAME_DATA_LEN);
    Rx[6] = (uint8)(pec >> 8);
    Rx[7] = (uint8)(pec & 0xFFu);
}

Std_ReturnType Cdd_Frame_CheckAnswer(const uint8 *Rx, uint16 *Value)
{
    uint16 pec = Cdd_Frame_Pec16(Rx, CDD_FRAME_DATA_LEN);

    if ((Rx[6] != (uint8)(pec >> 8)) || (Rx[7] != (uint8)(pec & 0xFFu))) {
        return E_NOT_OK;                       /* data integrity: PEC wrong */
    }
    if ((Rx[0] != 0x00u) || (Rx[1] != 0x00u)) {
        return E_NOT_OK;                       /* the chip reports an internal fault */
    }
    *Value = (uint16)(((uint16)Rx[2] << 8) | Rx[3]);
    return E_OK;
}
