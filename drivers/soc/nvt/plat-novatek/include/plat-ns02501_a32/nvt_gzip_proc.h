/**
    NVT OTP PROC header

    @file       nvt_otp_pric.h
    @ingroup
    @note
    Copyright   Novatek Microelectronics Corp. 2021.  All rights reserved.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 2 as
    published by the Free Software Foundation.
*/

#ifndef __SOC_NVT_OTP_PROC_H
#define __SOC_NVT_OTP_PROC_H


#define NVTGZIP_IOC_MAGIC       'G'

typedef struct {
	unsigned int physical_data_buffer_addr_src;		//Physical address of data buffer source
	unsigned int physical_data_buffer_addr_dst;		//Physical address of data buffer destination
	unsigned int bfc_src_size;						//source data size
	unsigned int *bfc_dst_size;						//destination data buffer size's address
} NVT_GZIP_IOARG_UNCOMPRESS;

#define NVT_GZIP_IOCMD_UNCOMPRESS_ID		_IOWR(NVTGZIP_IOC_MAGIC, 1, NVT_GZIP_IOARG_UNCOMPRESS)



#endif