/*
 * uart_ut.c- Sgs
 *
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
 *
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License version 2 for more details.
 *
 */

#include <stdio.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/time.h>
#include <time.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <stdint.h>
#include <assert.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/time.h>
#include <getopt.h>
#include <linux/serial.h>

#define msleep(x) usleep(x * 1000)
#define TX_SIZE   64
#define RX_SIZE   256

static char *  device = "/dev/ttyS1";
static int     options_flag;
static int     set_termios_flag;
static int     trans_size = 0;
static speed_t speed;
static char *  put_file = NULL;
static char *  get_file = NULL;

typedef unsigned int  u32;
typedef unsigned char u8;

#define TABLE_LEN 31

static const u32 baud_bits[TABLE_LEN] = {B4000000, B3500000, B3000000, B2500000, B2000000, B1500000, B1152000, B1000000,
                                         B921600,  B576000,  B500000,  B460800,  B230400,  B115200,  B57600,   B38400,
                                         B19200,   B9600,    B4800,    B2400,    B1800,    B1200,    B600,     B300,
                                         B200,     B150,     B134,     B110,     B75,      B50,      B0};

static const u32 baud_table[TABLE_LEN] = {4000000, 3500000, 3000000, 2500000, 2000000, 1500000, 1152000, 1000000,
                                          921600,  576000,  500000,  460800,  230400,  115200,  57600,   38400,
                                          19200,   9600,    4800,    2400,    1800,    1200,    600,     300,
                                          200,     150,     134,     110,     75,      50,      0};

static void buad_help(void)
{
    int i = 0;
    int j = 0;

    printf("support buad: \n");

    for (i = 0; i < TABLE_LEN; i++)
    {
        j = (i + 1) % 8;
        if (j == 0)
            printf("\n");
        printf(" %8d ", baud_table[i]);
    }
    printf("\n");
}

static void print_usage(const char *prog)
{
    printf("Usage: %s [-DBCpg]\n", prog);
    puts(
        "  -D --device   device to use (default /dev/ttyS1)\n"
        "  -B --baud     baud rate (bps)\n"
        "  -C --flow     flow Control\n"
        "  -p --put_file put file \n"
        "  -g --get_file get file\n"
        "  -s --file_size transfer size\n"
        "  -c --config  set termios\n");
    exit(1);
}

static int get_baud_rate(void)
{
    int i = 0;

    for (i = 0; i < TABLE_LEN; i++)
    {
        if (speed == baud_table[i])
        {
            printf("baud_table[i]: %d\n", baud_table[i]);
            return baud_bits[i];
        }
    }

    buad_help();
    return -1;
}

static int set_termios(int fd, int timeout_ms, int baud)
{
    int            ret;
    struct termios options;

    ret = tcgetattr(fd, &options);
    if (-1 == ret)
    {
        return -1;
    }

    options.c_cflag &= ~CSIZE;
    options.c_cflag |= CS8;
    options.c_cflag |= CLOCAL | CREAD;
    options.c_cflag &= ~PARENB;
    options.c_cflag &= ~CSTOPB;

    options.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);

    options.c_iflag &= ~PARODD;
    options.c_iflag &= ~INPCK;

    if (!timeout_ms)
    {
        options.c_cc[VMIN]  = 1;
        options.c_cc[VTIME] = 0;
    }
    else
    {
        options.c_cc[VMIN]  = 0;
        options.c_cc[VTIME] = timeout_ms / 100;
    }

    ret = cfsetispeed(&options, baud);
    if (ret)
    {
        printf("cfsetispeed err: %d\n", ret);
        return -1;
    }
    ret = cfsetospeed(&options, baud);
    if (ret)
    {
        printf("cfsetispeed err:%d \n", ret);
        return -1;
    }

    options.c_iflag &= ~(IGNBRK | BRKINT | INLCR | ICRNL | PARMRK | ISTRIP | IXON);
    options.c_iflag |= IGNCR;

    // options.c_oflag &= ~OPOST; //Disable conversion of \n → \r\n

    options.c_cflag |= options_flag;
    tcflush(fd, TCIFLUSH);

    ret = tcsetattr(fd, TCSANOW, &options);
    if (-1 == ret)
    {
        return -1;
    }

    return 0;
}

static int uart_open(char *name, int flag)
{
    int fd;

    fd = open(name, flag);

    if (fd == -1)
    {
        printf("%s: open error\n", name);
        return -1;
    }

    return fd;
}

static int uart_close(int fd)
{
    return close(fd);
}

static size_t uart_write(int fd, void *buf, size_t count)
{
    size_t  left_count = count;
    ssize_t real_count = 0;

    do
    {
        real_count = write(fd, buf, left_count);

        if (0 == real_count)
        {
            printf("write timeout !!!\n");
            break;
        }

        if (0 > real_count)
        {
            printf("write fail !!!\n");
            break;
        }

        buf += real_count;
        left_count -= real_count;
    } while (left_count);

    count -= left_count;

    return count;
}

static size_t uart_read(int fd, void *buf, size_t count)
{
    size_t  left_count = count;
    ssize_t real_count = 0;

    do
    {
        real_count = read(fd, buf, left_count);

        if (0 == real_count)
        {
            break;
        }

        if (0 > real_count)
        {
            printf("read fail !!!\n");
            break;
        }

        buf += real_count;
        left_count -= real_count;
    } while (left_count);

    count -= left_count;

    return count;
}

static int uart_tx_empty(int fd)
{
    int status;

    if (ioctl(fd, TIOCSERGETLSR, &status) < 0)
    {
        printf("ioctl TIOCSERGETLSR failed");
        return -1;
    }

    return (status & TIOCSER_TEMT) ? 1 : 0;
}

static void parse_opts(int argc, char *argv[])
{
    int c;
    options_flag = 0;

    while (1)
    {
        static const struct option lopts[] = {
            {"device", 1, 0, 'D'},   {"baud", 1, 0, 'B'},     {"flow", 0, 0, 'C'},      {"config", 0, 0, 'c'},
            {"put_file", 1, 0, 'p'}, {"get_file", 1, 0, 'g'}, {"file_size", 1, 0, 's'}, {NULL, 0, 0, 0},
        };

        c = getopt_long(argc, argv, "D:B:Cp:g:s:c", lopts, NULL);

        if (c == -1)
            break;

        switch (c)
        {
            case 'D':
                device = optarg;
                break;
            case 'B':
                speed = atoi(optarg);
                break;
            case 'C':
                options_flag |= CRTSCTS;
                break;
            case 'p':
                put_file = optarg;
                break;
            case 'g':
                get_file = optarg;
                break;
            case 's':
                trans_size = atoi(optarg);
                break;
            case 'c':
                set_termios_flag = 1;
                break;
            default:
                print_usage(argv[0]);
        }
    }
}

int main(int argc, char **argv)
{
    int         fd           = 0;
    int         ret          = 0;
    u32         baud         = 0;
    long        filesize     = 0;
    FILE *      stream       = NULL;
    u8 *        write_buffer = NULL;
    u8 *        read_buffer  = NULL;
    int         size         = 1024;
    struct stat put_statbuf;
    char *      ack_buf = "uart";

    parse_opts(argc, argv);

    ret = get_baud_rate();
    if (-1 == ret)
    {
        return -1;
    }
    else
    {
        baud = ret;
    }

    fd = uart_open(device, O_RDWR | O_NOCTTY | O_SYNC);
    if (-1 == fd)
    {
        return -1;
    }

    if (set_termios_flag)
    {
        ret = set_termios(fd, 0, baud);
        if (-1 == ret)
        {
            return -1;
        }
    }

    if (put_file)
    {
        stat(put_file, &put_statbuf);

        filesize = put_statbuf.st_size;
        if (trans_size && (filesize > trans_size))
        {
            size = trans_size;
        }
        else
        {
            size = filesize;
        }

        printf("put file size : %ld\n", size);

        write_buffer = malloc(size);
        if (!write_buffer)
        {
            printf("malloc write_buffer fail !!!\n");
            goto out;
        }

        stream = fopen(put_file, "r");
        if (!stream)
        {
            printf("fopen %s fail !!!\n", put_file);
            goto out;
        }

        fread(write_buffer, 1, size, stream);

        ret = uart_write(fd, write_buffer, size);
        if (size != ret)
        {
            printf("write %s fail !!!\n", put_file);
            goto out;
        }

        /* if use urdma, Make sure to send the completed */
        while (1)
        {
            ret = uart_tx_empty(fd);
            if (ret == 1)
            {
                break;
            }

            usleep(1000);
        }

        printf("--->uart write success\n");
    }
    else if (get_file)
    {
        if (trans_size)
        {
            size = trans_size;
        }

        read_buffer = malloc(size);
        if (!read_buffer)
        {
            printf("malloc read_buffer fail !!!\n");
            goto out;
        }

        stream = fopen(get_file, "w");
        if (!stream)
        {
            printf("fopen %s fail !!!\n", get_file);
            goto out;
        }

        printf("Wait for UartBurnTool transfer binary to SOC\n");
        filesize = uart_read(fd, read_buffer, size);
        while (0 != filesize)
        {
            fwrite(read_buffer, 1, filesize, stream);
            if (filesize == size)
            {
                printf("--->uart read success\n");
                break;
            }
        }

        printf("\r\n [fwrite done] \r\n");
    }

out:

    if (write_buffer)
    {
        free(write_buffer);
    }

    if (read_buffer)
    {
        free(read_buffer);
    }

    if (stream)
    {
        fclose(stream);
    }

    if (fd)
    {
        uart_close(fd);
    }

    return 0;
}
