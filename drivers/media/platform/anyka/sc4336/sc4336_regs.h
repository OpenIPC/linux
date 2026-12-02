/* SPDX-License-Identifier: GPL-2.0 */
/*
 * SC4336 2560x1440 2-lane MIPI RAW10 init list.
 *
 * Copyright (C) 2012 Ingenic Semiconductor Co., Ltd.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 *
 * Copied in order and unchanged from sc4336_init_regs_2560_1440_25fps_mipi[]
 * in OpenIPC/openingenic kernel/sensors/t31/sc4336/sc4336.c (git blob
 * 3ff90e46, last commit 9da64f3d), lines 280-409. The SC4336_REG_END
 * terminator is not a write and is not included. The comment on each entry
 * is its line in that file.
 *
 * That driver runs the sensor from a 27 MHz MCLK (126 MHz pixel clock). The
 * AV130 ISP supplies a fixed 24 MHz, so the same PLL setting gives a
 * 112 MHz pixel clock here (see SC4336_PCLK_HZ in sc4336.c).
 *
 * The last entry (0x0100 = 0x01) starts streaming. sc4336.c skips it while
 * writing the list and writes it after the output window, the frame length
 * and flip/mirror are set.
 */
#ifndef SC4336_REGS_H
#define SC4336_REGS_H

#include <linux/types.h>

struct sc4336_reg {
	u16 addr;
	u8 val;
};

static const struct sc4336_reg sc4336_init_regs[] = {
	{0x0103, 0x01},	/* line 280 */
	{0x36e9, 0x80},	/* line 281 */
	{0x37f9, 0x80},	/* line 282 */
	{0x301f, 0x01},	/* line 283 */
	{0x30b8, 0x44},	/* line 284 */
	{0x3221, 0x66},	/* line 285 */
	{0x3253, 0x10},	/* line 286 */
	{0x3301, 0x0a},	/* line 287 */
	{0x3302, 0xff},	/* line 288 */
	{0x3305, 0x00},	/* line 289 */
	{0x3306, 0x90},	/* line 290 */
	{0x3308, 0x20},	/* line 291 */
	{0x330a, 0x01},	/* line 292 */
	{0x330b, 0xb0},	/* line 293 */
	{0x330d, 0xf0},	/* line 294 */
	{0x3333, 0x10},	/* line 295 */
	{0x335e, 0x06},	/* line 296 */
	{0x335f, 0x0a},	/* line 297 */
	{0x3364, 0x5e},	/* line 298 */
	{0x337d, 0x0e},	/* line 299 */
	{0x3390, 0x08},	/* line 300 */
	{0x3391, 0x09},	/* line 301 */
	{0x3392, 0x0f},	/* line 302 */
	{0x3393, 0x18},	/* line 303 */
	{0x3394, 0x60},	/* line 304 */
	{0x3395, 0xff},	/* line 305 */
	{0x3396, 0x08},	/* line 306 */
	{0x3397, 0x09},	/* line 307 */
	{0x3398, 0x0f},	/* line 308 */
	{0x3399, 0x0a},	/* line 309 */
	{0x339a, 0x18},	/* line 310 */
	{0x339b, 0x60},	/* line 311 */
	{0x339c, 0xff},	/* line 312 */
	{0x33a2, 0x04},	/* line 313 */
	{0x33ad, 0x3c},	/* line 314 */
	{0x33b2, 0x40},	/* line 315 */
	{0x33b3, 0x30},	/* line 316 */
	{0x33f8, 0x00},	/* line 317 */
	{0x33f9, 0xa0},	/* line 318 */
	{0x33fa, 0x00},	/* line 319 */
	{0x33fb, 0xe0},	/* line 320 */
	{0x33fc, 0x09},	/* line 321 */
	{0x33fd, 0x1f},	/* line 322 */
	{0x349f, 0x03},	/* line 323 */
	{0x34a6, 0x09},	/* line 324 */
	{0x34a7, 0x1f},	/* line 325 */
	{0x34a8, 0x28},	/* line 326 */
	{0x34a9, 0x28},	/* line 327 */
	{0x34aa, 0x01},	/* line 328 */
	{0x34ab, 0xd0},	/* line 329 */
	{0x34ac, 0x02},	/* line 330 */
	{0x34ad, 0x10},	/* line 331 */
	{0x34f8, 0x1f},	/* line 332 */
	{0x34f9, 0x20},	/* line 333 */
	{0x3630, 0xc0},	/* line 334 */
	{0x3631, 0x84},	/* line 335 */
	{0x3633, 0x44},	/* line 336 */
	{0x3637, 0x4c},	/* line 337 */
	{0x3641, 0x38},	/* line 338 */
	{0x3670, 0x56},	/* line 339 */
	{0x3674, 0xc0},	/* line 340 */
	{0x3675, 0xa0},	/* line 341 */
	{0x3676, 0xa0},	/* line 342 */
	{0x3677, 0x84},	/* line 343 */
	{0x3678, 0x88},	/* line 344 */
	{0x3679, 0x8a},	/* line 345 */
	{0x367c, 0x09},	/* line 346 */
	{0x367d, 0x0b},	/* line 347 */
	{0x367e, 0x08},	/* line 348 */
	{0x367f, 0x0f},	/* line 349 */
	{0x3696, 0x44},	/* line 350 */
	{0x3697, 0x54},	/* line 351 */
	{0x3698, 0x54},	/* line 352 */
	{0x36a0, 0x0f},	/* line 353 */
	{0x36a1, 0x1f},	/* line 354 */
	{0x36b0, 0x81},	/* line 355 */
	{0x36b1, 0x83},	/* line 356 */
	{0x36b2, 0x85},	/* line 357 */
	{0x36b3, 0x8b},	/* line 358 */
	{0x36b4, 0x09},	/* line 359 */
	{0x36b5, 0x0b},	/* line 360 */
	{0x36b6, 0x0f},	/* line 361 */
	{0x370f, 0x01},	/* line 362 */
	{0x3722, 0x09},	/* line 363 */
	{0x3724, 0x21},	/* line 364 */
	{0x3771, 0x09},	/* line 365 */
	{0x3772, 0x05},	/* line 366 */
	{0x3773, 0x05},	/* line 367 */
	{0x377a, 0x0f},	/* line 368 */
	{0x377b, 0x1f},	/* line 369 */
	{0x3905, 0x8c},	/* line 370 */
	{0x391d, 0x04},	/* line 371 */
	{0x3926, 0x21},	/* line 372 */
	{0x3933, 0x80},	/* line 373 */
	{0x3934, 0x03},	/* line 374 */
	{0x3935, 0x00},	/* line 375 */
	{0x3936, 0x1b},	/* line 376 */
	{0x3937, 0x76},	/* line 377 */
	{0x3938, 0x75},	/* line 378 */
	{0x3939, 0x00},	/* line 379 */
	{0x393a, 0x00},	/* line 380 */
	{0x39dc, 0x02},	/* line 381 */
	{0x3e00, 0x00},	/* line 382 */
	{0x3e01, 0x5d},	/* line 383 */
	{0x3e02, 0x40},	/* line 384 */
	{0x440e, 0x02},	/* line 385 */
	{0x4509, 0x28},	/* line 386 */
	{0x450d, 0x32},	/* line 387 */
	{0x5000, 0x06},	/* line 388 */
	{0x5799, 0x46},	/* line 389 */
	{0x579a, 0x77},	/* line 390 */
	{0x57d9, 0x46},	/* line 391 */
	{0x57da, 0x77},	/* line 392 */
	{0x5ae0, 0xfe},	/* line 393 */
	{0x5ae1, 0x40},	/* line 394 */
	{0x5ae2, 0x38},	/* line 395 */
	{0x5ae3, 0x30},	/* line 396 */
	{0x5ae4, 0x28},	/* line 397 */
	{0x5ae5, 0x38},	/* line 398 */
	{0x5ae6, 0x30},	/* line 399 */
	{0x5ae7, 0x28},	/* line 400 */
	{0x5ae8, 0x3f},	/* line 401 */
	{0x5ae9, 0x34},	/* line 402 */
	{0x5aea, 0x2c},	/* line 403 */
	{0x5aeb, 0x3f},	/* line 404 */
	{0x5aec, 0x34},	/* line 405 */
	{0x5aed, 0x2c},	/* line 406 */
	{0x36e9, 0x44},	/* line 407 */
	{0x37f9, 0x44},	/* line 408 */
	{0x0100, 0x01},	/* line 409 */
};

#endif
