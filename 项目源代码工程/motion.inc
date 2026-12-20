static Screen old;
static FILE *video;
static void record(int frames){
    if(video)while(frames--)fwrite(lcd,1,sizeof buf,video);
}
// 将 10×6 个格子沿外圈依次编号，逐层向中心收拢。
static int spiral[6][10];
static void order_tiles(void){
    int n=0;
    for(int a=0;a<3;a++){
        for(int x=a;x<10-a;x++)spiral[a][x]=n++;
        for(int y=a+1;y<6-a;y++)spiral[y][9-a]=n++;
        for(int x=8-a;x>=a;x--)spiral[5-a][x]=n++;
        for(int y=4-a;y>a;y--)spiral[y][a]=n++;
    }
}
// 所有特效只读前后两帧，在内存中合成后一次拷入显存，避免反复读取设备。
static Screen stage;
static void animate(int dir){
    long long start=now();
    for(int n=1;n<=16;n++){
        int shift=50*n,r=30*n,block=34-2*n;
        for(int y=0;y<H;y++)for(int x=0;x<W;x++){
            int dx=x-400,dy=y-240,show=0;
            unsigned pixel=buf[y][x];
            switch(fx){
            case 0:show=y%40<40*n/16;break;
            case 1:{
                int u=x+dir*shift;
                pixel=u<0?buf[y][W+u]:u>=W?buf[y][u-W]:old[y][u];
                show=1;break;
            }
            case 2:pixel=blend(old[y][x],pixel,16*n);show=1;break;
            case 3:show=dx*dx+dy*dy<=r*r;break;
            case 4:show=y%80<10*n-80*((x/80+y/80)%2);break;
            case 5:show=abs(dx)<=n*25;break;
            case 6:show=spiral[y/80][x/80]*16<60*n;break;
            case 7:if(n<16)pixel=buf[y/block*block][x/block*block];
                   show=1;break;
            }
            stage[y][x]=show?pixel:old[y][x];
        }
        memcpy(lcd,stage,sizeof stage);record(1);
        long long ms=start+n*24-now();
        if(!testing&&ms>0)usleep(ms*1000);
    }
}
// 开机以淡入呈现封面，不改变用户保存的切换特效。
static void welcome(void){
    int saved=fx;
    memset(old,0,sizeof old);render();fx=2;animate(1);fx=saved;
}
static void reset_zoom(void){zoomed=panX=panY=pending=0;}
static void change(int dir,int automatic){
    int pos=rebuild();
    if(count<2){timer();return;}
    // 随机播放跳过当前项，手动翻页始终按顺序，便于回看。
    if(automatic&&randomMode)dir=1+rand()%(count-1);
    memcpy(old,buf,sizeof old);
    page=list[(pos+count+dir)%count];
    reset_zoom();render();animate(dir>0?1:-1);
    save();timer();
    printf("第%d张，特效%d\n",page+1,fx+1);
}
