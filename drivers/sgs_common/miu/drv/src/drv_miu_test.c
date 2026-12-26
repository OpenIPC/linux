/*
 * Copyright (c) [2019~2025] Sgs Technology Ltd.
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
 *
 */

// #define MIU_PROTECT_TEST
// simple test only, dot not removes
#ifdef MIU_PROTECT_TEST

#include <hal_miu.h>
#include <ms_msys.h>
#include <drv_miu.h>

void miu_protect_dump_bank(u32 bank)
{
    int i;

    printk(KERN_CONT "BANK:0x%x\n00: ", bank);
    bank = GET_BASE_ADDR_BY_BANK(BASE_REG_RIU_PA, bank << 8);
    for (i = 0; i <= 0x7F; i++)
    {
        if (i && (i & 0x7) == 0)
        {
            printk(KERN_CONT "\n%02x: ", i);
        }
        printk(KERN_CONT "%#06x ", reg_miu_read(bank, i));
    }
}

void miu_protect_test(void)
{
    // u32   i;
    u32 *         virt_addr;
    MSYS_DMA_FILL stDmaCfg;
    // struct miu_device* mdev  = drv_miu_get_miu_device();
    u16 pp1[] = {MIU_CLIENTW_BWLA, MIU_CLIENTW_NULL};
    u16 pp2[] = {MIU_CLIENTW_CA55, MIU_CLIENTW_BDMA, MIU_CLIENTW_NULL};

    drv_miu_init();
    miu_protect_dump_bank(0x1659);
    drv_miu_mmu_reset();
    miu_protect_dump_bank(0x1659);
    CamOsMsDelay(20);
    drv_miu_mmu_set_page_size(2);
    drv_miu_mmu_set_region(16, 0);
    drv_miu_mmu_enable(1);

    drv_miu_mmu_unmap_entry(0);

    printk("protect test 1\r\n");
    drv_miu_protect_enable(32, pp2, 0, 0x1400000000, 0x1410000000);
    drv_miu_protect_set_panic(0);

    drv_miu_err("BDMA begin\n");
    stDmaCfg.phyaddr = (unsigned long long)0x400000000;
    stDmaCfg.length  = 0x10;
    stDmaCfg.pattern = 0xABCD1234;

    // msys_dma_fill(&stDmaCfg);
    // msleep(1);
    // drv_miu_err("BDMA done\n");

    virt_addr = (unsigned int *)CamOsMemMap(0x1400000000, 0x200, 0);
    if (!virt_addr)
    {
        printk("CamOsMemMap failed\r\n");
    }

    drv_miu_err("*(u32*)virt_addr: %#x\n", *virt_addr);
    *virt_addr = 0x1000;
    drv_miu_err("*(u32*)virt_addr + 1: %#x\n", *(virt_addr + 1));
    *(virt_addr + 1) = 0x2000;

    msys_dma_fill(&stDmaCfg);

    // for (; virt_addr < virt_addr + 0x100; virt_addr += 4)
    // {
    //     i = *(u32*)virt_addr;
    //     drv_miu_err("*(u32*)virt_addr: %#x\n", *(u32*)virt_addr);
    //     // *(u32*)virt_addr = 0x1000;
    // }
    miu_protect_dump_bank(0x1659);

    reg_miu_bist_init(BASE_REG_MIU_GRP_SC0, BASE_REG_MIU_EFFI_SC0);
    reg_miu_bist_set_base(BASE_REG_MIU_EFFI_SC0, 0x00000000);
    reg_miu_bist_set_length(BASE_REG_MIU_EFFI_SC0, 0x1000);
    reg_miu_bist_start(BASE_REG_MIU_EFFI_SC0);

    miu_protect_dump_bank(0x1668);
    msleep(10);

    miu_protect_dump_bank(0x1659);

    printk("protect test 2\r\n");
    drv_miu_protect_enable(33, pp1, 0, 0x1400001000, 0x1400002000);
    virt_addr = (unsigned int *)CamOsMemMap(0x1400001000, 0x200, 0);
    if (!virt_addr)
    {
        printk("CamOsMemMap failed\r\n");
    }
    *(u32 *)virt_addr = 0x1000;
}
#endif