#include "Spi.h"
#include "CellMonitorChip.h"

/* The stub forwards the transfer to the simulated chip instead of real hardware. */
Std_ReturnType Spi_SyncTransmit(
    uint8 Sequence, const uint8 *TxBuffer, uint8 *RxBuffer, uint16 Length)
{
    if ((Sequence != SPI_SEQ_CELLMON) 
       || (TxBuffer == 0)
       || (RxBuffer == 0)
       || (Length != CELLMON_FRAME_LEN))
    {
        return E_NOT_OK;
    }
    return SimChip_Transfer(TxBuffer, RxBuffer);
}
