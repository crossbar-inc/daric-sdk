/**
 ******************************************************************************
 * @file    daric_bio.h
 * @author  BIO Team
 * @brief   BIO/BDMA hardware register definitions for DARIC.
 *
 * Each control register is word-addressed; byte offset = index * 4.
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

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __DARIC_BIO_H
#define __DARIC_BIO_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Base addresses ------------------------------------------------------------*/
#define BIO_BDMA_BASE    0x50124000UL  /*!< BIO/BDMA control register bank */
#define BIO_IMEM0_BASE   0x50125000UL  /*!< Core 0 instruction memory       */
#define BIO_IMEM1_BASE   0x50126000UL  /*!< Core 1 instruction memory       */
#define BIO_IMEM2_BASE   0x50127000UL  /*!< Core 2 instruction memory       */
#define BIO_IMEM3_BASE   0x50128000UL  /*!< Core 3 instruction memory       */

#define BIO_IMEM_SIZE    0x1000U               /*!< 4 KB IMEM per core      */
#define BIO_IMEM_WORDS   (BIO_IMEM_SIZE / 4U)  /*!< 1024 words per IMEM     */
#define BIO_NUM_CORES    4U                    /*!< Number of BIO cores      */

/* IOX pin steering ------------------------------------------------------------
 * SFR_PIOSEL lives in the IOX/GPIO block (word index 128). Setting bit n
 * hands the pad over to BIO bit n; the pad's AFSEL must also be set to AF1.
 * BIO bit mapping: bits 0-15 -> PB0-PB15, bits 16-31 -> PC0-PC15.
 * Not declared in daric.h, so it is defined here.
 */
#define BIO_IOX_PIOSEL   (*(volatile uint32_t *)(0x5012F000UL + 0x200UL))

/** BIO bit index for a PB pad (0-15) */
#define BIO_PIN_PB(pin)  ((uint32_t)(pin))
/** BIO bit index for a PC pad (0-15) */
#define BIO_PIN_PC(pin)  (16U + (uint32_t)(pin))

/* CGU interconnect clock gate -------------------------------------------------
 * DARIC_CGU->cguiclkgr (0x40040068). Bits 7|4 gate the BIO and UDC iclk;
 * without them every BIO FIFO access stalls/times out.
 */
#define BIO_CGU_ICLK_GATE_BITS  0x90U

/* Register word-index accessor ----------------------------------------------*/
#define BIO_REG(idx)     (*(volatile uint32_t *)(BIO_BDMA_BASE + (uint32_t)(idx) * 4U))

/* Register indices ----------------------------------------------------------*/
#define BIO_IDX_CTRL          0U
#define BIO_IDX_CFGINFO       1U
#define BIO_IDX_CONFIG        2U
#define BIO_IDX_FLEVEL        3U
#define BIO_IDX_TXF0          4U
#define BIO_IDX_TXF1          5U
#define BIO_IDX_TXF2          6U
#define BIO_IDX_TXF3          7U
#define BIO_IDX_RXF0          8U
#define BIO_IDX_RXF1          9U
#define BIO_IDX_RXF2          10U
#define BIO_IDX_RXF3          11U
#define BIO_IDX_ELEVEL        12U
#define BIO_IDX_ETYPE         13U
#define BIO_IDX_EVENT_SET     14U
#define BIO_IDX_EVENT_CLR     15U
#define BIO_IDX_EVENT_STATUS  16U
#define BIO_IDX_EXTCLOCK      17U
#define BIO_IDX_FIFO_CLR      18U
/* 19 reserved */
#define BIO_IDX_QDIV0         20U
#define BIO_IDX_QDIV1         21U
#define BIO_IDX_QDIV2         22U
#define BIO_IDX_QDIV3         23U
#define BIO_IDX_SYNC_BYPASS   24U
#define BIO_IDX_IO_OE_INV     25U
#define BIO_IDX_IO_O_INV      26U
#define BIO_IDX_IO_I_INV      27U
#define BIO_IDX_IRQMASK_0     28U
#define BIO_IDX_IRQMASK_1     29U
#define BIO_IDX_IRQMASK_2     30U
#define BIO_IDX_IRQMASK_3     31U
#define BIO_IDX_IRQ_EDGE      32U
#define BIO_IDX_DBG_PADOUT    33U
#define BIO_IDX_DBG_PADOE     34U
/* 35 reserved */
#define BIO_IDX_DBG0          36U
#define BIO_IDX_DBG1          37U
#define BIO_IDX_DBG2          38U
#define BIO_IDX_DBG3          39U
/* DMA filter window pairs at 56..63 */
#define BIO_IDX_FILTER_BASE(n)    (56U + (uint32_t)(n) * 2U)
#define BIO_IDX_FILTER_BOUNDS(n)  (57U + (uint32_t)(n) * 2U)

/* Named register aliases ----------------------------------------------------*/
#define BIO_SFR_CTRL          BIO_REG(BIO_IDX_CTRL)
#define BIO_SFR_CFGINFO       BIO_REG(BIO_IDX_CFGINFO)
#define BIO_SFR_CONFIG        BIO_REG(BIO_IDX_CONFIG)
#define BIO_SFR_FLEVEL        BIO_REG(BIO_IDX_FLEVEL)
#define BIO_SFR_TXF(n)        BIO_REG(BIO_IDX_TXF0 + (uint32_t)(n))
#define BIO_SFR_RXF(n)        BIO_REG(BIO_IDX_RXF0 + (uint32_t)(n))
#define BIO_SFR_ELEVEL        BIO_REG(BIO_IDX_ELEVEL)
#define BIO_SFR_ETYPE         BIO_REG(BIO_IDX_ETYPE)
#define BIO_SFR_EVENT_SET     BIO_REG(BIO_IDX_EVENT_SET)
#define BIO_SFR_EVENT_CLR     BIO_REG(BIO_IDX_EVENT_CLR)
#define BIO_SFR_EVENT_STATUS  BIO_REG(BIO_IDX_EVENT_STATUS)
#define BIO_SFR_EXTCLOCK      BIO_REG(BIO_IDX_EXTCLOCK)
#define BIO_SFR_FIFO_CLR      BIO_REG(BIO_IDX_FIFO_CLR)
#define BIO_SFR_QDIV(n)       BIO_REG(BIO_IDX_QDIV0 + (uint32_t)(n))
#define BIO_SFR_SYNC_BYPASS   BIO_REG(BIO_IDX_SYNC_BYPASS)
#define BIO_SFR_IO_OE_INV     BIO_REG(BIO_IDX_IO_OE_INV)
#define BIO_SFR_IO_O_INV      BIO_REG(BIO_IDX_IO_O_INV)
#define BIO_SFR_IO_I_INV      BIO_REG(BIO_IDX_IO_I_INV)
#define BIO_SFR_IRQMASK(n)    BIO_REG(BIO_IDX_IRQMASK_0 + (uint32_t)(n))
#define BIO_SFR_IRQ_EDGE      BIO_REG(BIO_IDX_IRQ_EDGE)
#define BIO_SFR_DBG(n)        BIO_REG(BIO_IDX_DBG0 + (uint32_t)(n))

/* SFR_CTRL bit fields -------------------------------------------------------
 *  [3:0]  en             - run enable per core (1 = running)
 *  [7:4]  restart        - write 1 to restart from PC=0 (self-clearing)
 *  [11:8] clkdiv_restart - write 1 to reload clock divider (self-clearing)
 */
#define BIO_CTRL_EN_MASK          0x00FU
#define BIO_CTRL_RESTART_SHIFT    4U
#define BIO_CTRL_RESTART_MASK     0x0F0U
#define BIO_CTRL_CLKDIV_SHIFT     8U
#define BIO_CTRL_CLKDIV_MASK      0xF00U

#define BIO_CTRL_RUN(cores)       ((uint32_t)(cores) & BIO_CTRL_EN_MASK)
#define BIO_CTRL_ALL_OFF          0x000U
#define BIO_CTRL_ALL_RUN          0x00FU

/* SFR_CONFIG bit fields -----------------------------------------------------
 *  [9:8]  clocking_mode  (set to 3 for normal divided-clock mode)
 *  [2]    snap_input_en
 *  [1:0]  snap_input_which
 *  [6]    snap_output_en
 *  [5:4]  snap_output_which
 */
#define BIO_CONFIG_CLOCKING_MODE_SHIFT    8U
#define BIO_CONFIG_CLOCKING_MODE_MASK     (0x3U << BIO_CONFIG_CLOCKING_MODE_SHIFT)
#define BIO_CONFIG_CLOCKING_MODE_3        (3U  << BIO_CONFIG_CLOCKING_MODE_SHIFT)

#define BIO_CONFIG_SNAP_IN_EN_SHIFT       2U
#define BIO_CONFIG_SNAP_IN_WHICH_SHIFT    0U
#define BIO_CONFIG_SNAP_OUT_EN_SHIFT      6U
#define BIO_CONFIG_SNAP_OUT_WHICH_SHIFT   4U

/* SFR_FLEVEL bit fields -----------------------------------------------------
 *  [15:12] level3, [11:8] level2, [7:4] level1, [3:0] level0
 */
#define BIO_FLEVEL_GET(reg, core)  (((reg) >> ((core) * 4U)) & 0xFU)

/* SFR_QDIV format -----------------------------------------------------------
 *  bits[31:16] = div_int
 *  bits[15:8]  = div_frac
 *  output_freq = fclk / (div_int + div_frac/256)
 *  div_int=0 and div_frac=0 means bypass (output = fclk)
 */
#define BIO_QDIV_VALUE(div_int, div_frac) \
    (((uint32_t)(div_int) << 16) | ((uint32_t)(div_frac) << 8))

/* IMEM helpers --------------------------------------------------------------*/
#define BIO_IMEM_PTR(core) \
    ((volatile uint32_t *)(BIO_IMEM0_BASE + (uint32_t)(core) * BIO_IMEM_SIZE))

/** RISC-V compressed "j ." - fills idle IMEM slots */
#define BIO_INSN_LOOP_FOREVER   0xA001A001U

#ifdef __cplusplus
}
#endif

#endif /* __DARIC_BIO_H */
