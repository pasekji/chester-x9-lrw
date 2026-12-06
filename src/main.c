/*
 * CHESTER + CHESTER-X9 (slot A): output channel 1 controlled by LoRaWAN downlinks.
 *
 * Downlink payload (plain ASCII text, any port):
 *   "on"                 switch the output on
 *   "off"                switch the output off
 *   "pulse <duration>"   switch on, then off after the duration
 *                        (number + optional unit ms | s | m | h, default ms)
 *
 * Status uplink (6 bytes): see send_status().
 */

#include "app.h"
#include "app_command.h"
#include "app_output.h"

/* CHESTER includes */
#include <chester/ctr_lrw_v2.h>

/* Zephyr includes */
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>

/* Standard includes */
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

LOG_MODULE_REGISTER(main, LOG_LEVEL_DBG);

#define REPORT_INTERVAL K_SECONDS(CONFIG_APP_REPORT_INTERVAL)
#define PULSE_MAX_MS    ((uint32_t)CONFIG_APP_PULSE_MAX_DURATION * 1000U)

BUILD_ASSERT((uint64_t)CONFIG_APP_PULSE_MAX_DURATION * 1000U <= UINT32_MAX,
	     "CONFIG_APP_PULSE_MAX_DURATION does not fit into milliseconds");

#define JOIN_RETRY_DELAY_S    60
#define SEND_FAILURES_TO_JOIN 3

/* Reason of the status uplink (first payload byte) */
enum status_reason {
	STATUS_REASON_BOOT = 0,
	STATUS_REASON_PERIODIC = 1,
	STATUS_REASON_COMMAND_OK = 2,
	STATUS_REASON_PULSE_DONE = 3,
	STATUS_REASON_COMMAND_ERR = 4,
};

#define EVENT_COMMAND_OK  BIT(0)
#define EVENT_PULSE_DONE  BIT(1)
#define EVENT_COMMAND_ERR BIT(2)
#define EVENT_ALL         (EVENT_COMMAND_OK | EVENT_PULSE_DONE | EVENT_COMMAND_ERR)

static K_EVENT_DEFINE(m_events);

int app_execute(const char *text)
{
	int ret;

	struct app_command cmd;

	ret = app_command_parse(text, PULSE_MAX_MS, &cmd);
	if (ret) {
		LOG_WRN("Invalid command \"%s\": %d", text, ret);
		k_event_post(&m_events, EVENT_COMMAND_ERR);
		return ret;
	}

	ret = app_output_apply(&cmd);
	if (ret) {
		LOG_ERR("Call `app_output_apply` failed: %d", ret);
		k_event_post(&m_events, EVENT_COMMAND_ERR);
		return ret;
	}

	k_event_post(&m_events, EVENT_COMMAND_OK);

	return 0;
}

static void pulse_done_handler(void)
{
	k_event_post(&m_events, EVENT_PULSE_DONE);
}

/*
 * Runs in the context of the LoRaWAN driver - it must not call the
 * ctr_lrw_v2_* API. The command is executed right away, the confirming
 * uplink is sent by the main thread.
 */
static void lrw_event_handler(enum ctr_lrw_v2_event event, const char *line, void *param)
{
	switch (event) {
	case CTR_LRW_V2_EVENT_START_OK:
		LOG_INF("Modem started");
		break;
	case CTR_LRW_V2_EVENT_JOIN_OK:
		LOG_INF("Joined network");
		break;
	case CTR_LRW_V2_EVENT_JOIN_ERR:
		LOG_WRN("Join failed");
		break;
	case CTR_LRW_V2_EVENT_SEND_OK:
		LOG_DBG("Uplink confirmed");
		break;
	case CTR_LRW_V2_EVENT_SEND_ERR:
		LOG_WRN("Uplink not confirmed");
		break;
	case CTR_LRW_V2_EVENT_RECV:
		/*
		 * The driver passes the payload as a NUL-terminated string, which is
		 * why the command protocol is text based (no 0x00 bytes).
		 */
		if (line != NULL) {
			LOG_INF("Downlink: \"%s\"", line);
			app_execute(line);
		}
		break;
	default:
		LOG_DBG("Unhandled event: %d", event);
		break;
	}
}

static void connect(void)
{
	int ret;

	for (;;) {
		ret = ctr_lrw_v2_start();
		if (ret) {
			LOG_ERR("Call `ctr_lrw_v2_start` failed: %d", ret);
		} else {
			ret = ctr_lrw_v2_join();
			if (ret) {
				LOG_ERR("Call `ctr_lrw_v2_join` failed: %d", ret);
			} else {
				return;
			}
		}

		LOG_WRN("Network not available - retrying in %d seconds", JOIN_RETRY_DELAY_S);

		k_sleep(K_SECONDS(JOIN_RETRY_DELAY_S));
	}
}

/*
 * Status uplink:
 *   byte 0     reason (enum status_reason)
 *   byte 1     output state (0 = off, 1 = on)
 *   byte 2-5   remaining pulse time in milliseconds (uint32, big endian; 0 = no pulse)
 */
static int send_status(enum status_reason reason)
{
	int ret;

	struct app_output_state state;

	app_output_get_state(&state);

	static uint8_t buf[6];

	buf[0] = (uint8_t)reason;
	buf[1] = state.is_on ? 1 : 0;
	sys_put_be32(state.pulse_remaining_ms, &buf[2]);

	LOG_INF("Sending status (reason: %d, output: %d, pulse remaining: %u ms)", reason,
		state.is_on, state.pulse_remaining_ms);

	struct ctr_lrw_send_opts opts = CTR_LRW_SEND_OPTS_DEFAULTS;

	ret = ctr_lrw_v2_send(&opts, buf, sizeof(buf));
	if (ret) {
		LOG_ERR("Call `ctr_lrw_v2_send` failed: %d", ret);
		return ret;
	}

	return 0;
}

int main(void)
{
	int ret;

	LOG_INF("Build time: " __DATE__ " " __TIME__);

	/* The output works (via shell) even when the network is not available */
	ret = app_output_init(pulse_done_handler);
	if (ret) {
		LOG_ERR("Call `app_output_init` failed: %d", ret);
		k_oops();
	}

	ret = ctr_lrw_v2_init(lrw_event_handler);
	if (ret) {
		LOG_ERR("Call `ctr_lrw_v2_init` failed: %d", ret);
		k_oops();
	}

	connect();

	enum status_reason reason = STATUS_REASON_BOOT;
	int send_failures = 0;

	for (;;) {
		ret = send_status(reason);
		if (ret) {
			if (++send_failures >= SEND_FAILURES_TO_JOIN) {
				LOG_WRN("Repeated send failure - reconnecting");
				send_failures = 0;
				connect();
			}
		} else {
			send_failures = 0;
		}

		uint32_t events = k_event_wait(&m_events, EVENT_ALL, false, REPORT_INTERVAL);

		k_event_clear(&m_events, events);

		if (events & EVENT_COMMAND_ERR) {
			reason = STATUS_REASON_COMMAND_ERR;
		} else if (events & EVENT_COMMAND_OK) {
			reason = STATUS_REASON_COMMAND_OK;
		} else if (events & EVENT_PULSE_DONE) {
			reason = STATUS_REASON_PULSE_DONE;
		} else {
			reason = STATUS_REASON_PERIODIC;
		}
	}

	return 0;
}
