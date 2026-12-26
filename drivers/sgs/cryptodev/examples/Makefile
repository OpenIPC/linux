CC=${CROSS_COMPILE}gcc

subdir-ccflags-y := -DSGS_CODING_STYLE_SANITIZER
LDFLAGS +=  -static -I. -I../  -I../.. -I../../../sgs_common/crypto/os/lnx/

target := aes-sgs-unique aes sha sha-copy test_aes_cbc_split test_cbc_iv des des3-ede sha1 \
sm3 sm4 sm3_1 sm4_1\
# sm2 

check: $(target)
	mkdir -p output
	mv $(target) output
	make -C cipher
	mv cipher/install output
clean:
	rm -rf *.o *~ $(target) output/
	make clean -C cipher
