/* SPDX-License-Identifier: GPL-3.0-only
 * BA-55 (plugin): the LXR sound engine built for a computer - what the engine takes from the STM32 HAL and CMSIS,
 * as plain C (the intrinsics as in OpenElixir-02's test/engine/shim/host_cmsis.h: the same bit-level results). */
#ifndef LXR_HOST_HAL_H
#define LXR_HOST_HAL_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#ifdef _MSC_VER
#define __attribute__(x)
#endif
#define __IO volatile
#define __STATIC_INLINE static inline
#define I2S_AUDIOFREQ_44K 44100u
#define STM32F765xx 1
typedef struct { int d; } I2S_HandleTypeDef, UART_HandleTypeDef, SPI_HandleTypeDef, TIM_HandleTypeDef, ADC_HandleTypeDef,
    DMA_HandleTypeDef, SD_HandleTypeDef, I2C_HandleTypeDef, CRC_HandleTypeDef, PCD_HandleTypeDef, QSPI_HandleTypeDef,
    SDRAM_HandleTypeDef, RNG_HandleTypeDef;
typedef struct { volatile uint32_t IDR, ODR, BSRR; } GPIO_TypeDef;
typedef enum { HAL_OK = 0, HAL_ERROR = 1 } HAL_StatusTypeDef;
typedef union { struct { uint32_t _r : 27; uint32_t Q : 1; uint32_t V : 1; uint32_t C : 1; uint32_t Z : 1; uint32_t N : 1; } b; uint32_t w; } APSR_Type;
static inline int32_t host_sat(int64_t v, int bits)
{
    const int64_t max = ((int64_t)1 << (bits - 1)) - 1, min = -((int64_t)1 << (bits - 1));
    return (int32_t)(v > max ? max : (v < min ? min : v));
}
static inline uint32_t __QADD16(uint32_t a, uint32_t b)
{
    const uint32_t lo = (uint16_t)host_sat((int16_t)a + (int16_t)b, 16);
    const uint32_t hi = (uint16_t)host_sat((int16_t)(a >> 16) + (int16_t)(b >> 16), 16);
    return lo | (hi << 16);
}
static inline uint32_t __QSUB16(uint32_t a, uint32_t b)
{
    const uint32_t lo = (uint16_t)host_sat((int16_t)a - (int16_t)b, 16);
    const uint32_t hi = (uint16_t)host_sat((int16_t)(a >> 16) - (int16_t)(b >> 16), 16);
    return lo | (hi << 16);
}
static inline int32_t __QADD(int32_t a, int32_t b) { return host_sat((int64_t)a + b, 32); }
static inline int32_t __QSUB(int32_t a, int32_t b) { return host_sat((int64_t)a - b, 32); }
static inline uint32_t __get_APSR(void) { return 0; }
static inline uint32_t __get_PRIMASK(void) { return 0; }
static inline void __set_PRIMASK(uint32_t m) { (void)m; }
static inline void __disable_irq(void) {}
static inline void __enable_irq(void) {}
static inline void __DSB(void) {}
static inline void __ISB(void) {}
static inline uint8_t __CLZ(uint32_t v) { uint8_t n = 0; if (!v) return 32; while (!(v & 0x80000000u)) { v <<= 1; n++; } return n; }
#define __SSAT(ARG1, ARG2) host_sat((int32_t)(ARG1), (ARG2))
#define __USAT(ARG1, ARG2) ((uint32_t)((int32_t)(ARG1) < 0 ? 0 : ((int32_t)(ARG1) > ((1 << (ARG2)) - 1) ? ((1 << (ARG2)) - 1) : (int32_t)(ARG1))))
#define __PKHBT(ARG1, ARG2, ARG3) ((((uint32_t)(ARG1)) & 0x0000FFFFUL) | ((((uint32_t)(ARG2)) << (ARG3)) & 0xFFFF0000UL))
typedef struct { volatile uint32_t CYCCNT, CTRL; } DWT_Type;
typedef struct { volatile uint32_t DEMCR; } CoreDebug_Type;
typedef struct { volatile uint32_t FPDSCR; } FPU_Type;
extern DWT_Type lxr_host_dwt;
extern CoreDebug_Type lxr_host_coredebug;
extern FPU_Type lxr_host_fpu;
#define DWT (&lxr_host_dwt)
#define CoreDebug (&lxr_host_coredebug)
#define FPU (&lxr_host_fpu)
#define CoreDebug_DEMCR_TRCENA_Msk 0u
#define DWT_CTRL_CYCCNTENA_Msk 0u
#define FPU_FPDSCR_FZ_Msk 0u
extern GPIO_TypeDef lxr_host_gpio;   /* (the output jacks' switches: none plugged in) */
#define GPIOA (&lxr_host_gpio)
#define GPIOB (&lxr_host_gpio)
#define GPIOC (&lxr_host_gpio)
#define GPIOD (&lxr_host_gpio)
#define GPIOE (&lxr_host_gpio)
#define GPIOF (&lxr_host_gpio)
#define GPIOG (&lxr_host_gpio)
#define GPIOH (&lxr_host_gpio)
#define GPIOI (&lxr_host_gpio)
#define GPIOJ (&lxr_host_gpio)
#define GPIOK (&lxr_host_gpio)
#define GPIO_PIN_0 ((uint16_t)(1u << 0))
#define GPIO_PIN_1 ((uint16_t)(1u << 1))
#define GPIO_PIN_2 ((uint16_t)(1u << 2))
#define GPIO_PIN_3 ((uint16_t)(1u << 3))
#define GPIO_PIN_4 ((uint16_t)(1u << 4))
#define GPIO_PIN_5 ((uint16_t)(1u << 5))
#define GPIO_PIN_6 ((uint16_t)(1u << 6))
#define GPIO_PIN_7 ((uint16_t)(1u << 7))
#define GPIO_PIN_8 ((uint16_t)(1u << 8))
#define GPIO_PIN_9 ((uint16_t)(1u << 9))
#define GPIO_PIN_10 ((uint16_t)(1u << 10))
#define GPIO_PIN_11 ((uint16_t)(1u << 11))
#define GPIO_PIN_12 ((uint16_t)(1u << 12))
#define GPIO_PIN_13 ((uint16_t)(1u << 13))
#define GPIO_PIN_14 ((uint16_t)(1u << 14))
#define GPIO_PIN_15 ((uint16_t)(1u << 15))
extern uint32_t SystemCoreClock;
uint32_t HAL_GetTick(void);
uint32_t HAL_RCC_GetHCLKFreq(void);
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
uint32_t HAL_RNG_GetRandomNumber(RNG_HandleTypeDef *h);
HAL_StatusTypeDef HAL_RNG_GenerateRandomNumber(RNG_HandleTypeDef *h, uint32_t *v);
#endif
