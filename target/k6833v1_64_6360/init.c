/*
 * Copyright (c) 2009, Google Inc.
 * All rights reserved.
 * Copyright (c) 2009-2012, Code Aurora Forum. All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *  * Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *  * Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in
 *    the documentation and/or other materials provided with the
 *    distribution.
 *  * Neither the name of Google, Inc. nor the names of its contributors
 *    may be used to endorse or promote products derived from this
 *    software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
 * FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
 * COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
 * BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS
 * OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED
 * AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT
 * OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

#include <debug.h>
#include <reg.h>
#include <target.h>
#include <platform/mt_reg_base.h>
#include <platform/boot_mode.h>
#include <target/cust_key.h>
#include <platform/mt_gpt.h>        // for get_timer()
#include <platform/mt_rtc.h>        // for Check_RTC_PDN1_bit13(), Set_Clr_RTC_PDN1_bit13()
#include <stdio.h>
#include <string.h>
#include <platform/mtk_key.h>       // for mtk_detect_key()
#ifdef MTK_MMC_COMBO_DRV
#include <mmc_core.h>
#else
#include <platform/mmc_core.h>
#endif

extern bool cmdline_append(const char *append_string);
extern unsigned int mt6833_get_board_id_val(void);
extern const char *mt6833_get_board_id_str(void);
extern unsigned int mt6833_get_hw_id_val(void);
extern const char *mt6833_get_hw_id_str(void);
extern const char *mt6833_get_detected_lcm_name(void);
extern unsigned int mt_disp_get_lcd_time(void);
extern unsigned int DISP_GetVRamSize(void);
extern u32 get_devinfo_with_index(u32 index);
extern u64 physical_memory_size(void);
extern BOOT_ARGUMENT *g_boot_arg;
extern uint32_t mt_param_get_base_offset(void);
extern uint32_t mt_param_get_item_offset(uint32_t id);
extern uint32_t mt_param_get_debug_level(void);
extern uint32_t mt_param_get_odin_download(void);
extern uint32_t mt_param_get_fmm_lock(void);
extern const char *mt_param_get_sales_code(void);
extern const char *mt_param_get_carrierid(void);

void target_append_cmdline(void)
{
  char buf[160];
  const char *lcm_name = mt6833_get_detected_lcm_name();
  unsigned int fps = mt_disp_get_lcd_time();
  unsigned int vram = DISP_GetVRamSize();
  unsigned int mr5 = 0, mr6 = 0, mr7 = 0;
  unsigned int dram_gb = 4;
  unsigned int mr_cnt = 0;
  unsigned int i;
  uint32_t dbg_lvl = mt_param_get_debug_level();
  uint32_t base_off = mt_param_get_base_offset();
  const char *sales = mt_param_get_sales_code();
  const char *carrier = mt_param_get_carrierid();

  if (fps == 0)
    fps = 9000;

  snprintf(buf, sizeof(buf), "lcm=1-%s", lcm_name);
  cmdline_append(buf);

  snprintf(buf, sizeof(buf), "fps=%u", fps);
  cmdline_append(buf);

  if (vram > 0) {
    snprintf(buf, sizeof(buf), "vram=%u", vram);
    cmdline_append(buf);
  }

  if (g_boot_arg) {
    u64 mem_sz = physical_memory_size();
    if (mem_sz >= (1ULL << 30))
      dram_gb = (unsigned int)((mem_sz + (1ULL << 29)) >> 30);
    mr_cnt = g_boot_arg->emi_info.mr_cnt;
    if (mr_cnt > DRAMC_MR_CNT)
      mr_cnt = DRAMC_MR_CNT;
    for (i = 0; i < mr_cnt; i++) {
      unsigned short idx = g_boot_arg->emi_info.mr_info[i].mr_index;
      unsigned short val = g_boot_arg->emi_info.mr_info[i].mr_value & 0xffU;
      if (idx == 5)
        mr5 = val;
      else if (idx == 6)
        mr6 = val;
      else if (idx == 7)
        mr7 = val;
    }
    if (!mr5 && !mr6 && !mr7 && mr_cnt >= 3) {
      mr5 = g_boot_arg->emi_info.mr_info[0].mr_value & 0xffU;
      mr6 = g_boot_arg->emi_info.mr_info[1].mr_value & 0xffU;
      mr7 = g_boot_arg->emi_info.mr_info[2].mr_value & 0xffU;
    }
  }

  snprintf(buf, sizeof(buf), "androidboot.dram_info=%02X,%02X,%02X,%uG",
           mr5, mr6, mr7, dram_gb);
  cmdline_append(buf);

  cmdline_append("softdog.soft_margin=100 softdog.soft_panic=1");

  if (dbg_lvl == 0x4948U) {
    cmdline_append("sec_debug=0x10001");
  } else if (dbg_lvl == 0x494dU || dbg_lvl == 0x5541U) {
    cmdline_append("sec_debug=1");
  } else {
    cmdline_append("sec_debug=0");
    cmdline_append("sec_watchdog.sec_pet=5");
  }

  snprintf(buf, sizeof(buf), "androidboot.debug_level=0x%x", dbg_lvl);
  cmdline_append(buf);

  snprintf(buf, sizeof(buf), "androidboot.odin_download=%u",
           mt_param_get_odin_download());
  cmdline_append(buf);

  cmdline_append("androidboot.bootloader=A226BXXSBDZC3");
  cmdline_append("sec_debug.reset_reason=0");

  snprintf(buf, sizeof(buf), "androidboot.sn.param.offset=%u", base_off + 0xa0U);
  cmdline_append(buf);
  snprintf(buf, sizeof(buf), "androidboot.im.param.offset=%u", base_off);
  cmdline_append(buf);
  snprintf(buf, sizeof(buf), "androidboot.me.param.offset=%u", base_off + 0x50U);
  cmdline_append(buf);
  snprintf(buf, sizeof(buf), "androidboot.pr.param.offset=%u", base_off + 0xf0U);
  cmdline_append(buf);
  snprintf(buf, sizeof(buf), "androidboot.sku.param.offset=%u", base_off + 0x140U);
  cmdline_append(buf);
  snprintf(buf, sizeof(buf), "androidboot.prototype_offset=%u", mt_param_get_item_offset(66));
  cmdline_append(buf);
  snprintf(buf, sizeof(buf), "androidboot.sales.param.offset=%u", mt_param_get_item_offset(7));
  cmdline_append(buf);
  if (sales && sales[0] != '\0') {
    snprintf(buf, sizeof(buf), "androidboot.sales_code=%s", sales);
    cmdline_append(buf);
  }
  snprintf(buf, sizeof(buf), "androidboot.carrierid.param.offset=%u", mt_param_get_item_offset(16));
  cmdline_append(buf);
  if (carrier && carrier[0] != '\0') {
    snprintf(buf, sizeof(buf), "androidboot.carrierid=%s", carrier);
    cmdline_append(buf);
  }

  cmdline_append("androidboot.hmac_mismatch=0");
  snprintf(buf, sizeof(buf), "androidboot.fmm_lock=%u", mt_param_get_fmm_lock());
  cmdline_append(buf);
  snprintf(buf, sizeof(buf), "sec_debug.fmm_lock_offset=%u", mt_param_get_item_offset(29));
  cmdline_append(buf);

  snprintf(buf, sizeof(buf), "androidboot.ap_serial=0x%08x", get_devinfo_with_index(12));
  cmdline_append(buf);

  snprintf(buf, sizeof(buf), "androidboot.board_id=%s boardid_gpio_mixed_val=%#x",
           mt6833_get_board_id_str(), mt6833_get_board_id_val());
  cmdline_append(buf);

  snprintf(buf, sizeof(buf), "androidboot.hw_id=%s hwid_gpio_mixed_val=%#x",
           mt6833_get_hw_id_str(), mt6833_get_hw_id_val());
  cmdline_append(buf);

  snprintf(buf, sizeof(buf), "androidboot.revision=%u", mt6833_get_hw_id_val());
  cmdline_append(buf);

  cmdline_append("androidboot.hardware.sku=a22x");
  snprintf(buf, sizeof(buf), "androidboot.secreg_val=%u", get_devinfo_with_index(27));
  cmdline_append(buf);
  cmdline_append("androidboot.em.model=SM-A226B");
  cmdline_append("androidboot.em.status=0x0");
  cmdline_append("androidboot.rp=ARP");
  cmdline_append("androidboot.svb.ver=SVB1.0");
  cmdline_append("androidboot.kg=0x0");
  cmdline_append("androidboot.kg.bit=0");
  cmdline_append("androidboot.kg.ap=0");
  {
    struct mmc_card *card = mmc_get_card(0);

    if (card) {
      char un_val[24];

      snprintf(un_val, sizeof(un_val), "W%02X%02X%02X%X%X%X%08X%02X",
               card->cid.manfid,
               (unsigned char)card->cid.prod_name[0],
               (unsigned char)card->cid.prod_name[1],
               ((unsigned char)card->cid.prod_name[2]) >> 4,
               (card->cid.prv >> 4) & 0xfU,
               card->cid.prv & 0xfU,
               card->cid.serial,
               (card->raw_cid[3] >> 8) & 0xffU);
      snprintf(buf, sizeof(buf), "androidboot.un=%s", un_val);
      {
        u32 ds_reg = *(volatile u32 *)0x11230188U;

        dprintf(CRITICAL, "[un] card=0x%x buf=%s len=%u ds=0x%x dly1=%u dly3=%u ext420=%u ext421=%u ext422=%u\n",
                (unsigned int)(uintptr_t)card, buf, (unsigned int)strlen(buf), ds_reg,
                (ds_reg >> 2) & 0x1fU, (ds_reg >> 12) & 0x1fU,
                card->raw_ext_csd[420], card->raw_ext_csd[421],
                card->raw_ext_csd[422]);
        dprintf(CRITICAL, "[un] rawcid=%08x%08x%08x%08x manfid=0x%x oemid=0x%x prv=0x%x serial=0x%x pnm=%02x%02x%02x%02x%02x%02x%02x%02x\n",
                card->raw_cid[0], card->raw_cid[1], card->raw_cid[2], card->raw_cid[3],
                card->cid.manfid, card->cid.oemid, card->cid.prv, card->cid.serial,
                (unsigned char)card->cid.prod_name[0],
                (unsigned char)card->cid.prod_name[1],
                (unsigned char)card->cid.prod_name[2],
                (unsigned char)card->cid.prod_name[3],
                (unsigned char)card->cid.prod_name[4],
                (unsigned char)card->cid.prod_name[5],
                (unsigned char)card->cid.prod_name[6],
                (unsigned char)card->cid.prod_name[7]);
      }
      if (strlen(buf) == 15U + 20U)
        cmdline_append(buf);
      snprintf(buf, sizeof(buf), "androidboot.uniqueno=%s", un_val);
      if (strlen(buf) == 21U + 20U)
        cmdline_append(buf);
    }
  }
  cmdline_append("androidboot.warranty_bit=1");
  cmdline_append("ignore_loglevel");
}

extern void dmb(void);

static void target_detect(void);

void target_early_init(void)
{

}

void target_init(void)
{
}

unsigned board_machtype(void)
{
  return MACH_TYPE;
}

/* Do any target specific intialization needed before entering fastboot mode */
void target_fastboot_init(void)
{

}

extern BOOTMODE g_boot_mode;
BOOL fastboot_trigger(void)
{
  ulong begin = get_timer(0);
  dprintf(INFO,"\n Check FASTBOOT\n");

/*Check Fastboot RTC bit*/
#if 1
  if(Check_RTC_PDN1_bit13())
  {
    dprintf(INFO,"[FASTBOOT] reboot to boot loader\n");
    g_boot_mode = FASTBOOT;
    Set_Clr_RTC_PDN1_bit13(false);
   	 return TRUE;
  }
#endif

  dprintf(INFO,"Wait 50ms for special keys\n");
  
  while(get_timer(begin)<50)
  {    
    if(mtk_detect_key(MT_CAMERA_KEY))
    { 
   	  dprintf(INFO,"[FASTBOOT]Key Detect\n");
   	  g_boot_mode = FASTBOOT;
   	  return TRUE;
    }
  }
        
  return FALSE;	
}

