/*
  Copyright (C) 2025 Piotr Gozdur <piotr_go>.

  This program is free software; you can redistribute it and/or
  modify it under the terms of the GNU General Public License
  as published by the Free Software Foundation; either version 2
  of the License.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <getopt.h>
#include <fcntl.h>

#include "ak_thread.h"
#include "ak_common.h"
#include "ak_vi.h"
#include "ak_venc.h"
#include "ak_rtsp.h"
#include "ak_vpss.h"


enum day_ctrl_level {
	DAY_LEVEL_RESERVED = 0x00,
	DAY_LEVEL_HH,		//high-high
	DAY_LEVEL_HL,		//high-low
	DAY_LEVEL_LH,		//low-high
	DAY_LEVEL_LL,		//low-low
	DAY_LEVEL_MAX
};

enum day_night_switch_mode {
	SET_NIGHT_MODE,
	SET_DAY_MODE,
	SET_AUTO_MODE,
	SET_CLOSE_MODE
};

enum ak_photosensitive_mode {
	HARDWARE_PHOTOSENSITIVE,	// hardware photosensitive
	AUTO_PHOTOSENSITIVE			// auto ir switch
};

struct ak_misc {
	int ircut_run_flag;			//photosensitive and ircut switch run flag
//	int ps_switch_enable;		//store photosensitive switch status
//	int day_level_ctrl;			//day level default led-ircut config
//	int ipc_run_flag;			//ipc run flag
	int pre_status;				//current state,0 night, 1 day
	void *vi_handle;			//global vi handle
	ak_pthread_t ircut_tid;
	int cur_set_mode;
	int thread_run;
	enum ak_photosensitive_mode ps_mode;
	thread_func ps_fun_thread;	//photosensitive thread function
};

static struct ak_misc misc_ctrl = {0};

static int switch_day_or_night(enum mode_state mode)
{
	if (misc_ctrl.vi_handle == 0) return AK_FAILED;

	int fd_ir_cut_a = open("/sys/user-gpio/gpio-ircut_a", O_WRONLY);
	int fd_ir_cut_b = open("/sys/user-gpio/gpio-ircut_b", O_WRONLY);
	int fd_ir_led = open("/sys/user-gpio/ir-led", O_WRONLY);

	int ret = AK_FAILED;
	if (mode == STATE_DAY) {
		ak_print_normal_ex("now set to day\n");

		write(fd_ir_cut_a, "0", 1);
		write(fd_ir_cut_b, "1", 1);
		usleep(100 * 1000);   // 100 ms
		write(fd_ir_cut_b, "0", 1);

		write(fd_ir_led, "0", 1);

		ret = ak_vi_switch_mode(misc_ctrl.vi_handle, VI_MODE_DAY);
	} else {
		ak_print_normal_ex("now set to night\n");

		ret = ak_vi_switch_mode(misc_ctrl.vi_handle, VI_MODE_NIGHT);

		write(fd_ir_led, "1", 1);

		write(fd_ir_cut_b, "0", 1);
		write(fd_ir_cut_a, "1", 1);
		usleep(100 * 1000);   // 100 ms
		write(fd_ir_cut_a, "0", 1);
	}

	close(fd_ir_cut_a);
	close(fd_ir_cut_b);
	close(fd_ir_led);

	return ret;
}

static void *ir_auto_switch_th(void *arg)
{
	long int tid = ak_thread_get_tid();
	int cur_status = -1;
	switch_day_or_night(STATE_DAY);

	ak_print_normal_ex("Thread start, id: %ld\n", tid);
	ak_thread_set_name("PS_switch");

	ak_print_normal_ex("(switch day_night) cur_set_mode=%d\n", misc_ctrl.cur_set_mode);

	misc_ctrl.thread_run = AK_TRUE;

	/* get ir state and switch day-night */
	while (misc_ctrl.thread_run) {
		if (misc_ctrl.cur_set_mode != SET_AUTO_MODE)
			break;
		
		/* check day night mode */
		cur_status = ak_vpss_isp_get_auto_day_night_level(misc_ctrl.pre_status);
		if (AK_FAILED == cur_status) {
			ak_print_error_ex("ak_vpss_isp_get_input_level failed: %d\n", cur_status);
			continue;
		}
		
		if (misc_ctrl.pre_status != cur_status) {
			misc_ctrl.pre_status = cur_status;

			if (STATE_DAY == cur_status )
				switch_day_or_night(STATE_DAY);
			else
				switch_day_or_night(STATE_NIGHT);
		}
		ak_sleep_ms(1000);

	}

	ak_print_normal_ex("Thread exit, id: %ld\n", tid);
	ak_thread_exit();
	
	return NULL;
}

int ak_misc_start_photosensitive_switch_ex(enum ak_photosensitive_mode ps_mode, 
							 enum day_night_switch_mode day_night_mode)
{
	if (misc_ctrl.ircut_run_flag) {
		ak_print_error_ex("misc already start\n");
		return AK_SUCCESS;
	}
	misc_ctrl.vi_handle = ak_vi_get_handle(VIDEO_DEV0);
	misc_ctrl.ircut_run_flag = AK_TRUE;

	misc_ctrl.cur_set_mode = day_night_mode;
	misc_ctrl.ps_mode = ps_mode;
	misc_ctrl.pre_status = STATE_DAY;

	int ret = AK_SUCCESS;


	misc_ctrl.ps_fun_thread = ir_auto_switch_th;

	ret = ak_thread_create(&misc_ctrl.ircut_tid, misc_ctrl.ps_fun_thread, NULL, 100 *1024, -1);

	return ret;
}

int sys_time_string(void){
	return 0;
}

int log_write_to_buff(void){
	return 0;
}

static void init_other_platform(void)
{
	/* use auto day night switch */                                                                                            
	struct ak_auto_day_night_threshold threshold;                                                                              
	threshold.day_to_night_lum = 3584;                                                             
	threshold.night_to_day_lum = 1536;                                                             
	threshold.lock_time = 900000;                                                                           
		                                                                                           
	threshold.night_cnt[0] = 15000;
	threshold.night_cnt[1] = 15000;
	threshold.night_cnt[2] = 15000;
	threshold.night_cnt[3] = 15000;
	threshold.night_cnt[4] = 15000;
	threshold.day_cnt[0] = 300000;
	threshold.day_cnt[1] = 300000;
	threshold.day_cnt[2] = 300000;
	threshold.day_cnt[3] = 300000;
	threshold.day_cnt[4] = 300000;
	threshold.day_cnt[5] = 300000;
	threshold.day_cnt[6] = 300000;
	threshold.day_cnt[7] = 300000;
	threshold.day_cnt[8] = 300000;
	threshold.day_cnt[9] = 300000;

	ak_vpss_isp_set_auto_day_night_param(&threshold);

	ak_misc_start_photosensitive_switch_ex(AUTO_PHOTOSENSITIVE, SET_AUTO_MODE);
}

//============================================

#include "ak_osd.h"
#include "ak_osd_ex.h"

static int init_flag = 0;

int dana_osd_init(void *vi)
{
	struct osd_ex_info osd_info;
	/* init dana osd if needed */
	
	if (init_flag) {		
		return 0;
	}

	/* get camera information */
    //struct camera_disp_config *camera = ak_config_get_camera_info();

	memset(&osd_info, 0, sizeof(struct osd_ex_info));
	osd_info.position[OSD_NAME_RECT] = 0;
	osd_info.position[OSD_TIME_RECT] = 2;
	osd_info.position[OSD_STAT_RECT] = 0;	
	strcpy(osd_info.name, "GNCC_GC2");	
	osd_info.date_format = 1;
	osd_info.hour_format = 1;
	osd_info.week_format = 0;

	/* adapt camera setting */
	osd_info.x_width[0] = 1920;
	osd_info.y_height[0] = 1080;
	osd_info.x_width[1] = 640;
	osd_info.y_height[1] = 360;
	osd_info.osd_disp_size[0] = 48;
	osd_info.osd_disp_size[1] = 16;	
	
	ak_print_info_ex("osd size.main:%d sub:%d!\n", osd_info.osd_disp_size[0],
			osd_info.osd_disp_size[1]);

	ak_osd_ex_init(vi, &osd_info);

	ak_osd_ex_turn_on(0);
	ak_osd_ex_turn_on(1);
	init_flag = 1;
	
	return 0;
}

void dana_osd_exit(void)
{
	if (init_flag) {
		ak_osd_ex_exit();
		init_flag = 0;		
	}
}

//============================================

#define FIRST_PATH                  "/usr/local/isp_f37_mipi1lane.conf"
#define DEFAULT_MAIN_WIDTH          1920
#define DEFAULT_MAIN_HEIGHT         1080
#define DEFAULT_SUB_WIDTH           640
#define DEFAULT_SUB_HEIGHT          360
#define DEFAULT_MAIN_FPS            25
#define DEFAULT_SUB_FPS             25
#define DEFAULT_MINQP               28
#define DEFAULT_MAXQP               42
#define DEFAULT_GOP                 2
#define DEFAULT_MAIN_MODE           BR_MODE_VBR		//BR_MODE_CBR, BR_MODE_VBR
#define DEFAULT_SUB_MODE            BR_MODE_VBR
#define DEFAULT_MAIN_TYPE           HEVC_ENC_TYPE	//H264_ENC_TYPE, HEVC_ENC_TYPE
#define DEFAULT_SUB_TYPE            HEVC_ENC_TYPE
#define DEFAULT_MAIN_KBPS           4000
#define DEFAULT_SUB_KBPS            1000
#define DEFAULT_MAIN_SUFFIX         "ch0"
#define DEFAULT_SUB_SUFFIX          "ch1"

static int run_flag = AK_FALSE;

static void *ak_rtsp_vi_init(void)
{
	/* match sensor */
	if (ak_vi_match_sensor(FIRST_PATH) < 0) {
		ak_print_error_ex("match sensor failed\n");
		return NULL;
	}

	/* open device */
	void *handle = ak_vi_open(VIDEO_DEV0);
	if (handle == NULL) {
		ak_print_error_ex("vi open failed\n");
		return NULL;
	}

	/* get camera resolution */
	struct video_resolution resolution = {0};
	if (ak_vi_get_sensor_resolution(handle, &resolution)) {
		ak_print_error_ex("get sensor resolution failed\n");
		ak_vi_close(handle);
		return NULL;
	} else
		ak_print_normal("sensor resolution height:%d, width:%d.\n",
				resolution.height, resolution.width);

	/* set crop information */
	struct video_channel_attr attr;
	memset(&attr, 0, sizeof(struct video_channel_attr));

	//set default crop
	attr.crop.left = 0;
	attr.crop.top = 0;
	attr.crop.width = resolution.width;
	attr.crop.height = resolution.height;

	//set channel default pixel
	attr.res[VIDEO_CHN_MAIN].width = DEFAULT_MAIN_WIDTH;
	attr.res[VIDEO_CHN_MAIN].height = DEFAULT_MAIN_HEIGHT;
	attr.res[VIDEO_CHN_MAIN].max_width = 1920;
	attr.res[VIDEO_CHN_MAIN].max_height = 1080;

	attr.res[VIDEO_CHN_SUB].width = DEFAULT_SUB_WIDTH;
	attr.res[VIDEO_CHN_SUB].height= DEFAULT_SUB_HEIGHT;
	attr.res[VIDEO_CHN_SUB].max_width = 640;
	attr.res[VIDEO_CHN_SUB].max_height = 360;

	if (ak_vi_set_channel_attr(handle, &attr)) {
		ak_print_error_ex("set channel attribute failed\n");
		ak_vi_close(handle);
		return NULL;
	}
	ak_print_notice_ex("start capture ...\n");
	if(ak_vi_capture_on(handle)) {
		ak_print_error_ex("start capture failed\n");
		ak_vi_close(handle);
		return NULL;
	}

	return handle;
}

static void process_signal(unsigned int sig, siginfo_t *si, void *ptr)
{
	system("rm -f /tmp/core_*");
	ak_backtrace(sig, si, ptr);
	run_flag = AK_FALSE;
}

static int register_signal(void)
{
	struct sigaction s;

	s.sa_flags = SA_SIGINFO;
	s.sa_sigaction = (void *)process_signal;

	/* register signals that we should handle */
	sigaction(SIGSEGV, &s, NULL);
	sigaction(SIGINT, &s, NULL);
	sigaction(SIGTERM, &s, NULL);
	sigaction(SIGUSR1, &s, NULL);
	sigaction(SIGUSR2, &s, NULL);
	sigaction(SIGALRM, &s, NULL);
	sigaction(SIGHUP, &s, NULL);
	sigaction(SIGPIPE, &s, NULL);

	signal(SIGCHLD, SIG_IGN);

	return 0;
}

int main(int argc, char **argv)
{
	int ret;
	void *vi_handle;

	register_signal();

	signal(SIGPIPE, SIG_IGN);

	/* init camera*/
	vi_handle = ak_rtsp_vi_init();
	if(vi_handle == NULL) {
		ak_print_error("vi init fail\n");
		return -1;
	}
	ak_print_notice("vi init ok\n");

	ak_vi_set_flip_mirror(vi_handle, 1, 1);
	init_other_platform();
	dana_osd_init(vi_handle);

	struct rtsp_param param = {{{0}}};

	/* main channel config */
	param.rtsp_chn[0].current_channel = 0;
	param.rtsp_chn[0].width 	= DEFAULT_MAIN_WIDTH;
	param.rtsp_chn[0].height 	= DEFAULT_MAIN_HEIGHT;
	param.rtsp_chn[0].fps 	 	= DEFAULT_MAIN_FPS;
	param.rtsp_chn[0].max_kbps 	= DEFAULT_MAIN_KBPS;
	param.rtsp_chn[0].min_qp	= DEFAULT_MINQP;
	param.rtsp_chn[0].max_qp 	= DEFAULT_MAXQP;
	param.rtsp_chn[0].gop_len	= DEFAULT_GOP;
	param.rtsp_chn[0].video_enc_type = DEFAULT_MAIN_TYPE;
	param.rtsp_chn[0].video_br_mode  = DEFAULT_MAIN_MODE;
	param.rtsp_chn[0].vi_handle = vi_handle;
	strcpy(param.rtsp_chn[0].suffix_name, DEFAULT_MAIN_SUFFIX);

	/* main channel config */
	param.rtsp_chn[1].current_channel = 1;
	param.rtsp_chn[1].width 	= DEFAULT_SUB_WIDTH;
	param.rtsp_chn[1].height 	= DEFAULT_SUB_HEIGHT;
	param.rtsp_chn[1].fps 	 	= DEFAULT_SUB_FPS;
	param.rtsp_chn[1].max_kbps 	= DEFAULT_SUB_KBPS;
	param.rtsp_chn[1].min_qp	= DEFAULT_MINQP;
	param.rtsp_chn[1].max_qp 	= DEFAULT_MAXQP;
	param.rtsp_chn[1].gop_len	= DEFAULT_GOP;
	param.rtsp_chn[1].video_enc_type = DEFAULT_SUB_TYPE;
	param.rtsp_chn[1].video_br_mode  = DEFAULT_SUB_MODE;
	param.rtsp_chn[1].vi_handle = vi_handle;
	strcpy(param.rtsp_chn[1].suffix_name, DEFAULT_SUB_SUFFIX);

	/* init rtsp */
	ret = ak_rtsp_init(&param);
	ak_print_notice("init rtsp, ret: %d\n", ret);
	if (ret) {
		ak_print_error_ex("\n\t---- init rtsp failed ---- !\n");
		return -1;
	}
	/* start rtsp service */
	ak_rtsp_start(VIDEO_CHN_MAIN);
	ak_rtsp_start(VIDEO_CHN_SUB);

	run_flag = AK_TRUE;
	while (run_flag) {
		ak_sleep_ms(1000);
	}

	ak_rtsp_stop(VIDEO_CHN_MAIN);
	ak_rtsp_stop(VIDEO_CHN_SUB);

	ak_rtsp_exit();

	return 0;
}
