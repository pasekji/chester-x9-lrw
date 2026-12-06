/*
 * Compatibility shim for LoRaWAN modems with older firmware.
 *
 * The ctr_lrw_v2 driver finishes the modem setup with "AT$ASYNC=0". Older modem
 * firmware does not know this command (answers +ERR=-1) and the whole setup
 * fails, although the modem works fine without it - it simply keeps reporting
 * events (join, downlink) asynchronously, which the driver handles as well.
 *
 * The driver function is wrapped at link time (see CMakeLists.txt) so the SDK
 * sources stay untouched: an "unknown command" answer is tolerated.
 */

/* Zephyr includes */
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

/* Standard includes */
#include <errno.h>
#include <stdbool.h>

LOG_MODULE_REGISTER(app_lrw_compat, LOG_LEVEL_INF);

struct ctr_lrw_v2_talk;

int __real_ctr_lrw_v2_talk_at_async(struct ctr_lrw_v2_talk *talk, bool async);

int __wrap_ctr_lrw_v2_talk_at_async(struct ctr_lrw_v2_talk *talk, bool async)
{
	int ret = __real_ctr_lrw_v2_talk_at_async(talk, async);

	if (ret == -EILSEQ) {
		LOG_WRN("Modem does not support AT$ASYNC - continuing without it");
		return 0;
	}

	return ret;
}
