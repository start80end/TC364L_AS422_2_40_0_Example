/**
 * @file Sbc_SPI_Control.c
 * @brief TLE9263-3BQX SBC Mode Control Implementation (Asynchronous SPI).
 * 
 * Target: AURIX TC364 + TLE9263-3BQX
 * 
 * [SPI Protocol Highlights]
 * - Interface: QSPI3 (Master), Asynchronous (DMA-based)
 * - TLE9263 Protocol: 16-bit frames, LSB First bit order.
 * - Normal Mode Bit Pattern: 00b (Bits 7:6 in M_S_CTRL).
 * - Atomic Writes: Preferred over Read-Modify-Write to avoid RMW side-effects.
 */

#include "Spi.h"
#include "Spi_PBcfg.h"
#include "Sbc_SPI_Control.h"
#include "IfxStm_reg.h"

/* Primary SPI buffers used for asynchronous IB transfers */
static uint16 Sbc_SpiTxBuffer;
static uint16 Sbc_SpiRxBuffer;

/* Global error tracking structure for T32 monitoring */
volatile SBC_ErrorCode g_SbcError = {SBC_M_S_CTRL, 0, 0};

/* Connection and initialization state flag */
static boolean g_sbcInitialized = FALSE;

/* Shadow register for critical Mode and Supply Control register (M_S_CTRL) */
static uint8 s_shadowMsCtrl = 0x00U;

/**
 * [STM Timer Conversion] Ticks = ms * (System Cluster Clock / 1000)
 */
#define SBC_STM_HZ           (100000000UL)
#define SBC_MS_TO_TICKS(ms)  ((uint32)((ms) * (SBC_STM_HZ / 1000UL)))

/* Forward Declarations */
static uint16 Sbc_Transfer16(uint16 frame);
static uint8  Sbc_CalcWDParity(uint8 wd_val);

/**
 * @brief Returns the initialization status of the SBC.
 */
boolean Sbc_IsInitialized(void) {
    return g_sbcInitialized;
}

/**
 * @brief Trigger/Pulse the SBC Watchdog.
 */
void Sbc_ServiceWatchdog(void) {
    uint8 wd_val = (uint8)WD_1000MS | (uint8)((uint8)TIME_OUT_WD << SBC_BITPOSITION(WD_WIN_MASK));
    wd_val = Sbc_CalcWDParity(wd_val);
    (void)Sbc_WriteReg(SBC_WD_CTRL, wd_val);
}

/**
 * @brief Calculates Even Parity (Bit 7) for SBC Watchdog commands.
 */
static uint8 Sbc_CalcWDParity(uint8 wd_val) {
    uint8 parity = wd_val;
    parity ^= (parity >> 4U);
    parity ^= (parity >> 2U);
    parity ^= (parity >> 1U);
    
    if ((parity & 0x01U) != 0U) {
        return (uint8)(wd_val | 0x80U);
    }
    return (uint8)(wd_val & 0x7FU);
}

/**
 * @brief Core 16-bit SPI Transfer Routine.
 * Uses polling on asynchronous sequence result with software timeout recovery.
 */
static uint16 Sbc_Transfer16(uint16 frame) {
    uint32 timeout = 1000000U;
    
    Sbc_SpiTxBuffer = frame;
    (void)Spi_WriteIB(SpiConf_SpiChannel_Ch_Sbc_Data, (Spi_DataBufferType*)&Sbc_SpiTxBuffer);
    (void)Spi_AsyncTransmit(SpiConf_SpiSequence_Seq_Sbc_Init);
    
    while ((Spi_GetSequenceResult(SpiConf_SpiSequence_Seq_Sbc_Init) == SPI_SEQ_PENDING) && (timeout > 0U)) {
        timeout--;
        __nop();
    }

    if (Spi_GetSequenceResult(SpiConf_SpiSequence_Seq_Sbc_Init) == SPI_SEQ_OK) {
        (void)Spi_ReadIB(SpiConf_SpiChannel_Ch_Sbc_Data, (Spi_DataBufferType*)&Sbc_SpiRxBuffer);
    } else {
        /* Recovery: Force reset SPI driver if hardware or interrupt hangs */
        Sbc_SpiRxBuffer = 0U;
        (void)Spi_DeInit();
        Spi_Init(&Spi_Config);
        
        volatile uint32 recovery_delay = 500000U;
        while(recovery_delay--) { __nop(); }
    }
    
    return Sbc_SpiRxBuffer;
}

/** @brief Clear-on-Read status registers by setting Write Bit (Bit 7) per datasheet. */
uint16 Sbc_ReadAndClearReg(sbc_register_t addr) {
    uint16 frame = (uint16)((uint8)addr | 0x80U);
    return Sbc_Transfer16(frame);
}

/** @brief Normal Read command: Bit 7 = 0. */
uint16 Sbc_ReadReg(sbc_register_t addr) {
    uint16 frame = (uint16)((uint8)addr & 0x7FU);
    return Sbc_Transfer16(frame);
}

/** @brief Extract specific bit-fields after an SPI Read. */
uint8 Sbc_ReadRegField(sbc_register_t addr, sbc_bit_mask_t mask) {
    uint8 data = (uint8)((Sbc_ReadReg(addr) >> 8U) & 0xFFU);
    return (uint8)((data & (uint8)mask) >> SBC_BITPOSITION(mask));
}

/** 
 * @brief Write 8-bit data to SBC and perform immediate read-back verification.
 */
SBC_ErrorCode Sbc_WriteReg(sbc_register_t addr, uint8 data) {
    SBC_ErrorCode errCode;
    uint16 frame = (uint16)(((uint16)data << 8U) | (uint16)((uint8)addr & 0x7FU) | 0x80U);
    
    (void)Sbc_Transfer16(frame);
    
    /* Verify write result by reading back the register content */
    uint8 actual = (uint8)((Sbc_ReadReg(addr) >> 8U) & 0xFFU);
    
    errCode.SBC_Register = addr;
    errCode.expectedValue = data;
    errCode.flippedBitsMask = actual ^ data;
    
    /* Update Shadow Register for consistency with RMW protection */
    if (addr == SBC_M_S_CTRL) {
        s_shadowMsCtrl = data;
    }

    g_SbcError = errCode;
    return errCode;
}

/**
 * @brief Field-specific write with Read-Modify-Write (RMW) logic.
 * Incorporates shadow register protection for critical M_S_CTRL register.
 */
SBC_ErrorCode Sbc_WriteRegField(sbc_register_t addr, sbc_bit_mask_t mask, uint8 val) {
    uint16 readResult = Sbc_ReadReg(addr);
    uint8 currentData = (uint8)((readResult >> 8U) & 0xFFU);

    /* If Read fails (0x0000 due to timeout), use the last known successful value for protection */
    if ((readResult == 0x0000U) && (addr == SBC_M_S_CTRL)) {
        currentData = s_shadowMsCtrl;
    }

    uint8 newData = (currentData & (uint8)(~(uint8)mask));
    newData |= (uint8)((val << SBC_BITPOSITION(mask)) & (uint8)mask);

    SBC_ErrorCode ret = Sbc_WriteReg(addr, newData);

    /* Update Shadow Register after a successful write */
    if (addr == SBC_M_S_CTRL) {
        s_shadowMsCtrl = newData;
    }
    return ret;
}

/**
 * @brief Non-blocking State Machine for SBC Testing.
 */
typedef enum {
    SBC_STATE_BOOT_WAIT = 0U,   /* Allow SBC hardware to stabilize */
    SBC_STATE_INIT      = 1U,   /* Initial mode transition (Atomic Write 0x20U) */
    SBC_STATE_CMD1_WAIT = 3U,   /* Observation delay for Step 1 */
    SBC_STATE_CMD2      = 4U,   /* Execute alternative mode (VCC2 ON, 0x08U) */
    SBC_STATE_DONE      = 5U    /* All tests completed */
} SbcTestState_t;

static SbcTestState_t s_testState  = SBC_STATE_BOOT_WAIT;
static uint32         s_testTimer  = 0U;

void Sbc_SPI_Test(void) {
    uint32 elapsed;

    switch (s_testState) {

        case SBC_STATE_BOOT_WAIT:
            if (s_testTimer == 0U) {
                s_testTimer = MODULE_STM0.TIM0.U;
            }
            elapsed = MODULE_STM0.TIM0.U - s_testTimer;
            if (elapsed >= SBC_MS_TO_TICKS(1500U)) {
                s_testTimer = 0U;
                s_testState = SBC_STATE_INIT;
            }
            break;

        case SBC_STATE_INIT:
            /* Value 0x20U: Normal Mode, VCC3 ON, VCC2 OFF */
            (void)Sbc_WriteReg(SBC_M_S_CTRL, 0x20U);
            g_sbcInitialized = TRUE; 

            s_testTimer = MODULE_STM0.TIM0.U;
            s_testState = SBC_STATE_CMD1_WAIT;
            break;

        case SBC_STATE_CMD1_WAIT:
            elapsed = MODULE_STM0.TIM0.U - s_testTimer;
            if (elapsed >= SBC_MS_TO_TICKS(2000U)) {
                s_testState = SBC_STATE_CMD2;
            }
            break;

        case SBC_STATE_CMD2:
            /* Value 0x08U: Normal Mode, VCC2 ON, VCC3 OFF */
            (void)Sbc_WriteReg(SBC_M_S_CTRL, 0x08U);
            s_testState = SBC_STATE_DONE;
            break;

        case SBC_STATE_DONE:
        default: break;
    }
}

void Sbc_SpiNotification(void) {
    /* Reserved for interrupt completion handlers */
}
