#include "Spi.h"
#include "Sim_CellMonitor.h"
#include "Sim_PackMonitor.h"

static const Spi_DataBufferType *Spi_EbSrc[SPI_NUM_CHANNELS];
static Spi_DataBufferType       *Spi_EbDes[SPI_NUM_CHANNELS];
static Spi_SeqResultType         Spi_SeqResult[SPI_NUM_SEQUENCES];
static uint8                     Spi_BusyLeft[SPI_NUM_SEQUENCES];
static uint8                     Spi_ConfiguredDelay[SPI_NUM_SEQUENCES];

void Spi_Stub_Reset(void)
{
    uint8 i;
    for (i = 0u; i < SPI_NUM_CHANNELS; i++) {
        Spi_EbSrc[i] = 0;
        Spi_EbDes[i] = 0;
    }
    for (i = 0u; i < SPI_NUM_SEQUENCES; i++) {
        Spi_SeqResult[i] = SPI_SEQ_OK;
        Spi_BusyLeft[i] = 0u;
        Spi_ConfiguredDelay[i] = 0u;
    }
}

void Spi_Stub_SetBusyCycles(Spi_SequenceType Sequence, uint8 Cycles)
{
    if (Sequence < SPI_NUM_SEQUENCES) {
        Spi_ConfiguredDelay[Sequence] = Cycles;
    }
}

Std_ReturnType Spi_SetupEB(Spi_ChannelType Channel, const Spi_DataBufferType *SrcDataBufferPtr,
                           Spi_DataBufferType *DesDataBufferPtr, Spi_NumberOfDataType Length)
{
    Spi_SequenceType seq;

    if (Channel >= SPI_NUM_CHANNELS) {
        return E_NOT_OK;
    }
    /* TX channels (even numbers) carry the request, RX channels (odd numbers) the answer */
    if (Length != (((Channel % 2u) == 0u) ? SIM_TX_LEN : SIM_RX_LEN)) {
        return E_NOT_OK;
    }
    seq = (Spi_SequenceType)(Channel / 2u);
    if (Spi_SeqResult[seq] == SPI_SEQ_PENDING) {
        return E_NOT_OK;                    /* buffers cannot be changed while the sequence runs */
    }
    Spi_EbSrc[Channel] = SrcDataBufferPtr;
    Spi_EbDes[Channel] = DesDataBufferPtr;
    return E_OK;
}

Std_ReturnType Spi_AsyncTransmit(Spi_SequenceType Sequence)
{
    if (Sequence >= SPI_NUM_SEQUENCES) {
        return E_NOT_OK;
    }
    if (Spi_SeqResult[Sequence] == SPI_SEQ_PENDING) {
        return E_NOT_OK;                    /* sequence already running */
    }
    if ((Spi_EbSrc[Sequence * 2u] == 0) || (Spi_EbDes[(Sequence * 2u) + 1u] == 0)) {
        return E_NOT_OK;                    /* SetupEB was not called for both channels */
    }
    Spi_SeqResult[Sequence] = SPI_SEQ_PENDING;
    Spi_BusyLeft[Sequence] = Spi_ConfiguredDelay[Sequence];
    return E_OK;
}

Spi_SeqResultType Spi_GetSequenceResult(Spi_SequenceType Sequence)
{
    if (Sequence >= SPI_NUM_SEQUENCES) {
        return SPI_SEQ_FAILED;
    }
    return Spi_SeqResult[Sequence];
}

Std_ReturnType Spi_Cancel(Spi_SequenceType Sequence)
{
    if (Sequence >= SPI_NUM_SEQUENCES) {
        return E_NOT_OK;
    }
    if (Spi_SeqResult[Sequence] == SPI_SEQ_PENDING) {
        Spi_SeqResult[Sequence] = SPI_SEQ_CANCELED;
        Spi_BusyLeft[Sequence] = 0u;
    }
    return E_OK;
}

/* One bus: only the highest-numbered pending sequence is served per call. */
void Spi_MainFunction_Handling(void)
{
    uint8 s;
    Spi_SequenceType seq;

    for (s = SPI_NUM_SEQUENCES; s > 0u; s--) {
        seq = (Spi_SequenceType)(s - 1u);
        if (Spi_SeqResult[seq] != SPI_SEQ_PENDING) {
            continue;
        }
        if (Spi_BusyLeft[seq] > 0u) {
            Spi_BusyLeft[seq]--;
            return;
        }
        /* "Hardware" finishes the transfer now */
        /* Each sequence is wired to its own chip: sequence 0 = cell monitor, sequence 1 = pack monitor */
        if (((seq == SPI_SEQ_CELLMON) ? SimCellMon_Transfer(Spi_EbSrc[seq * 2u], Spi_EbDes[(seq * 2u) + 1u])
                                      : SimPackMon_Transfer(Spi_EbSrc[seq * 2u], Spi_EbDes[(seq * 2u) + 1u])) == E_OK) {
            Spi_SeqResult[seq] = SPI_SEQ_OK;
        } else {
            Spi_SeqResult[seq] = SPI_SEQ_FAILED;
        }
        return;
    }
}
