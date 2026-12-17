/**
 * @file diagnostics.c
 * @brief 在低优先级任务导出一个冻结窗口，供 tools/bitrtos.py diagnose 读取。
 * @details 只输出整数和临界区文件名，回调独占输出通道。FNV-1a 用于发现传输错误。
 */
#include "ai_examples.h"

#if RTOS_CONFIG_USE_DIAG

typedef struct diag_writer {
    ai_example_diag_write_t write_line;
    uint32_t checksum;
} diag_writer_t;

/* 每行最多 14 个十进制数，加上帧头和可选文件名。拒绝溢出和分隔符注入。 */
static rtos_status_t write_record(diag_writer_t *writer, char tag, const uint32_t *fields,
                                  uint32_t count, const char *file)
{
    char line[224] = {'B', 'D', '1', '|', tag};
    uint32_t size = 5U;

    if (count > 14U) {
        return RTOS_ERR_OVERFLOW;
    }

    for (uint32_t i = 0U; i < count; ++i) {
        uint32_t value = fields[i];
        char digits[10];
        uint32_t used = 0U;

        line[size++] = '|';
        do {
            digits[used++] = (char)('0' + value % 10U);
            value /= 10U;
        } while (value != 0U);

        while (used != 0U) {
            line[size++] = digits[--used];
        }
    }

    if (file != NULL) {
        line[size++] = '|';
        while (*file != '\0') {
            if (size >= sizeof(line) - 2U) {
                return RTOS_ERR_OVERFLOW;
            }

            if (*file == '|' || *file == '\r' || *file == '\n') {
                return RTOS_ERR_PARAM;
            }

            line[size++] = *file++;
        }
    }

    for (uint32_t i = 0U; i < size; ++i) {
        writer->checksum = (writer->checksum ^ (uint8_t)line[i]) * UINT32_C(16777619);
    }

    line[size++] = '\r';
    line[size++] = '\n';

    return writer->write_line(line, size);
}

static rtos_status_t write_critical(diag_writer_t *writer, char tag,
                                    const rtos_diag_critical_t *stats)
{
    const uint32_t fields[] = {
        stats->count, stats->over_limit, stats->pre_masked, stats->maximum,
        stats->start, stats->line, stats->saved_mask, stats->primask, stats->depth,
        stats->actor.task_id, stats->actor.epoch, stats->actor.irq,
    };

    return write_record(writer, tag, fields, 12U, stats->file != NULL ? stats->file : "-");
}

static rtos_status_t write_event(diag_writer_t *writer, uint32_t session, uint32_t index)
{
    rtos_diag_event_t event;
    const rtos_status_t result = rtos_diag_read(session, index, &event);

    if (result != RTOS_OK) {
        return result;
    }

    const uint32_t fields[] = {
        index, event.flow, event.sequence, event.stage, (uint32_t)(-event.status),
        event.stamp, event.tick, event.actor.task_id, event.actor.epoch, event.actor.irq,
    };

    return write_record(writer, 'E', fields, 10U, NULL);
}

rtos_status_t ai_example_diag_export(ai_example_diag_write_t write_line)
{
    if (write_line == NULL) {
        return RTOS_ERR_NULL;
    }

    rtos_diag_report_t report;
    rtos_status_t status = rtos_diag_snapshot(&report);

    if (status != RTOS_OK) {
        return status;
    }

    if (report.running != RTOS_FALSE) {
        return RTOS_ERR_BUSY;
    }

    diag_writer_t writer = {write_line, UINT32_C(2166136261)};
    const uint32_t header[] = {
        report.session, report.source, report.frequency_hz, report.tick_hz,
        report.start, report.start_tick, report.end, report.end_tick, report.clock_state,
        report.limit, report.total, report.overwritten, report.rejected,
        report.mask_kind,
    };

    status = write_record(&writer, 'B', header, 14U, NULL);
    if (status == RTOS_OK) {
        status = write_critical(&writer, 'G', &report.global);
    }

    if (status == RTOS_OK) {
        status = write_critical(&writer, 'L', &report.local);
    }

    for (uint32_t index = report.overwritten; status == RTOS_OK && index < report.total;) {
        ++index;
        status = write_event(&writer, report.session, index);
    }

    if (status != RTOS_OK) {
        return status;
    }

    const uint32_t trailer[] = {report.session, writer.checksum};

    return write_record(&writer, 'Z', trailer, 2U, NULL);
}

#endif /* RTOS_CONFIG_USE_DIAG */
