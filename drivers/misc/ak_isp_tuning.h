#ifndef AK_ISP_TUNING_H
#define AK_ISP_TUNING_H

#include <linux/firmware.h>
#include <plat-anyka/ak_isp_drv.h>

#define AK_ISP_MAX_STYLES 16

struct tuning_module;

struct ak_isp_tuning {
	const struct firmware *firmware;	/* the fallback firmware file, or */
	void *buf;				/* the sensor's file, vmalloc()ed */
	const u8 *data;
	const struct tuning_module *modules;	/* module table of the file's version */
	unsigned int style_offset[AK_ISP_MAX_STYLES];
	unsigned int style_count;
};

int ak_isp_tuning_load(struct device *dev, const char *dir,
		      const char *sensor_name, const char *fallback,
		      unsigned int sensor_id, struct ak_isp_tuning *tuning);
int ak_isp_tuning_apply(const struct ak_isp_tuning *tuning, unsigned int style,
		       AK_ISP_SENSOR_CB *sensor, bool initialize_sensor);
int ak_isp_tuning_restart_sensor(const struct ak_isp_tuning *tuning,
				 unsigned int style, AK_ISP_SENSOR_CB *sensor);
void ak_isp_tuning_free(struct ak_isp_tuning *tuning);

#endif
