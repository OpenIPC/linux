#ifndef _NVT_PRINTK_H_
#define _NVT_PRINTK_H_

#include <linux/device.h>
#include <linux/jump_label.h>
#include <linux/platform_device.h>

#ifdef CONFIG_NVT_PRINTK

#define NVT_PRINTK_LENGTH_LIMIT		(60)

#define NVT_NOTICE_RATELIMIT_INTERVAL	(5 * HZ)
#define NVT_NOTICE_RATELIMIT_BURST	(2)

#define NVT_INFO_RATELIMIT_INTERVAL	(1 * HZ)
#define NVT_INFO_RATELIMIT_BURST	(5)

#define NVT_NOTICE_PROBE_LIMIT		(3)
#define NVT_NOTICE_FREE_LIMIT		(3)

#define NVT_INFO_PROBE_LIMIT		(3)
#define NVT_INFO_FREE_LIMIT		(3)

#define NVT_DBG_PROFILE_LIMIT		(4)

DECLARE_STATIC_KEY_FALSE(nvt_dbg_profile_key);

struct platform_device *nvt_platform_bundle_simple(struct platform_driver *drv);

int _nvt_printk_register(struct device *dev);

int nvt_printk_register(struct device *dev);
void nvt_printk_unregister(struct device *dev);

extern __printf(2, 3)
void nvt_emerg(const struct device *dev, const char *fmt, ...);

extern __printf(2, 3)
void nvt_alert(const struct device *dev, const char *fmt, ...);

extern __printf(2, 3)
void nvt_crit(const struct device *dev, const char *fmt, ...);

extern __printf(2, 3)
void nvt_err(const struct device *dev, const char *fmt, ...);

extern __printf(2, 3)
void nvt_warn(const struct device *dev, const char *fmt, ...);

extern __printf(2, 3)
void nvt_notice(const struct device *dev, const char *fmt, ...);
extern __printf(2, 3)
void nvt_notice_probe(const struct device *dev, const char *fmt, ...);
extern __printf(2, 3)
void nvt_notice_free(const struct device *dev, const char *fmt, ...);

extern __printf(2, 3)
void nvt_info(const struct device *dev, const char *fmt, ...);
extern __printf(2, 3)
void nvt_info_probe(const struct device *dev, const char *fmt, ...);
extern __printf(2, 3)
void nvt_info_free(const struct device *dev, const char *fmt, ...);

void _nvt_dbg_profile(const struct device *dev, const char *fmt, ...);

#define nvt_dbg_profile(dev, fmt, ...)				\
do {								\
	if (static_branch_unlikely(&nvt_dbg_profile_key)) {	\
		_nvt_dbg_profile(dev, fmt, ##__VA_ARGS__);	\
	}							\
} while (0)

void __dynamic_nvt_dbg(struct _ddebug *descriptor,
		       const struct device *dev, const char *fmt, ...);

#define dynamic_nvt_dbg(dev, fmt, ...)				\
do {								\
	DEFINE_DYNAMIC_DEBUG_METADATA(descriptor, fmt);		\
	if (DYNAMIC_DEBUG_BRANCH(descriptor))			\
		__dynamic_nvt_dbg(&descriptor, dev, fmt,	\
				  ##__VA_ARGS__);		\
} while (0)

#define nvt_dbg(dev, format, ...)		     \
do {						     \
	dynamic_nvt_dbg(dev, format, ##__VA_ARGS__); \
} while (0)

#endif /* CONFIG_NVT_PRINTK */
#endif /* _NVT_PRINTK_H_ */
