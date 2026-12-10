#ifndef _SCHEDULER_H
#define _SCHEDULER_H

#include <stdint.h>

typedef struct {
    uint32_t sensor_io_errors;
    uint32_t display_io_errors;
    uint32_t control_io_errors;
    uint32_t uart_io_errors;
    uint32_t uart_frame_errors;
    uint32_t flash_io_errors;
    uint32_t flash_validation_errors;
    uint32_t uart_dropped_frames;
    uint32_t uart_receive_restart_errors;
} scheduler_diagnostics_t;

void scheduler(void);
void scheduler_init(void);

/* diagnostics 必须指向有效输出对象；函数同时采集 UART 驱动内部计数。 */
void scheduler_get_diagnostics(scheduler_diagnostics_t *diagnostics);

#endif
