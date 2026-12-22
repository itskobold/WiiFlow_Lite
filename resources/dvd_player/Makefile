#---------------------------------------------------------------------------------
# WiiFlow's DVD player: MPlayer CE (https://github.com/itskobold/mplayer-ce) cut
# down to playing the DVD-Video in the drive. See README.txt.
#
# Unlike the rest of WiiFlow it is built with a current devkitPPC and libogc, and
# devkitPro's ppc-freetype, ppc-libpng, ppc-brotli, ppc-bzip2 and ppc-zlib:
#
#   DEVKITPRO=/opt/devkitpro DEVKITPPC=/opt/devkitpro/devkitPPC make
#---------------------------------------------------------------------------------
.SUFFIXES:
ifeq ($(strip $(DEVKITPPC)),)
$(error "Please set DEVKITPPC in your environment")
endif

TARGET	:= dvd_player
BUILD	:= build
CC	:= $(DEVKITPPC)/bin/powerpc-eabi-gcc
ELF2DOL	:= $(DEVKITPRO)/tools/bin/elf2dol
PORTLIBS := $(DEVKITPRO)/portlibs/ppc

MACHDEP	:= -mrvl -mcpu=750 -meabi -mhard-float
OPT	:= -O3 -ffast-math -frename-registers -msdata=none \
	   -ffunction-sections -fdata-sections \
	   -fno-asynchronous-unwind-tables -fno-unwind-tables
CFLAGS	:= -std=gnu99 -fpermissive -fcommon -w -g $(MACHDEP) $(OPT) -DGEKKO \
	   -D_LARGEFILE_SOURCE -D_FILE_OFFSET_BITS=64 -D_LARGEFILE64_SOURCE \
	   -DFF_API_MAX_STREAMS=0 -I. -Iffmpeg -Ilibdvdread4 \
	   -I$(PORTLIBS)/include -I$(PORTLIBS)/include/freetype2 \
	   -I$(DEVKITPRO)/libogc/include
LDFLAGS	:= -mrvl -static -Wl,--gc-sections -Wl,-Map,$(BUILD)/$(TARGET).map \
	   -L$(DEVKITPRO)/libogc/lib/wii -L$(PORTLIBS)/lib
LIBS	:= -lfreetype -lpng -lbrotlidec -lbrotlicommon -lbz2 -lz \
	   -lmad -laesnd -lwiiuse -lbte -lfat -logc -lm

OBJS += \
	asxparser.o \
	av_opts.o \
	codec-cfg.o \
	command.o \
	cpudetect.o \
	edl.o \
	fmt-conversion.o \
	m_config.o \
	m_option.o \
	m_property.o \
	m_struct.o \
	mixer.o \
	mp_fifo.o \
	mp_msg.o \
	mp_strings.o \
	mpcommon.o \
	mplayer.o \
	parser-cfg.o \
	parser-mpcmd.o \
	path.o \
	playtree.o \
	playtreeparser.o \
	pnm_loader.o \
	subopt-helper.o
OBJS += \
	ffmpeg/libavcodec/aac_ac3_parser.o \
	ffmpeg/libavcodec/ac3.o \
	ffmpeg/libavcodec/ac3_parser.o \
	ffmpeg/libavcodec/ac3dec.o \
	ffmpeg/libavcodec/ac3dec_data.o \
	ffmpeg/libavcodec/ac3tab.o \
	ffmpeg/libavcodec/allcodecs.o \
	ffmpeg/libavcodec/avpacket.o \
	ffmpeg/libavcodec/bitstream.o \
	ffmpeg/libavcodec/dca.o \
	ffmpeg/libavcodec/dca_parser.o \
	ffmpeg/libavcodec/dcadsp.o \
	ffmpeg/libavcodec/dsputil.o \
	ffmpeg/libavcodec/dvdsubdec.o \
	ffmpeg/libavcodec/dwt.o \
	ffmpeg/libavcodec/error_resilience.o \
	ffmpeg/libavcodec/faanidct.o \
	ffmpeg/libavcodec/fft.o \
	ffmpeg/libavcodec/fmtconvert.o \
	ffmpeg/libavcodec/imgconvert.o \
	ffmpeg/libavcodec/jrevdct.o \
	ffmpeg/libavcodec/mdct.o \
	ffmpeg/libavcodec/mpeg12.o \
	ffmpeg/libavcodec/mpeg12data.o \
	ffmpeg/libavcodec/mpegaudio.o \
	ffmpeg/libavcodec/mpegaudio_parser.o \
	ffmpeg/libavcodec/mpegaudiodata.o \
	ffmpeg/libavcodec/mpegaudiodec.o \
	ffmpeg/libavcodec/mpegaudiodecheader.o \
	ffmpeg/libavcodec/mpegvideo.o \
	ffmpeg/libavcodec/mpegvideo_parser.o \
	ffmpeg/libavcodec/options.o \
	ffmpeg/libavcodec/parser.o \
	ffmpeg/libavcodec/pcm.o \
	ffmpeg/libavcodec/resample2.o \
	ffmpeg/libavcodec/simple_idct.o \
	ffmpeg/libavcodec/synth_filter.o \
	ffmpeg/libavcodec/utils.o
OBJS += \
	ffmpeg/libavcodec/ppc/dsputil_ppc.o
OBJS += \
	ffmpeg/libavutil/avstring.o \
	ffmpeg/libavutil/crc.o \
	ffmpeg/libavutil/eval.o \
	ffmpeg/libavutil/imgutils.o \
	ffmpeg/libavutil/inverse.o \
	ffmpeg/libavutil/lfg.o \
	ffmpeg/libavutil/log.o \
	ffmpeg/libavutil/mathematics.o \
	ffmpeg/libavutil/md5.o \
	ffmpeg/libavutil/mem.o \
	ffmpeg/libavutil/opt.o \
	ffmpeg/libavutil/pixdesc.o \
	ffmpeg/libavutil/rational.o \
	ffmpeg/libavutil/samplefmt.o
OBJS += \
	ffmpeg/libpostproc/postprocess.o
OBJS += \
	ffmpeg/libswscale/options.o \
	ffmpeg/libswscale/rgb2rgb.o \
	ffmpeg/libswscale/swscale.o \
	ffmpeg/libswscale/utils.o \
	ffmpeg/libswscale/yuv2rgb.o
OBJS += \
	input/input.o
OBJS += \
	libaf/af.o \
	libaf/af_channels.o \
	libaf/af_dummy.o \
	libaf/af_format.o \
	libaf/af_lavcresample.o \
	libaf/af_pan.o \
	libaf/af_resample.o \
	libaf/af_tools.o \
	libaf/af_volume.o \
	libaf/filter.o \
	libaf/format.o \
	libaf/reorder_ch.o \
	libaf/window.o
OBJS += \
	libao2/ao_aesnd.o \
	libao2/ao_null.o \
	libao2/audio_out.o
OBJS += \
	libdvdcss/css.o \
	libdvdcss/device.o \
	libdvdcss/error.o \
	libdvdcss/ioctl.o \
	libdvdcss/libdvdcss.o
OBJS += \
	libdvdnav/dvdnav.o \
	libdvdnav/highlight.o \
	libdvdnav/navigation.o \
	libdvdnav/read_cache.o \
	libdvdnav/remap.o \
	libdvdnav/searching.o \
	libdvdnav/settings.o
OBJS += \
	libdvdnav/vm/decoder.o \
	libdvdnav/vm/vm.o
OBJS += \
	libdvdread4/bitreader.o \
	libdvdread4/dvd_input.o \
	libdvdread4/dvd_reader.o \
	libdvdread4/dvd_udf.o \
	libdvdread4/ifo_read.o \
	libdvdread4/nav_read.o
OBJS += \
	libmenu/menu.o \
	libmenu/menu_cmdlist.o \
	libmenu/menu_list.o \
	libmenu/vf_menu.o
OBJS += \
	libmpcodecs/ad.o \
	libmpcodecs/ad_dvdpcm.o \
	libmpcodecs/ad_ffmpeg.o \
	libmpcodecs/ad_pcm.o \
	libmpcodecs/dec_audio.o \
	libmpcodecs/dec_teletext.o \
	libmpcodecs/dec_video.o \
	libmpcodecs/img_format.o \
	libmpcodecs/mp_image.o \
	libmpcodecs/vd.o \
	libmpcodecs/vd_ffmpeg.o \
	libmpcodecs/vd_null.o \
	libmpcodecs/vf.o \
	libmpcodecs/vf_expand.o \
	libmpcodecs/vf_format.o \
	libmpcodecs/vf_noformat.o \
	libmpcodecs/vf_scale.o \
	libmpcodecs/vf_vo.o
OBJS += \
	libmpdemux/demux_audio.o \
	libmpdemux/demux_avi.o \
	libmpdemux/demux_demuxers.o \
	libmpdemux/demux_lavf.o \
	libmpdemux/demux_mpg.o \
	libmpdemux/demux_rawaudio.o \
	libmpdemux/demux_rawvideo.o \
	libmpdemux/demux_ts.o \
	libmpdemux/demux_ty_osd.o \
	libmpdemux/demux_viv.o \
	libmpdemux/demuxer.o \
	libmpdemux/extension.o \
	libmpdemux/mf.o \
	libmpdemux/mp3_hdr.o \
	libmpdemux/mpeg_hdr.o \
	libmpdemux/parse_es.o \
	libmpdemux/video.o
OBJS += \
	libvo/aclib.o \
	libvo/aspect.o \
	libvo/geometry.o \
	libvo/video_out.o \
	libvo/vo_gx.o
OBJS += \
	osdep/ambience.o \
	osdep/ave-rvl.o \
	osdep/di.o \
	osdep/getch2-gekko.o \
	osdep/gx_supp.o \
	osdep/log_console.o \
	osdep/mem2.o \
	osdep/plat_gekko.o \
	osdep/resdata.o \
	osdep/resfs.o \
	osdep/timer-gekko.o
OBJS += \
	stream/cache2.o \
	stream/open.o \
	stream/stream.o \
	stream/stream_bd.o \
	stream/stream_dvd.o \
	stream/stream_dvd_common.o \
	stream/stream_dvdnav.o \
	stream/stream_http.o \
	stream/stream_null.o \
	stream/url.o
OBJS += \
	sub/av_sub.o \
	sub/eosd.o \
	sub/find_sub.o \
	sub/font_load.o \
	sub/font_load_ft.o \
	sub/osd.o \
	sub/spudec.o \
	sub/sub.o \
	sub/sub_cc.o \
	sub/subreader.o \
	sub/vobsub.o

OFILES	:= $(addprefix $(BUILD)/,$(OBJS))

.PHONY: all clean
all: $(TARGET).dol

$(TARGET).dol: $(BUILD)/$(TARGET).elf
	@$(ELF2DOL) $< $@
	@echo built ... $@

$(BUILD)/$(TARGET).elf: $(OFILES)
	@echo linking ... $(@F)
	@$(CC) -o $@ $(OFILES) $(LDFLAGS) $(LIBS)

$(BUILD)/ffmpeg/%: CFLAGS += -DHAVE_AV_CONFIG_H
$(BUILD)/libdvdcss/%: CFLAGS += -Ilibdvdcss -D_GNU_SOURCE -DVERSION=\"1.2.10\"
$(BUILD)/libdvdnav/%: CFLAGS += -Ilibdvdnav -D_GNU_SOURCE -DHAVE_CONFIG_H -DNDEBUG -DVERSION=\"MPlayer-custom\"
$(BUILD)/libdvdread4/%: CFLAGS += -D_GNU_SOURCE -Ilibdvdcss
$(BUILD)/stream/stream_dvdnav.o: CFLAGS += -Ilibdvdnav
$(BUILD)/osdep/resdata.o: $(wildcard res/*)

$(BUILD)/%.o: %.c Makefile
	@mkdir -p $(@D)
	@echo $<
	@$(CC) $(CFLAGS) -MD -MP -c -o $@ $<

$(BUILD)/%.o: %.S Makefile
	@mkdir -p $(@D)
	@echo $<
	@$(CC) $(CFLAGS) -MD -MP -c -o $@ $<

clean:
	@rm -rf $(BUILD) $(TARGET).dol

-include $(OFILES:.o=.d)
