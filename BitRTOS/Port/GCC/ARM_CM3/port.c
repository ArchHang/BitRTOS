/**
 * @file    port.c
 * @brief   Arm GNU Cortex-M3 整数端口。仅编译本入口，见 Port/README.md。
 */
#if !defined(__ARM_ARCH_7M__)
#error "The selected Cortex-M3 port does not match the target architecture"
#endif

#define PORT_HAS_FPU 0
#include "../common/cortex_m.inc"
