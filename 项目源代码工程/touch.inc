// 页面切换统一清理延迟单击，防止跨页误触。
static void enter(enum Mode m){
    mode=m;pending=0;fullview=0;
    if(m!=VIEW)playing=0;
    timer();refresh();
}
static void open_view(int autoplay){
    if(!total)return;
    playing=autoplay;reset_zoom();rebuild();save();enter(VIEW);
}
static void open_grid(int favorites){
    onlyFav=favorites;
    int pos=rebuild();grid=pos<0?0:pos/9;enter(GRID);
}
static void magnify(int x,int y){
    zoomed=!zoomed;playing=0;
    panX=zoomed?400-x:0;panY=zoomed?240-y:0;
    refresh();
}
static void tap(int x,int y){
    timer();
    if(mode==HOME){
        onlyFav=0;
        if(y>=265&&y<321&&x>=36&&x<352)open_view(x>=200);
        else if(y>=361&&y<456&&x>=24&&x<784){
            int action=(x-24)/190;
            if(action<2)open_grid(action);
            else {origin=HOME;enter(action==2?OPTIONS:ABOUT);}
        }
        return;
    }
    if(!fullview&&x<120&&y<60){
        if(mode==VIEW)open_grid(onlyFav);
        else enter(mode==OPTIONS?origin:HOME);
        return;
    }
    if(mode==GRID){
        if(y>=421&&count){
            int pages=(count+8)/9;
            if(x<150||x>=650)grid=(grid+pages+(x<150?-1:1))%pages;
            refresh();
        }else if(x>=24&&x<786&&y>=65&&y<419){
            int pos=grid*9+(y-65)/118*3+(x-24)/254;
            if(pos<count){page=list[pos];open_view(0);}
        }
        return;
    }
    if(mode==OPTIONS){
        if(y>=82&&y<343){
            int d=x<450?-1:1,row=(y-82)/87;
            if(row==0)fx=(fx+8+d)%8;
            if(row==1)speed=(speed+4+d)%4;
            if(row==2)randomMode=!randomMode;
            save();refresh();
        }else if(y>=394&&y<=451){
            if(x>=242&&x<=394){if(origin==HOME)onlyFav=0;open_view(1);}
            if(x>=408&&x<=558){music_switch();refresh();}
        }
        return;
    }
    if(mode!=VIEW)return;
    if(!fullview&&y<60&&x>=670){
        marked[page]^=1;save();
        if(onlyFav&&!marked[page])open_grid(1);
        else refresh();
        return;
    }
    if(!fullview&&y>=410){
        switch(x/100){
        case 0:open_grid(onlyFav);break;
        case 1:playing=!playing;reset_zoom();refresh();break;
        case 2:turn[page]=(turn[page]+1)%4;reset_zoom();save();refresh();break;
        case 3:magnify(400,240);break;
        case 4:fullview=1;refresh();break;
        case 5:origin=VIEW;enter(OPTIONS);break;
        case 6:music_switch();refresh();break;
        }
        return;
    }
    // 第二次点在附近才算双击。放大时单击不会翻走照片。
    if(pending&&now()-tapTime<=300&&abs(x-tapX)<55&&abs(y-tapY)<55){
        pending=0;magnify(x,y);
    }else{
        pending=1;tapTime=now();tapX=x;tapY=y;
    }
}
static void timers(long long ms){
    if(held)return;
    if(pending&&ms-tapTime>=300){
        pending=0;
        if(!zoomed&&mode==VIEW)change(tapX<400?-1:1,0);
    }else if(playing&&mode==VIEW&&ms>=deadline)change(1,1);
}
enum { NORMAL,HOLD_EXIT,CANCEL_EXIT,HOLD_MS=3000,DRAG };
static int press;
static long long started;
static int in_exit(int x,int y){
    return (mode==HOME&&x>=646&&x<782&&y>=22&&y<69)||
        (mode==VIEW&&!fullview&&x>=704&&x<796&&y>=420&&y<470);
}
static void tick(long long ms){
    if(press!=HOLD_EXIT)return;
    long long elapsed=ms-started;
    int width=elapsed>=HOLD_MS?76:(int)(elapsed*76/HOLD_MS);
    int top=mode==HOME?60:461,left=mode==HOME?676:712;
    for(int y=top;y<top+4;y++)for(int i=0;i<76;i++)
        lcd[y][left+i]=i<width?MINT:0x486271;
    if(elapsed>=HOLD_MS){done=1;puts("长按退出");}
}
// ARMv7 内核事件时间戳为两个 32 位字段，等 SYN_REPORT 后再处理同一帧的坐标。
struct event {uint32_t sec,usec;uint16_t type,code;int32_t value;};
static int xmax=1024,ymax=600;
static void process(struct event e){
    static int x,y,x0,y0,down,px,py;
    if(e.type==3&&e.code==0)x=limit(e.value,0,xmax-1)*W/xmax;
    if(e.type==3&&e.code==1)y=limit(e.value,0,ymax-1)*H/ymax;
    if(e.type==1&&e.code==330)down=e.value!=0;
    if(e.type||e.code)return;
    if(down&&!held){
        x0=x;y0=y;px=panX;py=panY;held=1;
        press=in_exit(x,y)?HOLD_EXIT:NORMAL;
        started=now();
    }
    if(!held)return;
    int dx=x-x0,dy=y-y0;
    if(press==HOLD_EXIT&&!in_exit(x,y)){press=CANCEL_EXIT;refresh();}
    if(press==HOLD_EXIT)tick(now());
    if(mode==VIEW&&zoomed&&(fullview||(y0>=60&&y0<410))&&
       (press==DRAG||(press==NORMAL&&(abs(dx)>10||abs(dy)>10)))){
        press=DRAG;pending=0;panX=px+dx;panY=py+dy;refresh();
    }
    if(!down){
        printf("手势 %d,%d -> %d,%d\n",x0,y0,x,y);
        held=0;timer();
        if(press==NORMAL){
            if(abs(dx)<25&&abs(dy)<25)tap(x0,y0);
            else if(abs(dx)>=45&&abs(dx)>abs(dy)){
                if(mode==VIEW)change(dx<0?1:-1,0);
                else if(mode==GRID)tap(dx<0?700:80,445);
            }else if(abs(dy)>=50&&mode==VIEW){
                pending=0;fullview=dy<0;refresh();
            }
        }else if(press!=DRAG&&!done)refresh();
        press=NORMAL;
    }
}
