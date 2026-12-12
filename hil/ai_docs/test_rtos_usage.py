"""Regression tests for application call checks. No compiler or board required."""
import json
from pathlib import Path
import subprocess
import sys
import unittest

from check_rtos_usage import inspect_source


def rules(source, **kwargs):
    return [item.rule for item in inspect_source(source, **kwargs)]


class RtosUsageTest(unittest.TestCase):
    def test_ignored_result(self):
        self.assertEqual(rules("""void boot(void) {
            rtos_init();
            (void)rtos_task_create(&h, 128U, start, NULL, 3U, "x");
            if (x) rtos_sem_init(&s, 0U, 2U);
        }"""), ["RTOS001"] * 3)

    def test_result_propagation(self):
        self.assertEqual(rules("""int boot(void) {
            int rc = rtos_init();
            if (rtos_mutex_init(&m) != RTOS_OK) { return rc; }
            return rtos_queue_init(&q, buffer, sizeof(buffer[0]), 10);
        }"""), [])

    def test_irq_context(self):
        calls = """void USART1_IRQHandler(void) {
            rtos_task_delay(0);
            rtos_mutex_take(&lock, RTOS_NO_WAIT);
            rtos_task_notify_wait(0, &value);
            rtos_queue_send(&q, copy(a, b), wait, RTOS_FALSE);
            rtos_task_suspend(NULL);
        }"""
        self.assertEqual(rules(calls), ["RTOS002"] * 5)

    def test_irq_nowait(self):
        self.assertEqual(rules("""void publish_from_isr(void) {
            rtos_sem_take(&s, RTOS_NO_WAIT);
            rtos_queue_recv(&q, &x, (rtos_tick_t)0U);
            rtos_queue_send(&q, &x, (0x00uL), 0U);
            rtos_event_wait(&e, bits, mode, (RTOS_NO_WAIT));
            rtos_task_suspend(&other);
        }"""), [])

    def test_explicit_irq_and_position(self):
        calls = "\nvoid my_callback(void) {\n    rtos_sem_take(&sem, 1);\n}"
        self.assertEqual(rules(calls), [])
        findings = list(inspect_source(calls, "x.c", ["my_callback"]))
        self.assertEqual(len(findings), 1)
        self.assertEqual((findings[0].path, findings[0].line, findings[0].rule),
                         ("x.c", 3, "RTOS002"))

    def test_suspension_and_critical_depth(self):
        self.assertEqual(rules("""void task(void) {
            RTOS_PORT_ENTER_CRITICAL();
            rtos_port_enter_critical();
            rtos_port_exit_critical();
            rtos_sem_take(&s, 1U);
            rtos_sched_suspend();
            RTOS_PORT_EXIT_CRITICAL();
            rtos_queue_recv(&q, dest, 10U);
            rtos_task_delay(0U);
            rtos_sched_resume();
            rtos_queue_recv(&q, dest, 10U);
        }"""), ["RTOS003", "RTOS003"])

    def test_temporary_storage(self):
        self.assertEqual(rules("""void setup(void) {
            rtos_tcb_t worker;
            _Alignas(8) rtos_stack_t stack[256];
            uint32_t state;
            return rtos_task_create_static(&worker, stack, 256, fn, (void *)&state, 1, "a");
        }"""), ["RTOS004"] * 3)

    def test_local_mask_and_self_control(self):
        self.assertEqual(rules("""void task(void) {
            uint32_t saved = RTOS_PORT_ENTER_LOCAL_CRITICAL();
            rtos_task_suspend(rtos_task_get_current());
            rtos_task_delete(0U);
            rtos_task_delete(&other);
            rtos_sem_take(&s, 1U);
            RTOS_PORT_EXIT_LOCAL_CRITICAL(saved);
            rtos_sem_take(&s, 1U);
        }"""), ["RTOS003"] * 3)

    def test_timer_worker_and_irq(self):
        self.assertEqual(rules("""void task(void) {
            rtos_sched_suspend();
            rtos_timer_start_at(&t, due);
            rtos_timer_fence_submit(&ticket);
            rtos_sched_resume();
        }
        void TIM2_IRQHandler(void) {
            RTOS_PORT_ENTER_CRITICAL();
            rtos_timer_start_at(&t, due);
            RTOS_PORT_EXIT_CRITICAL();
            rtos_task_suspend(rtos_task_get_current());
        }"""), ["RTOS003", "RTOS002"])

    def test_watchdog_result(self):
        self.assertEqual(rules("""int setup(void) {
            rtos_watchdog_init(&worker, 0U, 10U, 0U);
            return rtos_watchdog_init(&monitor, 0U, 10U, 0U);
        }"""), ["RTOS001"])

    def test_scopes_static_and_pointer(self):
        self.assertEqual(rules("""void setup(uint8_t *buf) {
            { uint8_t buf[128]; }
            static rtos_queue_t queue;
            return rtos_queue_init(&queue, buf, 4, 32);
        }"""), [])
        self.assertEqual(rules("""void setup(void) {
            uint8_t buf[128];
            { static uint8_t buf[128]; check(rtos_queue_init(&q, buf, 4, 32)); }
            return rtos_queue_init(&q, buf, 4, 32);
        }"""), ["RTOS004"])

    def test_stack_unit(self):
        self.assertEqual(rules("""int create(void) {
            return rtos_task_create_static(&t, stack, (uint32_t)sizeof(stack), f, 0, 2, "x");
        }"""), ["RTOS005"])
        self.assertEqual(rules("""int create(void) {
            return rtos_task_create_static(&t, stack, sizeof(stack) / sizeof(stack[0]),
                                           f, 0, 2, "x");
        }"""), [])

    def test_comments_strings_directives(self):
        self.assertEqual(rules(r'''
            #define SKIP() rtos_init()
            void EXTI1_IRQHandler(void) {
                // rtos_task_delay(3);
                /* rtos_queue_recv(&q, &s, 99);
                   rtos_init(); */
                const char *text = "escaped \" RTOS_PORT_ENTER_CRITICAL(); rtos_init();";
                char close_brace = '}';
                rtos_sem_take(&sem, 0U);
            }
        '''), [])

    def test_bad_delimiter(self):
        with self.assertRaises(ValueError):
            rules("void broken(void) { rtos_init();")

    def test_invalid_input_is_not_clean(self):
        tool = Path(__file__).with_name("check_rtos_usage.py")
        result = subprocess.run([sys.executable, "-B", str(tool), "--json",
                                 str(tool.with_suffix(".missing"))],
                                stdout=subprocess.PIPE, encoding="utf-8")
        self.assertEqual(result.returncode, 2)
        self.assertTrue(json.loads(result.stdout)["errors"])


if __name__ == "__main__":
    unittest.main()
