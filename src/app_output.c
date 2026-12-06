#include "app_output.h"

/* CHESTER includes */
#include <chester/drivers/ctr_x9.h>

/* Zephyr includes */
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

/* Standard includes */
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>

LOG_MODULE_REGISTER(app_output, LOG_LEVEL_DBG);

/* CHESTER-X9 in slot A, output channel 1 */
#define OUTPUT_CHANNEL CTR_X9_OUTPUT_1

static const struct device *m_dev = DEVICE_DT_GET(DT_NODELABEL(ctr_x9_a));

static K_MUTEX_DEFINE(m_lock);
static bool m_is_on;
static bool m_pulse_active;
static int64_t m_pulse_deadline;
static app_output_pulse_done_cb m_pulse_done_cb;

/* Call with m_lock held */
static int set_output(bool is_on)
{
	int ret;

	ret = ctr_x9_set_output(m_dev, OUTPUT_CHANNEL, is_on);
	if (ret) {
		LOG_ERR("Call `ctr_x9_set_output` failed: %d", ret);
		return ret;
	}

	m_is_on = is_on;

	LOG_INF("Output 1: %s", is_on ? "ON" : "OFF");

	return 0;
}

static void pulse_work_handler(struct k_work *work)
{
	bool done = false;

	k_mutex_lock(&m_lock, K_FOREVER);

	/*
	 * The deadline check covers the case when a new command arrived while
	 * this handler was already waiting for the lock: a cancelled pulse has
	 * m_pulse_active cleared, a restarted pulse has a deadline in the future.
	 */
	if (m_pulse_active && k_uptime_get() >= m_pulse_deadline) {
		m_pulse_active = false;
		set_output(false);
		done = true;
	}

	k_mutex_unlock(&m_lock);

	if (done && m_pulse_done_cb != NULL) {
		m_pulse_done_cb();
	}
}

static K_WORK_DELAYABLE_DEFINE(m_pulse_work, pulse_work_handler);

int app_output_init(app_output_pulse_done_cb cb)
{
	if (!device_is_ready(m_dev)) {
		LOG_ERR("Device not ready");
		return -ENODEV;
	}

	m_pulse_done_cb = cb;

	k_mutex_lock(&m_lock, K_FOREVER);
	int ret = set_output(false);
	k_mutex_unlock(&m_lock);

	return ret;
}

int app_output_apply(const struct app_command *cmd)
{
	int ret;

	k_mutex_lock(&m_lock, K_FOREVER);

	/* Any new command supersedes a pulse in progress */
	m_pulse_active = false;
	k_work_cancel_delayable(&m_pulse_work);

	switch (cmd->type) {
	case APP_COMMAND_ON:
		ret = set_output(true);
		break;

	case APP_COMMAND_OFF:
		ret = set_output(false);
		break;

	case APP_COMMAND_PULSE:
		ret = set_output(true);
		if (ret) {
			break;
		}

		LOG_INF("Pulse duration: %u ms", cmd->duration_ms);

		m_pulse_deadline = k_uptime_get() + cmd->duration_ms;
		m_pulse_active = true;
		k_work_reschedule(&m_pulse_work, K_MSEC(cmd->duration_ms));
		break;

	default:
		ret = -EINVAL;
		break;
	}

	k_mutex_unlock(&m_lock);

	return ret;
}

void app_output_get_state(struct app_output_state *state)
{
	k_mutex_lock(&m_lock, K_FOREVER);

	state->is_on = m_is_on;
	state->pulse_remaining_ms = 0;

	if (m_pulse_active) {
		int64_t remaining = m_pulse_deadline - k_uptime_get();

		/* An expired pulse that is just about to be switched off still reports 1 ms */
		state->pulse_remaining_ms = remaining > 0 ? (uint32_t)remaining : 1;
	}

	k_mutex_unlock(&m_lock);
}
