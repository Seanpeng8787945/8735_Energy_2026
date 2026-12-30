/* V6 ROI recognition firmware; local project, not synchronized to GitHub. */
#include <WiFi.h>
#include <Wire.h>
#include <U8g2lib.h>
#include "StreamIO.h"
#include "VideoStream.h"
#include "RTSP.h"
#include "NNObjectDetection.h"
#include "VideoStreamOverlay.h"

static constexpr int VIDEO_CHANNEL=0, NN_CHANNEL=3, CLASS_COUNT=4, NN_WIDTH=416, NN_HEIGHT=416;
static constexpr char MODEL_PATH[]="sd:/NN_MDL/yolov7_tiny.nb";
static constexpr float ROI_X_MIN=0.15f, ROI_Y_MIN=0.10f, ROI_X_MAX=0.85f, ROI_Y_MAX=0.95f;
static constexpr float MAX_BOX_AREA=0.50f, TRACK_MATCH=0.18f;
static constexpr unsigned long STABLE_MS=1000UL, TIMEOUT_MS=1500UL;
char WIFI_SSID[]="YOUR_WIFI_PASSWORD"; const char WIFI_PASSWORD[]="YOUR_WIFI_PASSWORD";
const char *const CLASS_NAMES[CLASS_COUNT]={"metal","paper","plastic","trash"};
struct Track{bool active; float x,y; int type; unsigned long first,last;}; Track tracks[8] = {};
VideoSetting videoConfig(VIDEO_HD,CAM_FPS,VIDEO_H264,0), nnConfig(NN_WIDTH,NN_HEIGHT,10,VIDEO_RGB,0);
NNObjectDetection objectDetection; StreamIO videoStreamer(1,1), videoStreamerNN(1,1); RTSP rtsp;
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0,U8X8_PIN_NONE); int rtspPort=0;

uint32_t colorFor(int t){if(t==0)return OSD_COLOR_YELLOW;if(t==1)return ARGB(0xff,0x80,0xd8,0xff);if(t==2)return ARGB(0xff,0xff,0x80,0xc0);if(t==3)return OSD_COLOR_GREEN;return OSD_COLOR_WHITE;}
void status(const char*a,const char*b=nullptr){oled.clearBuffer();oled.setFont(u8g2_font_6x10_tf);oled.drawStr(0,10,"YOLOv7 ROI V6");if(a)oled.drawStr(0,30,a);if(b)oled.drawStr(0,48,b);oled.sendBuffer();}
void ipText(char*out,size_t n){IPAddress ip=WiFi.localIP();snprintf(out,n,"%u.%u.%u.%u",ip[0],ip[1],ip[2],ip[3]);}
void wifi(){status("YOUR_WIFI_PASSWORD",WIFI_SSID);while(WiFi.status()!=WL_CONNECTED){WiFi.begin(WIFI_SSID,WIFI_PASSWORD);unsigned long t=millis();while(WiFi.status()!=WL_CONNECTED&&millis()-t<15000UL)delay(250);}char ip[20];ipText(ip,sizeof(ip));Serial.print("YOUR_WIFI_PASSWORD");Serial.println(ip);status("YOUR_WIFI_PASSWORD",ip);delay(3000);}
int findTrack(float x,float y,unsigned long now,bool*used){int best=-1;float bd=TRACK_MATCH;for(int i=0;i<8;i++){if(!tracks[i].active||used[i]||now-tracks[i].last>TIMEOUT_MS)continue;float dx=x-tracks[i].x,dy=y-tracks[i].y,d=sqrtf(dx*dx+dy*dy);if(d<bd){bd=d;best=i;}}return best;}
int allocTrack(unsigned long now){int old=0;for(int i=0;i<8;i++){if(!tracks[i].active||now-tracks[i].last>TIMEOUT_MS)return i;if(tracks[i].last<tracks[old].last)old=i;}return old;}

void setup(){Serial.begin(115200);delay(500);oled.setI2CAddress(0x3C<<1);oled.begin();status("Starting...");
  Serial.println("\r\n=== V6_yolov7_trash3_5x ROI ===");Serial.println("threshold=0.55 area<=50% stable=1s");Serial.println("labels: metal,paper,plastic,trash");Serial.print("SD model: ");Serial.println(MODEL_PATH);
  wifi();videoConfig.setRotation(1);videoConfig.setBitrate(2*1024*1024);Camera.configVideoChannel(VIDEO_CHANNEL,videoConfig);Camera.configVideoChannel(NN_CHANNEL,nnConfig);Camera.videoInit();
  rtsp.configVideo(videoConfig);rtsp.begin();rtspPort=rtsp.getPort();objectDetection.configVideo(nnConfig);objectDetection.configThreshold(0.55,0.30);objectDetection.modelSelect(OBJECT_DETECTION,CUSTOMIZED_YOLOV7TINY,NA_MODEL,NA_MODEL);objectDetection.begin();
  videoStreamer.registerInput(Camera.getStream(VIDEO_CHANNEL));videoStreamer.registerOutput(rtsp);if(videoStreamer.begin()!=0){status("RTSP FAILED");return;}
  videoStreamerNN.registerInput(Camera.getStream(NN_CHANNEL));videoStreamerNN.setStackSize();videoStreamerNN.setTaskPriority();videoStreamerNN.registerOutput(objectDetection);if(videoStreamerNN.begin()!=0){status("NN LINK FAILED");return;}
  Camera.channelBegin(VIDEO_CHANNEL);Camera.channelBegin(NN_CHANNEL);
  VideoSetting overlayConfig=videoConfig; overlayConfig.setRotation(0);
  OSD.configVideo(VIDEO_CHANNEL,overlayConfig);OSD.begin();char ip[20];ipText(ip,sizeof(ip));Serial.print("RTSP URL: rtsp://");Serial.print(ip);Serial.print(":");Serial.println(rtspPort);Serial.println("ROI READY");}

void loop(){std::vector<ObjectDetectionResult> r=objectDetection.getResult();int n=objectDetection.getResultCount(),w=videoConfig.width(),h=videoConfig.height(),shown=0;unsigned long now=millis();bool used[8]={};OSD.createBitmap(VIDEO_CHANNEL);
  OSD.drawRect(VIDEO_CHANNEL,ROI_X_MIN*w,ROI_Y_MIN*h,ROI_X_MAX*w,ROI_Y_MAX*h,2,OSD_COLOR_WHITE);
  for(int i=0;i<n;i++){ObjectDetectionResult item=r[i];int t=item.type();if(t<0||t>=CLASS_COUNT)continue;
    // Keep NN coordinates in their native orientation; the overlay is unrotated.
    float xmin=item.xMin(),ymin=item.yMin(),xmax=item.xMax(),ymax=item.yMax();
    xmin=fmaxf(0.0f,fminf(1.0f,xmin));ymin=fmaxf(0.0f,fminf(1.0f,ymin));xmax=fmaxf(0.0f,fminf(1.0f,xmax));ymax=fmaxf(0.0f,fminf(1.0f,ymax));
    if(xmax<=xmin||ymax<=ymin)continue;float area=(xmax-xmin)*(ymax-ymin);float cx=(xmin+xmax)*.5f,cy=(ymin+ymax)*.5f;
    if(area>MAX_BOX_AREA||cx<ROI_X_MIN||cx>ROI_X_MAX||cy<ROI_Y_MIN||cy>ROI_Y_MAX)continue;
    int k=findTrack(cx,cy,now,used);if(k<0)k=allocTrack(now);Track &tr=tracks[k];if(!tr.active||now-tr.last>TIMEOUT_MS||tr.type!=t){tr.active=true;tr.type=t;tr.first=now;}tr.x=cx;tr.y=cy;tr.last=now;used[k]=true;if(now-tr.first<STABLE_MS)continue;
    int px=xmin*w,py=ymin*h,qx=xmax*w,qy=ymax*h;OSD.drawRect(VIDEO_CHANNEL,px,py,qx,qy,4,colorFor(t));char label[40];snprintf(label,sizeof(label),"%s %d",CLASS_NAMES[t],item.score());OSD.drawText(VIDEO_CHANNEL,px,py-OSD.getTextHeight(VIDEO_CHANNEL),label,OSD_COLOR_CYAN);shown++;}
  char count[24];snprintf(count,sizeof(count),"objects:%d",shown);OSD.drawText(VIDEO_CHANNEL,8,24,count,OSD_COLOR_RED);OSD.update(VIDEO_CHANNEL);delay(50);
}
