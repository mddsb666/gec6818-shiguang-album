// 拾光相册 · 第 28 组。启动时缓存照片，主循环把触摸事件和轮播计时交给同一套换页逻辑。
#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <poll.h>
#include <signal.h>
#include <time.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>
#include "font.h"

enum { W=800,H=480,N=48,WHITE=0xffffff,MINT=0x81f1ce,NAVY=0x0b1e29 };
typedef uint32_t Screen[H][W];
// photo 保存五张原图，buf 是叠加界面后的完整帧。lcd 指向显存，测试时指向模拟屏幕。
static Screen photo[N],buf;
static uint32_t (*lcd)[W];
// page 从 0 开始。child 保存音乐子进程号，held 表示本次触摸尚未抬手。
static int page,playing,fullview,done,testing,child,held;
static long long deadline;
// 动画和轮播使用单调时钟，避免调整系统时间引起跳帧或长时间停顿。
static long long now(void){
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec*1000LL+t.tv_nsec/1000000;
}
// 从低位到高位组装四个字节，不要求传入地址按四字节对齐。
static uint32_t le(const unsigned char *p){
    return p[0]|p[1]<<8|p[2]<<16|(uint32_t)p[3]<<24;
}
// 支持24位和32位未压缩BMP，处理行补齐、正负高度和等比居中。
static int load(FILE *f,int k){
    unsigned char b[54],line[W*4];
    if(fread(b,1,54,f)!=54 || memcmp(b,"BM",2) || le(b+30) ||
       le(b+14)<40 || le(b+10)<54 || b[26]!=1 || b[27] || b[29])return -1;
    // BMP 头中 18、22、28 字节处依次是宽度、有符号高度和每像素位数。
    int w=(int32_t)le(b+18), h=(int32_t)le(b+22), bytes=b[28]/8;
    if(w<=0||w>W||!h||h < -H||h>H||(b[28]!=24&&b[28]!=32)
       ||fseek(f,le(b+10),SEEK_SET))return -1;
    // 每行补齐到 4 字节边界。先按屏宽缩放，高度超出时改为按屏高缩放。
    int a=abs(h),dw=W,dh=W*a/w,stride=(w*bytes+3)&~3;
    if(dh>H){dh=H;dw=w*H/a;}
    if(!dw)dw=1;
    for(int i=0;i<a;i++){
        if(fread(line,1,stride,f)!=(size_t)stride)return -1;
        // 正高度从底行开始存储，负高度从顶行开始。将源行映射到对应的屏幕行区间。
        int y=h>0?a-i-1:i;
        for(int j=y*dh/a;j<(y+1)*dh/a;j++)
            for(int x=0;x<dw;x++){
                // 按 B、G、R 顺序读取，组装为显存使用的 0x00RRGGBB，忽略第四个字节。
                unsigned char *p=line+x*w/dw*bytes;
                photo[k][j+(H-dh)/2][x+(W-dw)/2]=p[0]|p[1]<<8|p[2]<<16;
            }
    }
    return 0;
}
// 按权重 t 混色。红蓝通道一起计算，绿色单独计算，避免通道之间的进位干扰。
static unsigned blend(unsigned a,unsigned b,unsigned t){
    unsigned m=0xff00ff;
    return ((((a&m)*(256-t)+(b&m)*t)>>8)&m)|
           ((((a&0xff00)*(256-t)+(b&0xff00)*t)>>8)&0xff00);
}
// 圆角矩形的四角用到圆心的距离裁剪。调用方保证矩形完全在屏幕内。
static void box(int x,int y,int w,int h,int r,unsigned c){
    for(int j=0;j<h;j++)for(int i=0;i<w;i++){
        int dx=i<r?r-i:i>=w-r?i-w+r+1:0;
        int dy=j<r?r-j:j>=h-r?j-h+r+1:0;
        if(dx*dx+dy*dy<=r*r)buf[y+j][x+i]=c;
    }
}
// 点阵头两个字节存宽高，后面每个字节为一个像素的覆盖率。坐标指定文字中心。
static void label(int x,int y,const unsigned char *p,unsigned c){
    int w=*p++,h=*p++;
    x-=w/2;y-=h/2;
    for(int j=0;j<h;j++)for(int i=0;i<w;i++,p++)
        buf[y+j][x+i]=blend(buf[y+j][x+i],c,*p);
}
#include "pages.inc"
static void refresh(void){render();memcpy(lcd,buf,sizeof buf);}
// 仅在自测时保存原始帧，用于逐像素比较不同平台的绘制结果。
static void snapshot(const char *name){
    if(testing){
        FILE *f=fopen(name,"wb");
        if(f){fwrite(lcd,1,sizeof buf,f);fclose(f);}
    }
}
#include "motion.inc"
// 默认用板载音频接口合成轻音乐；如有指定曲目则调用同目录播放器。
static void soundtrack(void){
    if(!access("./mplayer",X_OK)&&!access("music.mp3",R_OK))
        execl("./mplayer","mplayer","-really-quiet","-loop","0","music.mp3",(char*)0);
    int fd=open("/dev/dsp",O_WRONLY);
    // 配置有符号 16 位小端双声道。驱动可能调整采样率，合成时使用返回值。
    int format=16,channels=2,rate=44100;
    if(fd<0||ioctl(fd,_IOWR('P',5,int),&format)<0||format!=16||
       ioctl(fd,_IOWR('P',6,int),&channels)<0||channels!=2||
       ioctl(fd,_IOWR('P',2,int),&rate)<0||rate<8000){
        perror("音频初始化失败");_exit(1);
    }
    // 音符按频率排列。每个音持续约 375 毫秒，使用三角波和渐强渐弱包络减轻爆音。
    int notes[]={262,330,392,494,440,392,330,294,220,330,392,523,494,392,330,294,
                 175,262,349,440,523,440,392,330,196,294,392,494,440,392,294,247};
    int16_t samples[1024];
    for(int i=0;;i=(i+1)%32){
        int len=rate*3/8;
        for(int n=0;n<len;){
            int count=len-n>512?512:len-n;
            for(int j=0;j<count;j++,n++){
                int p=(n*notes[i])%rate;
                int v=abs(2*p-rate)*6000/rate-3000;
                int env=n<300?n*1000/300:(len-n)*1000/len;
                samples[j*2]=samples[j*2+1]=v*env/1000;
            }
            int pos=0;
            while(pos<count*4){
                int m=write(fd,(char*)samples+pos,count*4-pos);
                if(m<=0)_exit(1);
                pos+=m;
            }
        }
    }
}
// 音乐在子进程播放，避免阻塞触摸。关闭时回收子进程，防止退出后仍有声音。
static void music_switch(void){
    if(child>0){kill(child,SIGTERM);waitpid(child,NULL,0);child=0;}
    else{
        int p=fork();
        if(p==0){signal(SIGTERM,SIG_DFL);soundtrack();_exit(1);}
        if(p>0)child=p;
    }
}
#include "touch.inc"
#include "tests.inc"
// 信号处理函数只设置退出标记，资源释放留给主循环完成。
static volatile sig_atomic_t stop;
static void finish(int sig){(void)sig;stop=1;}
int main(int argc,char **argv){
    setbuf(stdout,NULL);
    scan();order_tiles();srand((unsigned)time(NULL));
    if(argc>1&&(!strcmp(argv[1],"--test")||!strcmp(argv[1],"--demo")))
        return selftest(!strcmp(argv[1],"--demo"));
    restore();rebuild();
    int fb=open("/dev/fb0",O_RDWR),fd=open("/dev/input/event0",O_RDONLY|O_CLOEXEC);
    if(fb<0||fd<0){perror("设备打开失败");return 1;}
    lcd=mmap(NULL,sizeof buf,PROT_READ|PROT_WRITE,MAP_SHARED,fb,0);
    close(fb);
    if(lcd==MAP_FAILED){perror("显存映射失败");return 1;}
    // 通过 EVIOCGABS 查询 X/Y 轴上限。查询失败时保留教学板的 1024×600 默认范围。
    int axis[6]={0};
    if(!ioctl(fd,_IOR('E',0x40,int[6]),axis)&&axis[2]>0)xmax=axis[2]+1;
    if(!ioctl(fd,_IOR('E',0x41,int[6]),axis)&&axis[2]>0)ymax=axis[2]+1;
    if(argc>=3){xmax=atoi(argv[1]);ymax=atoi(argv[2]);if(xmax<1||ymax<1)return 1;}
    printf("触控范围 %d x %d\n",xmax,ymax);
    signal(SIGTERM,finish);signal(SIGINT,finish);
    playing=total&&argc>1&&!strcmp(argv[1],"--auto");
    if(playing)mode=VIEW;
    if(playing)refresh();else welcome();
    timer();
    struct pollfd p={fd,POLLIN,0};
    // 每次最多等待 80 毫秒。触摸期间暂停计时换页，避免手指滑动时画面自行切换。
    while(!done&&!stop){
        if(child&&waitpid(child,NULL,WNOHANG)==child){child=0;refresh();}
        int r=poll(&p,1,press==HOLD_EXIT?20:80);
        if(r<0&&errno==EINTR)continue;
        if(r<0||(p.revents&(POLLERR|POLLHUP|POLLNVAL)))break;
        if(r>0){
            struct event e;
            if(read(fd,&e,sizeof e)!=sizeof e)break;
            process(e);
        }else if(press==HOLD_EXIT)tick(now());
        else timers(now());
    }
    if(child)music_switch();
    munmap(lcd,sizeof buf);close(fd);return 0;
}
