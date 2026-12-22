#include "camera_mgr.h"
#include "bsp/esp32_p4_wifi6_touch_lcd_x.h"
#include "esp_video_init.h"
#include "esp_video_device.h"
#include "linux/videodev2.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <string.h>
#define TAG "camera_mgr"
#define NBUF 2
static bool s_available;
static volatile bool s_stop;
static TaskHandle_t s_task;
static SemaphoreHandle_t s_done;
static lv_obj_t *s_target;
static lv_image_dsc_t s_img;
static uint8_t *s_front,*s_back;
static SemaphoreHandle_t s_swap;
static volatile bool s_new;
esp_err_t camera_mgr_init(void){
 esp_video_init_csi_config_t csi={.sccb_config={.init_sccb=false,.i2c_handle=bsp_i2c_get_handle(),.freq=100000},.reset_pin=-1,.pwdn_pin=-1,.dont_init_ldo=true};
 esp_video_init_config_t cfg={.csi=&csi}; esp_err_t e=esp_video_init(&cfg); if(e!=ESP_OK){ESP_LOGW(TAG,"CSI init: %s",esp_err_to_name(e));return e;}
 int fd=open(ESP_VIDEO_MIPI_CSI_DEVICE_NAME,O_RDONLY); if(fd<0)return ESP_ERR_NOT_FOUND;
 struct v4l2_capability cap={0}; bool ok=ioctl(fd,VIDIOC_QUERYCAP,&cap)==0; close(fd); s_available=ok; return ok?ESP_OK:ESP_ERR_NOT_FOUND;
}
bool camera_mgr_available(void){return s_available;}
static void task(void *arg){
 (void)arg; int fd=open(ESP_VIDEO_MIPI_CSI_DEVICE_NAME,O_RDONLY); if(fd<0)goto done;
 struct v4l2_format f={.type=V4L2_BUF_TYPE_VIDEO_CAPTURE}; f.fmt.pix.width=s_img.header.w;f.fmt.pix.height=s_img.header.h;f.fmt.pix.pixelformat=V4L2_PIX_FMT_RGB565;
 if(ioctl(fd,VIDIOC_S_FMT,&f)<0)goto closefd;
 struct v4l2_requestbuffers rq={.count=NBUF,.type=V4L2_BUF_TYPE_VIDEO_CAPTURE,.memory=V4L2_MEMORY_MMAP}; if(ioctl(fd,VIDIOC_REQBUFS,&rq)<0)goto closefd;
 void *maps[NBUF]={0}; size_t lens[NBUF]={0}; int count=rq.count<NBUF?rq.count:NBUF;
 for(int i=0;i<count;i++){struct v4l2_buffer b={.type=rq.type,.memory=rq.memory,.index=i};if(ioctl(fd,VIDIOC_QUERYBUF,&b)<0)goto cleanup; maps[i]=mmap(NULL,b.length,PROT_READ|PROT_WRITE,MAP_SHARED,fd,b.m.offset);lens[i]=b.length;if(maps[i]==MAP_FAILED){maps[i]=NULL;goto cleanup;}if(ioctl(fd,VIDIOC_QBUF,&b)<0)goto cleanup;}
 enum v4l2_buf_type type=V4L2_BUF_TYPE_VIDEO_CAPTURE;if(ioctl(fd,VIDIOC_STREAMON,&type)<0)goto cleanup;
 while(!s_stop){struct v4l2_buffer b={.type=rq.type,.memory=rq.memory};if(ioctl(fd,VIDIOC_DQBUF,&b)<0)break;size_t n=b.bytesused<s_img.data_size?b.bytesused:s_img.data_size;
 if(xSemaphoreTake(s_swap,pdMS_TO_TICKS(40))==pdTRUE){memcpy(s_back,maps[b.index],n);uint8_t *t=s_front;s_front=s_back;s_back=t;s_new=true;xSemaphoreGive(s_swap);}ioctl(fd,VIDIOC_QBUF,&b);}
 ioctl(fd,VIDIOC_STREAMOFF,&type);
 cleanup: for(int i=0;i<count;i++)if(maps[i])munmap(maps[i],lens[i]);
 closefd: close(fd);
 done: s_task=NULL;xSemaphoreGive(s_done);vTaskDelete(NULL);
}
static void refresh(lv_timer_t *t){(void)t;if(!s_target||!s_new)return;if(xSemaphoreTake(s_swap,0)!=pdTRUE)return;s_new=false;s_img.data=s_front;xSemaphoreGive(s_swap);lv_image_set_src(s_target,&s_img);lv_obj_invalidate(s_target);}
esp_err_t camera_mgr_start(lv_obj_t *image){if(!s_available)return ESP_ERR_NOT_SUPPORTED;if(s_task)return ESP_OK;s_target=image;s_stop=false;s_img.header.magic=LV_IMAGE_HEADER_MAGIC;s_img.header.cf=LV_COLOR_FORMAT_RGB565;s_img.header.w=640;s_img.header.h=480;s_img.header.stride=1280;s_img.data_size=640*480*2;s_front=heap_caps_malloc(s_img.data_size,MALLOC_CAP_SPIRAM);s_back=heap_caps_malloc(s_img.data_size,MALLOC_CAP_SPIRAM);s_swap=xSemaphoreCreateMutex();s_done=xSemaphoreCreateBinary();if(!s_front||!s_back||!s_swap||!s_done)return ESP_ERR_NO_MEM;lv_image_set_src(image,&s_img);lv_timer_create(refresh,33,NULL);if(xTaskCreatePinnedToCore(task,"camera_capture",6144,NULL,4,&s_task,1)!=pdPASS)return ESP_ERR_NO_MEM;return ESP_OK;}
void camera_mgr_stop(void){if(!s_task)return;s_stop=true;if(s_done)xSemaphoreTake(s_done,pdMS_TO_TICKS(2000));s_target=NULL;}
