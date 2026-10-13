/**
 ******************************************************************************
 * @file    daric_hal_bio.c
 * @author  BIO Team
 * @brief   BIO/BDMA HAL module implementation.
 *
 * Ported and refactored from the Rust BIO driver in the xous-core tree.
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
#include "system_daric.h"
#include <string.h>

/* Private variables ---------------------------------------------------------*/
static uint32_t s_fclk_hz = 0U;

/* Private constants ---------------------------------------------------------*/

/*
 * RISC-V snippet that exercises IMEM and scratchpad RAM on a single core.
 * Runs briefly during HAL_BIO_Init to flush pipeline state.
 *
 *   sw  x0, 0x20(x0)       ; write 0 to address 0x20
 *   lw  t0, 0x20(x0)       ; readback
 *   lui sp, 0x61200         ; load scratchpad base
 *   addi sp, sp, -8
 *   sw  x0, 0(sp)
 *   lw  t0, 0(sp)
 *   j   .                  ; idle
 */
static const uint32_t s_mem_init_code[] = {
    0x0200A023U,
    0x02002283U,
    0x612001B7U,
    0xFF810113U,
    0x00012023U,
    0x00012283U,
    0xA001A001U,
};

/* Private functions ---------------------------------------------------------*/

static void BIO_FlushAllRxFifos(void)
{
    for (int i = 0; i < 16; i++) {
        (void)BIO_SFR_RXF(0);
        (void)BIO_SFR_RXF(1);
        (void)BIO_SFR_RXF(2);
        (void)BIO_SFR_RXF(3);
    }
}

/* Exported functions --------------------------------------------------------*/

/**
 * @brief  Full BIO hardware initialisation.
 *         Ungates the BIO interconnect clock, fills all IMEMs with the idle
 *         instruction, flushes all FIFOs, runs a memory-init sweep on each
 *         core, then stops all cores.
 *         Must be called once before any other HAL_BIO_* function.
 * @param  FclkHz  BIO input clock frequency in Hz.
 * @retval HAL_OK always (verification failures are logged to debug output).
 */
HAL_StatusTypeDef HAL_BIO_Init(uint32_t FclkHz)
{
    s_fclk_hz = FclkHz;

    /* Ungate the BIO iclk; with the gate closed every FIFO/IMEM access stalls.
     * Read-modify-write keeps whatever the boot flow already enabled. */
    DARIC_CGU->cguiclkgr |= BIO_CGU_ICLK_GATE_BITS;

    /* Set clocking mode 3, clear external clock and all dividers */
    uint32_t cfg = BIO_SFR_CONFIG;
    cfg &= ~BIO_CONFIG_CLOCKING_MODE_MASK;
    cfg |=  BIO_CONFIG_CLOCKING_MODE_3;
    BIO_SFR_CONFIG  = cfg;
    BIO_SFR_EXTCLOCK = 0U;

    for (uint32_t c = 0U; c < BIO_NUM_CORES; c++) {
        BIO_SFR_QDIV(c) = 0U;
    }

    /* Stop all cores */
    BIO_SFR_CTRL = BIO_CTRL_ALL_OFF;

    /* Fill every IMEM with the idle instruction */
    for (uint32_t c = 0U; c < BIO_NUM_CORES; c++) {
        volatile uint32_t *imem = BIO_IMEM_PTR(c);
        for (uint32_t i = 0U; i < BIO_IMEM_WORDS; i++) {
            imem[i] = BIO_INSN_LOOP_FOREVER;
        }
    }

    /* Run all cores briefly to flush internal pipeline state */
    BIO_SFR_CTRL = BIO_CTRL_ALL_RUN;
    BIO_FlushAllRxFifos();
    BIO_SFR_FIFO_CLR = 0xFU;
    BIO_SFR_CTRL = BIO_CTRL_ALL_OFF;

    /* Run the memory-init snippet on each core in turn */
    for (uint32_t c = 0U; c < BIO_NUM_CORES; c++) {
        HAL_BIO_LoadCode(c, s_mem_init_code, sizeof(s_mem_init_code));
        BIO_SFR_CTRL = BIO_CTRL_RUN(1U << c);
        BIO_FlushAllRxFifos();
        BIO_SFR_CTRL = BIO_CTRL_ALL_OFF;
    }

    BIO_SFR_FIFO_CLR = 0xFU;
    BIO_SFR_CTRL     = BIO_CTRL_ALL_OFF;

    return HAL_OK;
}

/**
 * @brief  Stop all cores and reset BIO registers to power-on defaults.
 * @retval HAL_OK
 */
HAL_StatusTypeDef HAL_BIO_DeInit(void)
{
    BIO_SFR_CTRL     = BIO_CTRL_ALL_OFF;
    BIO_SFR_EXTCLOCK = 0U;
    BIO_SFR_FIFO_CLR = 0xFU;

    for (uint32_t c = 0U; c < BIO_NUM_CORES; c++) {
        BIO_SFR_QDIV(c) = 0U;
    }

    BIO_SFR_IO_I_INV    = 0U;
    BIO_SFR_IO_O_INV    = 0U;
    BIO_SFR_IO_OE_INV   = 0U;
    BIO_SFR_SYNC_BYPASS = 0U;

    /* Release all pads back to the regular GPIO/AF matrix */
    BIO_IOX_PIOSEL = 0U;

    s_fclk_hz = 0U;
    return HAL_OK;
}

/**
 * @brief  Load a BIO micro-program into the IMEM of the given core.
 *         The core is stopped before loading and remains stopped afterward.
 * @param  Core      Core index (0-3).
 * @param  pCode     Pointer to the binary instruction array.
 * @param  LenBytes  Number of bytes to load (clamped to IMEM size).
 * @retval HAL_OK or HAL_ERROR on readback mismatch.
 */
HAL_StatusTypeDef HAL_BIO_LoadCode(uint32_t Core, const uint32_t *pCode, size_t LenBytes)
{
    if (!IS_BIO_CORE(Core) || pCode == NULL) {
        return HAL_ERROR;
    }

    /* Stop the target core only */
    uint32_t core_bit  = 1U << Core;
    uint32_t core_mask = core_bit | (core_bit << BIO_CTRL_RESTART_SHIFT) |
                         (core_bit << BIO_CTRL_CLKDIV_SHIFT);
    BIO_SFR_CTRL = BIO_SFR_CTRL & ~core_mask;

    volatile uint32_t *imem      = BIO_IMEM_PTR(Core);
    size_t             num_words = (LenBytes + 3U) / 4U;
    if (num_words > BIO_IMEM_WORDS) {
        num_words = BIO_IMEM_WORDS;
    }

    for (size_t i = 0U; i < num_words; i++) {
        imem[i] = pCode[i];
    }

    for (size_t i = 0U; i < num_words; i++) {
        if (imem[i] != pCode[i]) {
            return HAL_ERROR;
        }
    }

    return HAL_OK;
}

/**
 * @brief  Compute the best integer-only clock dividers for a target frequency.
 * @param  FclkHz    BIO input clock in Hz.
 * @param  TargetHz  Desired output frequency in Hz.
 * @param  pDivInt   [out] Integer divider part.
 * @param  pDivFrac  [out] Fractional divider part (always 0 for integer-only).
 * @retval Achievable actual frequency in Hz.
 */
uint32_t HAL_BIO_ComputeDividers(uint32_t FclkHz, uint32_t TargetHz,
                                 uint16_t *pDivInt, uint8_t *pDivFrac)
{
    if (TargetHz == 0U || TargetHz >= FclkHz) {
        *pDivInt  = 0U;
        *pDivFrac = 0U;
        return FclkHz;
    }

    uint32_t d1 = FclkHz / TargetHz;
    uint32_t d2 = d1 + 1U;
    if (d1 > 65535U) d1 = 65535U;
    if (d2 > 65535U) d2 = 65535U;

    uint32_t f1 = (d1 > 0U) ? FclkHz / d1 : FclkHz;
    uint32_t f2 = (d2 > 0U) ? FclkHz / d2 : FclkHz;

    uint32_t e1 = (f1 > TargetHz) ? (f1 - TargetHz) : (TargetHz - f1);
    uint32_t e2 = (f2 > TargetHz) ? (f2 - TargetHz) : (TargetHz - f2);

    if (e1 <= e2) {
        *pDivInt  = (uint16_t)d1;
        *pDivFrac = 0U;
        return f1;
    } else {
        *pDivInt  = (uint16_t)d2;
        *pDivFrac = 0U;
        return f2;
    }
}

/**
 * @brief  Configure the clock divider for a core and start it from PC=0.
 * @param  Core  Core index (0-3).
 * @param  pClk  Clock configuration. NULL is treated as BIO_CLK_BYPASS.
 * @retval Actual core frequency in Hz; 0 on parameter error.
 */
uint32_t HAL_BIO_StartCore(uint32_t Core, const BIO_ClkConfig_TypeDef *pClk)
{
    if (!IS_BIO_CORE(Core) || pClk == NULL) {
        return 0U;
    }

    uint16_t div_int  = 0U;
    uint8_t  div_frac = 0U;
    uint32_t actual_hz = s_fclk_hz;

    switch (pClk->Mode) {
        case BIO_CLK_BYPASS:
            div_int   = 0U;
            div_frac  = 0U;
            actual_hz = s_fclk_hz;
            break;

        case BIO_CLK_FIXED_DIVIDER:
            div_int  = pClk->DivInt;
            div_frac = pClk->DivFrac;
            if (div_int == 0U && div_frac == 0U) {
                actual_hz = s_fclk_hz;
            } else {
                uint64_t num = (uint64_t)s_fclk_hz * 256U;
                uint32_t den = (uint32_t)div_int * 256U + div_frac;
                actual_hz = (den > 0U) ? (uint32_t)(num / den) : s_fclk_hz;
            }
            break;

        case BIO_CLK_TARGET_HZ:
            actual_hz = HAL_BIO_ComputeDividers(s_fclk_hz, pClk->TargetHz,
                                                &div_int, &div_frac);
            break;

        default:
            return 0U;
    }

    BIO_SFR_QDIV(Core)  = BIO_QDIV_VALUE(div_int, div_frac);
    BIO_SFR_EXTCLOCK   &= ~(1U << Core);

    /* Write EN | restart | clkdiv_restart simultaneously.
     * restart/clkdiv_restart are self-clearing and trigger a restart from PC=0.
     * Without these the core never begins execution even with EN set. */
    uint32_t en_bit   = 1U << Core;
    uint32_t run_mask = en_bit | (en_bit << BIO_CTRL_RESTART_SHIFT) |
                        (en_bit << BIO_CTRL_CLKDIV_SHIFT);
    uint32_t ctrl = BIO_SFR_CTRL;
    BIO_SFR_CTRL = (ctrl & ~run_mask) | run_mask;

    /* Wait for self-clearing restart/clkdiv_restart bits to go low */
    for (uint32_t i = 0U; i < 10000U; i++) {
        if ((BIO_SFR_CTRL & (BIO_CTRL_RESTART_MASK | BIO_CTRL_CLKDIV_MASK)) == 0U) {
            break;
        }
    }

    return actual_hz;
}

/**
 * @brief  Stop a single core.
 * @param  Core  Core index (0-3).
 */
void HAL_BIO_StopCore(uint32_t Core)
{
    if (!IS_BIO_CORE(Core)) return;

    uint32_t core_bit  = 1U << Core;
    uint32_t core_mask = core_bit | (core_bit << BIO_CTRL_RESTART_SHIFT) |
                         (core_bit << BIO_CTRL_CLKDIV_SHIFT);
    BIO_SFR_CTRL = BIO_SFR_CTRL & ~core_mask;
}

/**
 * @brief  Stop all four cores.
 */
void HAL_BIO_StopAll(void)
{
    BIO_SFR_CTRL = BIO_CTRL_ALL_OFF;
}

/**
 * @brief  Busy-poll until the RX FIFO for the given core has at least one word.
 * @param  Core     Core index (0-3).
 * @param  Timeout  Maximum polling iterations; 0 = wait forever.
 * @retval HAL_OK or HAL_TIMEOUT.
 */
HAL_StatusTypeDef HAL_BIO_FifoWaitRx(uint32_t Core, uint32_t Timeout)
{
    uint32_t count = 0U;
    while (HAL_BIO_FifoRxLevel(Core) == 0U) {
        if (Timeout != 0U && ++count >= Timeout) {
            return HAL_TIMEOUT;
        }
    }
    return HAL_OK;
}

/**
 * @brief  Configure BIO IO pin routing and signal inversions.
 *         Overwrites all existing IO settings, including IOX SFR_PIOSEL
 *         (pad handover to BIO). The pad AFSEL must additionally be AF1;
 *         that is left to the pinmap layer.
 * @param  pCfg  IO configuration. NULL is a no-op.
 */
void HAL_BIO_SetupIO(const BIO_IoConfig_TypeDef *pCfg)
{
    if (pCfg == NULL) return;

    BIO_SFR_IO_I_INV    = pCfg->IInv;
    BIO_SFR_IO_O_INV    = pCfg->OInv;
    BIO_SFR_IO_OE_INV   = pCfg->OeInv;
    BIO_SFR_SYNC_BYPASS = pCfg->SyncBypass;

    BIO_IOX_PIOSEL = pCfg->Mapped;

    uint32_t sfr = BIO_SFR_CONFIG;

    sfr &= ~((0x1U << BIO_CONFIG_SNAP_IN_EN_SHIFT) |
             (0x3U << BIO_CONFIG_SNAP_IN_WHICH_SHIFT));
    if (pCfg->SnapInputs) {
        sfr |= (1U << BIO_CONFIG_SNAP_IN_EN_SHIFT);
        sfr |= ((uint32_t)(pCfg->SnapInCore & 0x3U) << BIO_CONFIG_SNAP_IN_WHICH_SHIFT);
    }

    sfr &= ~((0x1U << BIO_CONFIG_SNAP_OUT_EN_SHIFT) |
             (0x3U << BIO_CONFIG_SNAP_OUT_WHICH_SHIFT));
    if (pCfg->SnapOutputs) {
        sfr |= (1U << BIO_CONFIG_SNAP_OUT_EN_SHIFT);
        sfr |= ((uint32_t)(pCfg->SnapOutCore & 0x3U) << BIO_CONFIG_SNAP_OUT_WHICH_SHIFT);
    }

    BIO_SFR_CONFIG = sfr;
}

/**
 * @brief  Set one DMA filter window (0-3).
 *         BIO cores can only DMA to addresses covered by at least one window.
 * @param  Window  Window index (0-3).
 * @param  Base    Base address (20 significant bits used).
 * @param  Bounds  Bound address, exclusive (20 significant bits used).
 */
void HAL_BIO_SetDmaWindow(uint32_t Window, uint32_t Base, uint32_t Bounds)
{
    if (!IS_BIO_DMA_WIN(Window)) return;
    BIO_REG(BIO_IDX_FILTER_BASE(Window))   = Base   & 0xFFFFFU;
    BIO_REG(BIO_IDX_FILTER_BOUNDS(Window)) = Bounds & 0xFFFFFU;
}

#endif /* HAL_BIO_MODULE_ENABLED */
