/* Sous-ensemble de l'API libimp (SDK Ingenic T31) utilisé par kmimp. Les structures dont on ne lit pas
 * les champs sont des tampons opaques, remplis comme ppsapp les remplit (relevé par km03/src/kmtap). */
#ifndef IMP_H
#define IMP_H
#include <stdint.h>

typedef struct { int dev, grp, out; } IMPCell;
enum { DEV_FS = 0, DEV_ENC = 1, DEV_OSD = 4 };

typedef struct {
	uint32_t offset;
	uint32_t length;
	int64_t timestamp;
	int frameEnd;
	int nalType;
	int sliceType;
} IMPEncoderPack;

typedef struct {
	uint32_t phyAddr;
	uint32_t virAddr;
	uint32_t streamSize;
	IMPEncoderPack *pack;
	uint32_t packCount;
	int isVI;
	uint32_t seq;
	uint32_t info[8];
} IMPEncoderStream;

int IMP_System_GetVersion(char *version);
int IMP_ISP_Open(void);
int IMP_ISP_AddSensor(void *info);
int IMP_ISP_EnableSensor(void);
int IMP_ISP_DisableSensor(void);
int IMP_ISP_DelSensor(void *info);
int IMP_ISP_Close(void);
int IMP_ISP_EnableTuning(void);
int IMP_ISP_Tuning_SetISPRunningMode(int mode);   /* 0 jour, 1 nuit */
int IMP_System_Init(void);
int IMP_System_RebaseTimeStamp(int64_t base);
int IMP_System_Bind(IMPCell *src, IMPCell *dst);
int IMP_System_UnBind(IMPCell *src, IMPCell *dst);
int IMP_FrameSource_CreateChn(int chn, void *attr);
int IMP_FrameSource_SetChnAttr(int chn, void *attr);
int IMP_FrameSource_EnableChn(int chn);
int IMP_FrameSource_SetFrameDepth(int chn, int depth);
int IMP_Encoder_CreateGroup(int grp);
int IMP_Encoder_CreateChn(int chn, void *attr);
int IMP_Encoder_RegisterChn(int grp, int chn);
int IMP_Encoder_StartRecvPic(int chn);
int IMP_Encoder_PollingStream(int chn, uint32_t ms);
int IMP_Encoder_GetStream(int chn, IMPEncoderStream *s, int block);
int IMP_Encoder_ReleaseStream(int chn, IMPEncoderStream *s);
int IMP_Encoder_RequestIDR(int chn);
int IMP_Encoder_StopRecvPic(int chn);
int IMP_Encoder_SetDefaultParam(void *attr, int profil, int rc, uint16_t l, uint16_t h, uint32_t ips_num,
				uint32_t ips_den, uint32_t gop, int meme_scene, int qp, uint32_t kbps);

/* OSD : structures relevées dans libppsmedia (OSD_RectInit, OSD_RectUpdate) */
typedef struct { int x, y; } IMPPoint;
typedef struct {
	int type;                 /* 5 = image (OSD_REG_PIC) */
	IMPPoint p0, p1;          /* coins, inclus */
	int fmt;                  /* 0x19 = 16 bits ARGB1555 (bit 15 = opaque), comme ppsapp */
	void *data;
	uint32_t data2;
} IMPOSDRgnAttr;
typedef struct {
	int show;
	IMPPoint off;
	float scalex, scaley;
	int gAlphaEn, fgAlpha, bgAlpha;
	int layer;
} IMPOSDGrpRgnAttr;
int IMP_OSD_SetPoolSize(int taille);
int IMP_OSD_CreateGroup(int grp);
int IMP_OSD_CreateRgn(IMPOSDRgnAttr *attr);
int IMP_OSD_RegisterRgn(int h, int grp, IMPOSDGrpRgnAttr *attr);
int IMP_OSD_SetRgnAttr(int h, IMPOSDRgnAttr *attr);
int IMP_OSD_GetGrpRgnAttr(int h, int grp, IMPOSDGrpRgnAttr *attr);
int IMP_OSD_SetGrpRgnAttr(int h, int grp, IMPOSDGrpRgnAttr *attr);
int IMP_OSD_Start(int grp);
int IMP_OSD_ShowRgn(int h, int grp, int show);
int IMP_OSD_UpdateRgnAttrData(int h, void *data);

/* sortie audio (relevé dans libppsmedia : pps_media_ao_*, FUN_00043704 et FUN_000426c0) */
typedef struct {
	int samplerate;           /* 8000 */
	int bitwidth;             /* 16 */
	int soundmode;            /* 1 = mono */
	int frmNum;               /* trames en file */
	int numPerFrm;            /* échantillons par trame */
	int chnCnt;
} IMPAudioIOAttr;
typedef struct {
	int bitwidth;
	int soundmode;
	void *virAddr;
	uint32_t phyAddr;
	int64_t timeStamp;
	int seq;
	int len;                  /* octets */
} IMPAudioFrame;
int IMP_AO_SetPubAttr(int dev, IMPAudioIOAttr *attr);
int IMP_AO_Enable(int dev);
int IMP_AO_EnableChn(int dev, int chn);
int IMP_AO_SetVol(int dev, int chn, int vol);
int IMP_AO_SendFrame(int dev, int chn, IMPAudioFrame *frm, int bloquant);
int IMP_AO_FlushChnBuf(int dev, int chn);
int IMP_AO_ClearChnBuf(int dev, int chn);
int IMP_AO_DisableChn(int dev, int chn);
int IMP_AO_Disable(int dev);
#endif
