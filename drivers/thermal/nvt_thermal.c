#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/of_device.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/cpe_trim.h>
#include <soc/nvt/nvt_soc.h>

#include "thermal_core.h"

#define REG_NTM_RESET		(0x0)
#define REG_NTM_TEMP		(0x4)

/* bit[7]  , 1 == positive, 0 == value
 * bit[6:0], value */
#define TRIM_VALUE_POSITIVE	(0x80)
#define TRIM_VALUE_MASK		(0x7F)

#define CODE_BASE_671		(228)
#define CODE_BASE_673		(247)

#define BASE_TEMPERATURE	(25000)
#define MILLI_C_PER_CODE	(1300)

struct nvt_tsensor {
	struct device *dev;
	struct thermal_zone_device *tzd;
	void __iomem *base;
	u32 id;
	u32 thres_temp;
	int trim_val;			/* Temperature trim value from OTP	*/
	int last_temperature;		/* Last temperature			*/
	int temperature;		/* Current temperature			*/
	struct work_struct thermal_wq;
};

static struct nvt_tsensor *g_sensor;
/* Room temperature code base, used for RAW to temperature conversion */
static int code_base;

static inline u8 ntm_read8(struct nvt_tsensor *sensor, const u32 offset)
{
	return readb(sensor->base + offset);
}

static inline u32 ntm_read32(struct nvt_tsensor *sensor, const u32 offset)
{
	return readl(sensor->base + offset);
}

static inline void ntm_write8(struct nvt_tsensor *sensor, const u32 offset,
			      u8 val)
{
	writeb(val, sensor->base + offset);
}

static inline int raw_to_temp(int raw)
{
	return ((raw - code_base) * MILLI_C_PER_CODE) + BASE_TEMPERATURE;
}

static inline int temp_to_raw(int temp)
{
	return ((temp - BASE_TEMPERATURE) / MILLI_C_PER_CODE) + code_base;
}

static inline void nvt_thermal_reset(struct nvt_tsensor *sensor)
{
	u8 val = ntm_read8(sensor, REG_NTM_RESET);

	ntm_write8(sensor, REG_NTM_RESET, val | 0x1);
	ntm_write8(sensor, REG_NTM_RESET, val & ~0x1);
}

static int nvt_thermal_get_raw(struct nvt_tsensor *sensor)
{
	int raw;
	int adj_raw;
	int trim_val = sensor->trim_val;

	raw = (int)ntm_read32(sensor, REG_NTM_TEMP);

	/* ideal = code - trim */
	adj_raw = raw - trim_val;

	dev_dbg(sensor->dev, "raw = %d - %d = %d\n", raw, trim_val, adj_raw);
	return adj_raw;
}

static int nvt_thermal_get_temp(struct nvt_tsensor *sensor)
{
	int offset;
	int raw = nvt_thermal_get_raw(sensor);
	int temp = raw_to_temp(raw);

#ifdef CONFIG_NVT_THERMAL_FAKE_TRIM_DATA
	/* Get offset from thermal zone's parameter and add to temperature */
	offset = thermal_zone_get_offset(sensor->tzd);
#else
	offset = 0;
#endif

	temp += offset;

	dev_dbg(sensor->dev, "temp = %d (offset = %d), code_base = %d\n", temp, offset, code_base);

	return temp;
}

static int nvt_thermal_ops_get_temp(void *__data, int *temp)
{
	*temp = nvt_thermal_get_temp((struct nvt_tsensor*)__data);
	return 0;
}

static int nvt_thermal_ops_get_trend(void *__data, int trip, enum thermal_trend *trend)
{
	int trip_temp = 0, trip_hyst = 0;
	struct nvt_tsensor *sensor = (struct nvt_tsensor *)__data;

	/* Get trip temperature & hysteresis */
	if (likely(sensor->tzd)) {
		if (likely(sensor->tzd->ops->get_trip_temp))
			sensor->tzd->ops->get_trip_temp(sensor->tzd, trip, &trip_temp);

		if (likely(sensor->tzd->ops->get_trip_hyst))
			sensor->tzd->ops->get_trip_hyst(sensor->tzd, trip, &trip_hyst);
	}

	/* Save previous temperature */
	sensor->last_temperature = sensor->temperature;

	/* Get current temperature and save it */
	sensor->temperature = nvt_thermal_get_temp(sensor);

	dev_dbg(sensor->dev, "Current/Last temperature is %d, %d\n", sensor->temperature, sensor->last_temperature);
	dev_dbg(sensor->dev, "temp - trip =  %d, hyst = %d\n", sensor->temperature - trip_temp, trip_hyst);

	/* Calculate current trend */
	/* Current temperature is higher than last */
	if (sensor->temperature > sensor->last_temperature)
		*trend = THERMAL_TREND_RAISING;
	/* Current temperature is lower than last */
	else if (sensor->temperature < sensor->last_temperature)
		/* Report stable if trip_temp >= temp > (trip_temp - trip_hyst) */
		if ((sensor->temperature <= trip_temp) && (sensor->temperature > (trip_temp - trip_hyst)))
			*trend = THERMAL_TREND_STABLE;
		else
			*trend = THERMAL_TREND_DROPPING;
	else
		*trend = THERMAL_TREND_STABLE;

	switch (*trend) {
	case THERMAL_TREND_RAISING:
		dev_dbg(sensor->dev, "Trend is RAISING\n");
		break;

	case THERMAL_TREND_DROPPING:
		dev_dbg(sensor->dev, "Trend is DROPPING\n");
		break;

	default:
		dev_dbg(sensor->dev, "Trend is STABLE\n");
		break;
	}

	return 0;
}

static struct thermal_zone_of_device_ops nvt_of_thermal_ops = {
	.get_temp	= nvt_thermal_ops_get_temp,
	.get_trend	= nvt_thermal_ops_get_trend,
};

static const struct of_device_id of_nvt_thermal_match[] = {
	{ .compatible = "nvt,tsensor" },
	{ /* end */ }
};
MODULE_DEVICE_TABLE(of, of_nvt_thermal_match);

static void nvt_thermal_trim_init(struct nvt_tsensor *sensor)
{
#ifdef CONFIG_NVT_THERMAL_TRIM_DATA
	int val = 0, ret = 0;

	/* The following parameters for CPE must be sync to .dts file */
	/* Trim data #3 valid? */
	if (ntcpe_get_OTPValid("TEMP", "TEMP_SENSOR_TRIM3_VALID")) {
		ret = ntcpe_get_OTPData( "TEMP", "TRIM3_TEMP_SENSOR", &val);
		dev_info(sensor->dev, "Thermal trim3 valid! (0x%X)\n", val);
	/* Trim data #2 valid? */
	} else if (ntcpe_get_OTPValid("TEMP", "TEMP_SENSOR_TRIM2_VALID")) {
		ret = ntcpe_get_OTPData( "TEMP", "TRIM2_TEMP_SENSOR", &val);
		dev_info(sensor->dev, "Thermal trim2 valid! (0x%X)\n", val);
	/* Trim data #1 valid? */
	} else if (ntcpe_get_OTPValid("TEMP", "TEMP_SENSOR_TRIM1_VALID")) {
		ret = ntcpe_get_OTPData( "TEMP", "TRIM1_TEMP_SENSOR", &val);
		dev_info(sensor->dev, "Thermal trim1 valid! (0x%X)\n", val);
	} else {
		dev_info(sensor->dev, "No valid thermal trim data\n");
	}

	if (ret) {
		dev_err(sensor->dev, "Read thermal trim data fail\n");
		val = 0;
	}

	/* trim = 25_degree_code - code_base
	 * ideal_code = current_code - trim */

	/* The trimming value is positive (trim > 0) */
	if (val & TRIM_VALUE_POSITIVE)
		val &= TRIM_VALUE_MASK;
	/* The trimming value is negative (trim < 0) */
	else
		val = (0 - (val & TRIM_VALUE_MASK));

	sensor->trim_val = val;
	dev_info(sensor->dev, "trim val = %d\n", sensor->trim_val);
#endif
}

static int nvt_thermal_probe(struct platform_device *pdev)
{
	int i;
	struct device *dev = &pdev->dev;

	struct nvt_tsensor *sensor;
	struct resource *res;
	const struct thermal_trip *trip;

	/* Store code base */
	/* The code base of NT72671 */
	if (get_soc_id() == NVT72671_CHIPID)
		code_base = CODE_BASE_671;
	/* The code base of NT72673 and before */
	else
		code_base = CODE_BASE_673;

	/* init sensor data */
	sensor = devm_kzalloc(dev, sizeof(*sensor), GFP_KERNEL);
	if (!sensor) {
		dev_err(dev, "allocation failed\n");
		return -ENOMEM;
	}
	sensor->id = 0;
	sensor->dev = dev;
	dev_set_drvdata(dev, sensor);
	g_sensor = sensor; /* save it for NTK driver */

	/* IO remap */
	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	sensor->base = devm_ioremap_resource(dev, res);
	if (IS_ERR(sensor->base)) {
		dev_err(dev, "failed to get io address\n");
		return PTR_ERR(sensor->base);
	}

	/* init thermal zone */
	sensor->tzd = devm_thermal_zone_of_sensor_register(dev,
							   sensor->id, sensor,
							   &nvt_of_thermal_ops);
	if (IS_ERR(sensor->tzd)) {
		int ret = PTR_ERR(sensor->tzd);
		sensor->tzd = NULL;
		dev_err(dev, "failed to register sensor id %d: %d\n",
			sensor->id, ret);
		return ret;
	}

	/* init trip points */
	trip = of_thermal_get_trip_points(sensor->tzd);
	for (i = 0; i < of_thermal_get_ntrips(sensor->tzd); i++) {
		if (trip[i].type == THERMAL_TRIP_PASSIVE) {
			sensor->thres_temp = trip[i].temperature;
			break;
		}
	}

	nvt_thermal_reset(sensor);
	nvt_thermal_trim_init(sensor);

	/* Get current temperature */
	sensor->last_temperature = nvt_thermal_get_temp(sensor);

	dev_info(dev, "temp = %d threshold = %d\n",
		 sensor->last_temperature, sensor->thres_temp);

	return 0;
}

static int nvt_thermal_remove(struct platform_device *pdev)
{
	/* struct nvt_sesnor *sensor = dev_get_drvdata(pdev->dev); */

	return 0;
}

#ifdef CONFIG_PM_SLEEP
static int nvt_thermal_suspend(struct device *dev)
{
	/* struct nvt_tsensor *sensor = dev_get_drvdata(dev); */

	return 0;
}

static int nvt_thermal_resume(struct device *dev)
{
	struct nvt_tsensor *sensor = dev_get_drvdata(dev);

	nvt_thermal_reset(sensor);
	return 0;
}
static SIMPLE_DEV_PM_OPS(nvt_thermal_pm_ops, nvt_thermal_suspend,
			 nvt_thermal_resume);
#endif

static struct platform_driver nvt_thermal_driver = {
	.probe = nvt_thermal_probe,
	.remove = nvt_thermal_remove,
	.driver = {
		.name = "nvt_thermal",
		.of_match_table = of_nvt_thermal_match,
#ifdef CONFIG_PM_SLEEP
		.pm = &nvt_thermal_pm_ops,
#endif
	},
};
module_platform_driver(nvt_thermal_driver);

/* Export for NTK driver */
int nvt_get_thermal_val(void)
{
	return nvt_thermal_get_raw(g_sensor);
}
EXPORT_SYMBOL_GPL(nvt_get_thermal_val);
