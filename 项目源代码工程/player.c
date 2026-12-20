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
#include "font.h"

enum { W=800,H=480,N=5,WHITE=0xffffff,MINT=0x81f1ce,NAVY=0x0b1e29 };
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
// 先复制当前照片。全屏时不绘制标题、进度条和按钮，原图缓存始终保持不变。
static void render(void){
    const unsigned char *titles[]={title0,title1,title2,title3,title4};
    const unsigned char *nums[]={num0,num1,num2,num3,num4};
    memcpy(buf,photo[page],sizeof buf);
    if(fullview)return;
    // 上下渐变遮罩提高文字对比度，底部 72 行留给六个操作按钮。
    for(int y=0;y<408;y++){
        int t=y<110?175-y*175/110:y>264?(y-264)*215/144:0;
        if(t)for(int x=0;x<W;x++)buf[y][x]=blend(buf[y][x],NAVY,t);
    }
    box(30,23,6,23,2,MINT);label(130,35,brand,WHITE);
    box(686,16,84,38,18,NAVY);label(728,35,group,MINT);
    label(95,349,titles[page],WHITE);label(719,355,nums[page],WHITE);
    for(int i=0;i<N;i++)box(30+i*149,385,141,4,1,i==page?MINT:0x98a5aa);
    box(0,408,W,72,0,NAVY);
    const unsigned char *items[]={prev,playing?pauseLabel:play,next,music,full,quit};
    for(int i=0;i<6;i++){
        int cx=(2*i+1)*W/12;
        int active=i==1||(i==3&&child);
        box(cx-59,420,118,48,12,active?MINT:0x1b3542);
        label(cx,444,items[i],active?NAVY:WHITE);
    }
}
static void refresh(void){render();memcpy(lcd,buf,sizeof buf);}
// 仅在自测时保存原始帧，用于逐像素比较不同平台的绘制结果。
static void snapshot(const char *name){
    if(testing){
        FILE *f=fopen(name,"wb");
        if(f){fwrite(lcd,1,sizeof buf,f);fclose(f);}
    }
}
// 点击按水平条带展开，滑动让新旧画面一起沿手势方向平移。
static void change(int dir,int slide){
    static Screen old;
    memcpy(old,buf,sizeof old);
    // dir 为 +1 或 -1。取模前加 N，保证第一页向前翻时回到末页。
    page=(page+dir+N)%N;
    render();
    int height=fullview?H:408;
    long long start=now();
    for(int n=1;n<=16;n++){
        int shift=W*n/16;
        for(int y=0;y<height;y++){
            // 百叶窗以 34 行为一个条带。推移则将旧图未移出的部分与新图露出的部分拼接。
            if(!slide){
                if(y%34<34*n/16)memcpy(lcd[y],buf[y],W*4);
            }else if(dir>0){
                memcpy(lcd[y],old[y]+shift,(W-shift)*4);
                memcpy(lcd[y]+W-shift,buf[y],shift*4);
            }else{
                memcpy(lcd[y],buf[y]+W-shift,shift*4);
                memcpy(lcd[y]+shift,old[y],(W-shift)*4);
            }
        }
        if(n==8)snapshot(slide?"slide.raw":"blind.raw");
        // 以动画开始时间为基准，每帧预算 20 毫秒，绘制耗时已计入预算。
        long long delay=start+n*20-now();
        if(!testing && delay>0)usleep(delay*1000);
    }
    memcpy(lcd,buf,sizeof buf);
    deadline=now()+3000;
    printf("第 %d 张，%s\n",page+1,slide?"推移":"百叶窗");
}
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
// x、y 是起点，dx、dy 是抬起时的位移。先判断滑动，忽略介于点击和滑动之间的抖动。
static void gesture(int x,int y,int dx,int dy){
    deadline=now()+3000;
    if(abs(dx)>=45 && abs(dx)>abs(dy)){change(dx<0?1:-1,1);return;}
    if(abs(dy)>=50){fullview=dy<0;refresh();return;}
    if(abs(dx)>24||abs(dy)>24)return;
    if(fullview||y<408){change(x<400?-1:1,0);return;}
    // 工具栏按等宽六列分区，与 render 中各按钮中心的计算对应。
    switch(x*6/W){
        case 0:change(-1,0);return;
        case 1:playing=!playing;break;
        case 2:change(1,0);return;
        case 3:music_switch();break;
        case 4:fullview=1;break;
        case 5:return; // 短按退出区不执行操作。
    }
    refresh();
}
// ARMv7 的内核输入记录为 16 字节，时间戳按两个32位整数读取。
struct event {uint32_t sec,usec;uint16_t type,code;int32_t value;};
// 退出手势一旦滑出便失效，必须抬手重新按下。长按计时独立于轮播。
enum { NORMAL, HOLD_EXIT, CANCEL_EXIT, HOLD_MS=3000 };
static int press;
static long long started;
static int in_exit(int x,int y){
    return !fullview && x>=674 && x<792 && y>=420 && y<468;
}
// 只更新按钮下方的进度条。静止时由 poll 超时驱动，持续移动时在完整事件帧后更新。
static void tick(long long ms){
    if(press!=HOLD_EXIT)return;
    long long elapsed=ms-started;
    int width=elapsed>=HOLD_MS?96:(int)(elapsed*96/HOLD_MS);
    for(int y=460;y<464;y++)
        for(int x=0;x<96;x++)lcd[y][685+x]=x<width?MINT:0x486271;
    if(elapsed>=HOLD_MS){
        done=1;
        puts("已长按 3 秒，退出相册");
    }
}
static int xmax=1024,ymax=600;
// 读取 EV_ABS 坐标和 BTN_TOUCH 状态。归一化后限制到 0～799、0～479。
static void process(struct event e){
    static int x,y,x0,y0,down;
    if(e.type==3&&e.code==0)x=e.value<0?0:e.value>=xmax?799:e.value*W/xmax;
    if(e.type==3&&e.code==1)y=e.value<0?0:e.value>=ymax?479:e.value*H/ymax;
    if(e.type==1&&e.code==330)down=e.value!=0;
    // 一组事件收齐再判定起点，兼容按下消息先于坐标到达。
    if(e.type==0&&e.code==0){
        if(down&&!held){
            x0=x;y0=y;held=1;
            press=in_exit(x,y)?HOLD_EXIT:NORMAL;
            started=now();
        }
        if(press==HOLD_EXIT && !in_exit(x,y)){
            press=CANCEL_EXIT;
            refresh();
        }
        if(down)tick(now());
        if(!down&&held){
            held=0;
            printf("触摸 %d,%d 到 %d,%d\n",x0,y0,x,y);
            if(press==NORMAL)gesture(x0,y0,x-x0,y-y0);
            else{
                tick(now());
                press=NORMAL;
                deadline=now()+3000;
                if(!done)refresh();
            }
        }
    }
}
// 自测时模拟按下、移动和释放，复用真实事件处理函数，不向系统输入设备写数据。
static void simulate(int x,int y,int end){
    process((struct event){0,0,1,330,1});
    process((struct event){0,0,3,0,x});
    process((struct event){0,0,3,1,y});
    process((struct event){0});
    process((struct event){0,0,3,0,end});
    process((struct event){0,0,1,330,0});
    process((struct event){0});
}
// 信号处理函数只设置退出标记，资源释放留给主循环完成。
static volatile sig_atomic_t stop;
static void finish(int sig){(void)sig;stop=1;}
int main(int argc,char **argv){
    setbuf(stdout,NULL);
    testing=argc>1&&!strcmp(argv[1],"--test");
    for(int i=0;i<N;i++){
        char path[64];snprintf(path,sizeof path,"photos/%d.bmp",i+1);
        FILE *f=fopen(path,"rb");
        if(!f||load(f,i)){fprintf(stderr,"图片读取失败 %s\n",path);return 1;}
        fclose(f);
    }
    if(testing){
        static Screen mock;
        lcd=mock;refresh();snapshot("start.raw");
        simulate(880,200,880);if(page!=1)return 2;
        snapshot("second.raw");
        simulate(900,270,120);if(page!=2)return 3;
        snapshot("third.raw");
        simulate(90,100,700);if(page!=1)return 4;
        simulate(30,120,30);if(page!=0)return 5;
        simulate(40,100,40);if(page!=4)return 6;
        simulate(900,100,900);if(page!=0)return 7;
        simulate(256,555,256);if(!playing)return 8;
        simulate(775,550,775);if(!fullview)return 9;
        gesture(0,0,0,120);if(fullview)return 10;
        // 先短按，再滑出后移回，最后测试不松手时的 3 秒边界。
        simulate(938,555,938);if(done||held||press!=NORMAL)return 11;
        struct event down={0,0,1,330,1},up={0,0,1,330,0},syn={0};
        process(down);process(syn);
        process((struct event){0,0,3,0,720});process(syn);
        process((struct event){0,0,3,0,938});process(syn);
        tick(started+3100);if(done||press!=CANCEL_EXIT)return 12;
        process(up);process(syn);
        process(down);process(syn);
        tick(started+1500);snapshot("hold.raw");
        tick(started+2999);if(done||press!=HOLD_EXIT)return 13;
        tick(started+3000);if(!done)return 14;
        puts("触摸、循环、短按取消、滑出取消及长按边界测试通过");return 0;
    }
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
    playing=argc>1&&!strcmp(argv[1],"--auto");
    refresh();deadline=now()+3000;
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
        else if(playing&&!held&&now()>=deadline)change(1,page%2);
    }
    if(child)music_switch();
    munmap(lcd,sizeof buf);close(fd);return 0;
}


