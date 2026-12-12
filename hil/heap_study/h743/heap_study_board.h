/** @file heap_study_board.h
 * @brief Select the memory region for the isolated H743 benchmark arena.
 */
#ifndef RTOS_HIL_HEAP_STUDY_BOARD_H_
#define RTOS_HIL_HEAP_STUDY_BOARD_H_

#if HEAP_STUDY_DTCM
#define HEAP_STUDY_ARENA __attribute__((section(".h743_dtcm_bench.heap"), aligned(32)))
#else
#define HEAP_STUDY_ARENA __attribute__((section(".h743_axi_bench.heap"), aligned(32)))
#endif

#endif
