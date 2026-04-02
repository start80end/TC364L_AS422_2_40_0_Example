/**
 * @file Sbc_SPI_Control.h
 * @brief TLE9263-3BQX SBC Control Header (SPI).
 */

#ifndef SBC_SPI_CONTROL_H
#define SBC_SPI_CONTROL_H

#include "Std_Types.h"
#include "SBC/TLE926x_DEFINES.h"

/**
 * @brief SBC Error Code Structure
 */
typedef struct {
    sbc_register_t SBC_Register;  /* Register address where error/write occurred */
    uint8 flippedBitsMask;        /* Mask of bits that differ from expected (0 if OK) */
    uint8 expectedValue;          /* The value that was intended to be written/read */
} SBC_ErrorCode;

/** @brief Mask to bit position helper */
#define SBC_BITPOSITION(mask) (uint8)((mask & 0x01U) ? 0 : \
                                      (mask & 0x02U) ? 1 : \
                                      (mask & 0x04U) ? 2 : \
                                      (mask & 0x08U) ? 3 : \
                                      (mask & 0x10U) ? 4 : \
                                      (mask & 0x20U) ? 5 : \
                                      (mask & 0x40U) ? 6 : \
                                      (mask & 0x80U) ? 7 : 0)

/* Public API Functions */

/**
 * @brief Returns the initialization status of the SBC.
 * @return TRUE if initialized, FALSE otherwise.
 */
boolean Sbc_IsInitialized(void);

/**
 * @brief Service (Trigger) SBC Watchdog.
 */
void Sbc_ServiceWatchdog(void);

/** 
 * @brief Normal Read command: Bit 7 = 0. 
 * @return 16-bit Status Word + Register Data.
 */
uint16 Sbc_ReadReg(sbc_register_t addr);

/** 
 * @brief Write byte to register and verify.
 * @return Error structure with result.
 */
SBC_ErrorCode Sbc_WriteReg(sbc_register_t addr, uint8 data);

/**
 * @brief Main SBC SPI Test Function (State Machine).
 * Handles booting sequence and periodic mode transitions.
 */
void Sbc_SPI_Test(void);

#endif /* SBC_SPI_CONTROL_H */
