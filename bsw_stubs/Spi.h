/* Stub of the AUTOSAR SPI handler/driver interface (MCAL side).
 * On a real ECU this is provided by the MCAL (e.g. Aurix iLLD / vendor Spi driver). */
#ifndef SPI_H
#define SPI_H

#include "Std_Types.h"

#define SPI_SEQ_CELLMON  0u

Std_ReturnType Spi_SyncTransmit(
    uint8 Sequence, const uint8 *TxBuffer, uint8 *RxBuffer, uint16 Length);

#endif /* SPI_H */
