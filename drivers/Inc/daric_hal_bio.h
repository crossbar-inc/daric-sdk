/**
 ******************************************************************************
 * @file    daric_hal_bio.h
 * @author  BIO Team
 * @brief   Header file of BIO/BDMA HAL module.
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
#ifndef __DARIC_HAL_BIO_H
#define __DARIC_HAL_BIO_H

/* Includes ------------------------------------------------------------------*/
#include "daric_hal_def.h"
#include "daric_bio.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Exported types ------------------------------------------------------------*/

/**
 * @brief  BIO clock mode enumeration.
 */
typedef enum
{
    BIO_CLK_BYPASS        = 0, /*!< No division; core runs at fclk             */
    BIO_CLK_FIXED_DIVIDER = 1, /*!< Explicit (DivInt, DivFrac) divider pair    */
    BIO_CLK_TARGET_HZ     = 2, /*!< Auto-compute best integer divider from Hz  */
} BIO_ClkMode_TypeDef;

/**
 * @brief  BIO clock configuration structure.
 */
typedef struct
{
    BIO_ClkMode_TypeDef Mode;       /*!< Clock mode selection                              */
    uint16_t            DivInt;     /*!< Integer divider (BIO_CLK_FIXED_DIVIDER only)      */
    uint8_t             DivFrac;    /*!< Fractional divider part (BIO_CLK_FIXED_DIVIDER)   */
    uint32_t            TargetHz;   /*!< Desired core frequency (BIO_CLK_TARGET_HZ only)   */
} BIO_ClkConfig_TypeDef;

/**
 * @brief  BIO IO configuration structure.
 *         Controls pin routing (IOX SFR_PIOSEL), signal inversions,
 *         synchroniser bypass, and the input/output quantum-snap feature.
 *         The pad AFSEL must be set to AF1 separately (HAL_PINMAP / GPIO AF).
 */
typedef struct
{
    uint32_t Mapped;       /*!< Bit mask of GPIO pins routed to BIO            */
    uint32_t SyncBypass;   /*!< Bit mask: bypass input synchroniser per pin    */
    uint32_t OeInv;        /*!< Bit mask: invert output-enable per pin         */
    uint32_t OInv;         /*!< Bit mask: invert output value per pin          */
    uint32_t IInv;         /*!< Bit mask: invert input value per pin           */
    bool     SnapInputs;   /*!< Snap GPIO inputs to core execution quantum     */
    uint8_t  SnapInCore;   /*!< Core index whose quantum governs input snap    */
    bool     SnapOutputs;  /*!< Snap GPIO outputs to core execution quantum    */
    uint8_t  SnapOutCore;  /*!< Core index whose quantum governs output snap   */
} BIO_IoConfig_TypeDef;

/* Exported constants --------------------------------------------------------*/

/** @defgroup BIO_Core_Index BIO core index constants
  * @{
  */
#define BIO_CORE_0   (0U)   /*!< BIO core 0 */
#define BIO_CORE_1   (1U)   /*!< BIO core 1 */
#define BIO_CORE_2   (2U)   /*!< BIO core 2 */
#define BIO_CORE_3   (3U)   /*!< BIO core 3 */
/**
  * @}
  */

/** @defgroup BIO_DMA_Window BIO DMA filter window index constants
  * @{
  */
#define BIO_DMA_WIN_0  (0U)
#define BIO_DMA_WIN_1  (1U)
#define BIO_DMA_WIN_2  (2U)
#define BIO_DMA_WIN_3  (3U)
/**
  * @}
  */

/* Exported functions --------------------------------------------------------*/

/** @defgroup BIO_Exported_Functions_Group1 Initialization
  * @{
  */
HAL_StatusTypeDef HAL_BIO_Init(uint32_t FclkHz);
HAL_StatusTypeDef HAL_BIO_DeInit(void);
/**
  * @}
  */

/** @defgroup BIO_Exported_Functions_Group2 Code loading and core control
  * @{
  */
HAL_StatusTypeDef HAL_BIO_LoadCode(uint32_t Core, const uint32_t *pCode, size_t LenBytes);
uint32_t          HAL_BIO_StartCore(uint32_t Core, const BIO_ClkConfig_TypeDef *pClk);
void              HAL_BIO_StopCore(uint32_t Core);
void              HAL_BIO_StopAll(void);
/**
  * @}
  */

/** @defgroup BIO_Exported_Functions_Group3 Clock helpers
  * @{
  */
uint32_t HAL_BIO_ComputeDividers(uint32_t FclkHz, uint32_t TargetHz,
                                 uint16_t *pDivInt, uint8_t *pDivFrac);
/**
  * @}
  */

/** @defgroup BIO_Exported_Functions_Group4 FIFO access
  * @{
  */
static inline void     HAL_BIO_FifoWrite(uint32_t Core, uint32_t Value) { BIO_SFR_TXF(Core) = Value; }
static inline uint32_t HAL_BIO_FifoRead(uint32_t Core)                  { return BIO_SFR_RXF(Core); }
static inline uint32_t HAL_BIO_FifoRxLevel(uint32_t Core)               { return BIO_FLEVEL_GET(BIO_SFR_FLEVEL, Core); }
HAL_StatusTypeDef HAL_BIO_FifoWaitRx(uint32_t Core, uint32_t Timeout);
/**
  * @}
  */

/** @defgroup BIO_Exported_Functions_Group5 IO and DMA configuration
  * @{
  */
void HAL_BIO_SetupIO(const BIO_IoConfig_TypeDef *pCfg);
void HAL_BIO_SetDmaWindow(uint32_t Window, uint32_t Base, uint32_t Bounds);
/**
  * @}
  */

/// @cond PRIVATE_OUTPUT
/* Private macros ------------------------------------------------------------*/
#define IS_BIO_CORE(CORE)    ((CORE) < BIO_NUM_CORES)
#define IS_BIO_DMA_WIN(WIN)  ((WIN) < 4U)
/// @endcond

#ifdef __cplusplus
}
#endif

#endif /* __DARIC_HAL_BIO_H */
