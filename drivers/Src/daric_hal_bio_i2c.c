/**
 ******************************************************************************
 * @file    daric_hal_bio_i2c.c
 * @author  BIO Team
 * @brief   I2C master emulated on a BIO core - host-side driver.
 *
 * Ported from the BioI2C host driver in xous-core
 * libs/xous-bio-bdma/src/i2c.rs. See daric_hal_bio_i2c.h for the
 * constraints and drivers/bio_programs/bio_i2c.S for the
 * micro-program and the FIFO wire protocol.
 ******************************************************************************
 * @attention
 *
 * Copyright 2024-2026 CrossBar, Inc.
 * This file has been modified by CrossBar, Inc.
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * You may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an AS IS BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 *******************************************************************************
 */

/* Includes ------------------------------------------------------------------*/
#include "daric_hal.h"

#ifdef HAL_BIO_MODULE_ENABLED

#include "daric_hal_bio.h"
#include "daric_hal_bio_i2c.h"
#include "../bio_programs/bio_i2c_code.h"
#include <stdbool.h>

/* Private constants ---------------------------------------------------------*/

#define BIO_I2C_CORE              BIO_CORE_0
/* FIFO2 level comparator 4 surfaces on EVENT_STATUS bit 28 */
#define BIO_I2C_EVT_BIT           (1UL << 28)
/* Stop pushing TX bytes when FIFO1 holds more than this (depth is 8) */
#define BIO_I2C_FIFO_HIGH_WATER   7U
/* The micro-program spends 4 quantum waits per SCL phase pair */
#define BIO_I2C_QUANTA_PER_SCL    4U

/* Private variables ---------------------------------------------------------*/

static struct {
    bool                  inited;
    uint8_t               sda;
    uint8_t               scl;
    BIO_ClkConfig_TypeDef clk;
    uint32_t              last_result;
} s_bio_i2c;

/* Private functions ---------------------------------------------------------*/

/**
 * @brief  Restore a known-good state after a timeout left the micro-program
 *         mid-transaction: restart it from PC=0 (waiting for a command) and
 *         drop whatever is stuck in the FIFOs.
 */
static void BIO_I2C_Recover(void)
{
    HAL_BIO_StopCore(BIO_I2C_CORE);
    BIO_SFR_FIFO_CLR  = 0xFU;
    BIO_SFR_EVENT_CLR = 0xFFFFFFU;
    HAL_BIO_StartCore(BIO_I2C_CORE, &s_bio_i2c.clk);
}

/**
 * @brief  Poll until the transaction-complete event (status word pushed to
 *         FIFO2) is raised.
 */
static HAL_StatusTypeDef BIO_I2C_WaitDone(uint32_t StartMs, uint32_t Timeout)
{
    while ((BIO_SFR_EVENT_STATUS & BIO_I2C_EVT_BIT) == 0U) {
        if ((HAL_GetMs() - StartMs) > Timeout) {
            BIO_I2C_Recover();
            return HAL_TIMEOUT;
        }
    }
    return HAL_OK;
}

/* Exported functions --------------------------------------------------------*/

/**
 * @brief  Initialise the BIO block for I2C: load the micro-program on core 0,
 *         set the quantum clock to 4x the SCL rate, route the pads to the BIO
 *         (IOX PIOSEL), and configure the completion event.
 *         The pad AFSEL must be set to AF1 separately (HAL_PINMAP layer).
 * @note   Takes exclusive ownership of the BIO block (all cores are wiped).
 * @param  pInit  Pin/clock configuration.
 * @retval HAL_OK, or HAL_ERROR on bad arguments / IMEM readback failure.
 */
HAL_StatusTypeDef HAL_BIO_I2C_Init(const BIO_I2C_InitTypeDef *pInit)
{
    if (pInit == NULL || pInit->SdaPin > 31U || pInit->SclPin > 31U ||
        pInit->SdaPin == pInit->SclPin || pInit->SclHz == 0U || pInit->FclkHz == 0U) {
        return HAL_ERROR;
    }

    if (HAL_BIO_Init(pInit->FclkHz) != HAL_OK) {
        return HAL_ERROR;
    }
    if (HAL_BIO_LoadCode(BIO_I2C_CORE, bio_i2c_code, sizeof(bio_i2c_code)) != HAL_OK) {
        return HAL_ERROR;
    }

    /* Route the two pads to the BIO; everything else stays on the GPIO/AF
     * matrix. Inversions and quantum snapping are all off. */
    BIO_IoConfig_TypeDef io = {0};
    io.Mapped = (1UL << pInit->SdaPin) | (1UL << pInit->SclPin);
    HAL_BIO_SetupIO(&io);

    BIO_SFR_EVENT_CLR = 0xFFFFFFU;
    BIO_SFR_FIFO_CLR  = 0xFU;

    s_bio_i2c.sda = pInit->SdaPin;
    s_bio_i2c.scl = pInit->SclPin;
    s_bio_i2c.clk.Mode     = BIO_CLK_TARGET_HZ;
    s_bio_i2c.clk.TargetHz = pInit->SclHz * BIO_I2C_QUANTA_PER_SCL;
    if (HAL_BIO_StartCore(BIO_I2C_CORE, &s_bio_i2c.clk) == 0U) {
        return HAL_ERROR;
    }

    /* Completion event: FIFO2 level comparator 4 fires at level >= 1,
     * surfacing on EVENT_STATUS bit 28. Register values mirror the
     * reference driver (ELEVEL slot 4 = 1, ETYPE EQ|GT mask bit 4). */
    BIO_SFR_ELEVEL = (BIO_SFR_ELEVEL & ~(0xFUL << 16)) | (1UL << 16);
    BIO_SFR_ETYPE  = (0x10UL << 8) | (0x10UL << 16);
    BIO_SFR_IRQMASK(0) = BIO_I2C_EVT_BIT;

    s_bio_i2c.inited = true;
    return HAL_OK;
}

/**
 * @brief  Stop the I2C core and release the pads back to the GPIO/AF matrix.
 */
HAL_StatusTypeDef HAL_BIO_I2C_DeInit(void)
{
    s_bio_i2c.inited = false;
    return HAL_BIO_DeInit();
}

HAL_StatusTypeDef HAL_BIO_I2C_Transmit(uint8_t DevAddress, const uint8_t *pData,
                                       uint16_t Size, uint32_t Timeout)
{
    if (!s_bio_i2c.inited || (pData == NULL && Size > 0U) ||
        Size > BIO_I2C_MAX_TX_LEN || DevAddress > 0x7FU) {
        return HAL_ERROR;
    }

    uint32_t start_ms = HAL_GetMs();
    /* Write count includes the address byte */
    uint32_t cmd = ((uint32_t)s_bio_i2c.sda << 27) |
                   ((uint32_t)s_bio_i2c.scl << 22) |
                   (((uint32_t)Size + 1U) << 8) |
                   ((uint32_t)DevAddress << 1);
    HAL_BIO_FifoWrite(0U, cmd);

    for (uint16_t i = 0U; i < Size; i++) {
        while (BIO_FLEVEL_GET(BIO_SFR_FLEVEL, 1U) > BIO_I2C_FIFO_HIGH_WATER) {
            if ((HAL_GetMs() - start_ms) > Timeout) {
                BIO_I2C_Recover();
                return HAL_TIMEOUT;
            }
        }
        HAL_BIO_FifoWrite(1U, pData[i]);
    }

    HAL_StatusTypeDef st = BIO_I2C_WaitDone(start_ms, Timeout);
    if (st != HAL_OK) {
        return st;
    }

    /* Status word: [8:0] bytes ACKed, [24:16] bytes NACKed.
     * A clean write has every byte (incl. address) ACKed and no NACKs. */
    uint32_t result = HAL_BIO_FifoRead(2U);
    s_bio_i2c.last_result = result;
    if (result != ((uint32_t)Size + 1U)) {
        return HAL_ERROR;
    }
    return HAL_OK;
}

HAL_StatusTypeDef HAL_BIO_I2C_Receive(uint8_t DevAddress, uint8_t *pData,
                                      uint16_t Size, uint32_t Timeout)
{
    if (!s_bio_i2c.inited || pData == NULL || Size == 0U ||
        Size > BIO_I2C_MAX_RX_LEN || DevAddress > 0x7FU) {
        return HAL_ERROR;
    }

    uint32_t start_ms = HAL_GetMs();
    /* One write (the address byte with R set), Size reads */
    uint32_t cmd = ((uint32_t)s_bio_i2c.sda << 27) |
                   ((uint32_t)s_bio_i2c.scl << 22) |
                   ((uint32_t)Size << 15) |
                   (1UL << 8) |
                   ((uint32_t)DevAddress << 1) | 1U;
    HAL_BIO_FifoWrite(0U, cmd);

    for (uint16_t i = 0U; i < Size; i++) {
        while (BIO_FLEVEL_GET(BIO_SFR_FLEVEL, 1U) == 0U) {
            if ((HAL_GetMs() - start_ms) > Timeout) {
                BIO_I2C_Recover();
                return HAL_TIMEOUT;
            }
        }
        pData[i] = (uint8_t)HAL_BIO_FifoRead(1U);
    }

    HAL_StatusTypeDef st = BIO_I2C_WaitDone(start_ms, Timeout);
    if (st != HAL_OK) {
        return st;
    }

    /* Expected: address ACKed plus (Size - 1) master ACKs = Size in [8:0];
     * the final read byte is always NACKed by the master = 1 in [24:16]. */
    uint32_t result = HAL_BIO_FifoRead(2U);
    s_bio_i2c.last_result = result;
    if (result != ((uint32_t)Size | 0x10000UL)) {
        return HAL_ERROR;
    }
    return HAL_OK;
}

HAL_StatusTypeDef HAL_BIO_I2C_IsDeviceReady(uint8_t DevAddress, uint32_t Timeout)
{
    if (!s_bio_i2c.inited || DevAddress > 0x7FU) {
        return HAL_ERROR;
    }

    uint32_t start_ms = HAL_GetMs();
    /* Address byte only: writes = 1, reads = 0 */
    uint32_t cmd = ((uint32_t)s_bio_i2c.sda << 27) |
                   ((uint32_t)s_bio_i2c.scl << 22) |
                   (1UL << 8) |
                   ((uint32_t)DevAddress << 1);
    HAL_BIO_FifoWrite(0U, cmd);

    HAL_StatusTypeDef st = BIO_I2C_WaitDone(start_ms, Timeout);
    if (st != HAL_OK) {
        return st;
    }

    s_bio_i2c.last_result = HAL_BIO_FifoRead(2U);
    return (s_bio_i2c.last_result == 1U) ? HAL_OK : HAL_ERROR;
}

/**
 * @brief  Raw FIFO2 status word of the most recent transaction that reached
 *         completion ([8:0] ACK count, [24:16] NACK count). Diagnostic aid.
 */
uint32_t HAL_BIO_I2C_GetLastResult(void)
{
    return s_bio_i2c.last_result;
}

#endif /* HAL_BIO_MODULE_ENABLED */
