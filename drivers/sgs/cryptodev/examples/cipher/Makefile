#
# Copyright (c) [2019~2025] Sgs Technology Ltd.
#
#
# This software is licensed under the terms of the GNU General Public
# License version 2, as published by the Free Software Foundation, and
# may be copied, distributed, and modified under those terms.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License version 2 for more details.
#

CC=$(CROSS_COMPILE)gcc

subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZER
CFLAGS += -I. \
	  -I../../../ \
	  -I../../crypto/ \
	  -I../../../drv/lnx/ \
	  -I../../../../sgs_common/crypto/os/lnx/ \
	  -I../../../../sgs_common/include/

ciphers := cipher_aes_sync cipher_aes_async cipher_aes_speed_sync cipher_aes_speed_async \
                         cipher_aes256_sync cipher_aes256_async cipher_aes256_speed_sync cipher_aes256_speed_async \
			 cipher_hash256_sync cipher_hash256_async cipher_hash256_speed_sync cipher_hash256_speed_async \
			 cipher_rsa_sync cipher_rsa_speed_sync cipher_rsa4096_sync cipher_rsa4096_speed_sync \
			 fullspeed sha_speed cipher_sm2_sync cipher_sm2_speed_sync

all: $(ciphers)
	mkdir -p install
	mv $(ciphers) install

clean:
	rm -f *.o *~ $(ciphers)
	rm -fr install

