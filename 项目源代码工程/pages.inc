// 页面状态与照片序号分离，筛选收藏后仍使用原始序号访问图片。
enum Mode { HOME, GRID, VIEW, OPTIONS, ABOUT };
static enum Mode mode=HOME,origin=HOME;
static int total,marked[N],turn[N],list[N],count,onlyFav,grid,fx,speed=1,randomMode;
static int zoomed,panX,panY,pending,saveError;
static long long tapTime;
static int tapX,tapY;
static char names[N][256];
static const int seconds[]={1,3,5,10};
static const unsigned char *effects[]={t_effect0,t_effect1,t_effect2,t_effect3,t_effect4,t_effect5,t_effect6,t_effect7};
static const unsigned char *times[]={t_time0,t_time1,t_time2,t_time3};
static int limit(int v,int a,int b){return v<a?a:v>b?b:v;}
static void timer(void){deadline=now()+1000*seconds[speed];}

// 只加载普通 BMP 文件，损坏的照片不会占用有效序号。按文件名自然排序。
static void scan(void){
    struct dirent **files;
    int n=scandir("photos",&files,NULL,versionsort);
    if(n<0){perror("无法扫描 photos");return;}
    for(int i=0;i<n;i++){
        char *s=files[i]->d_name,*ext=strrchr(s,'.');
        if(total<N && ext && !strcasecmp(ext,".bmp") && !strpbrk(s,"\r\n") && strlen(s)<256){
            char path[272];snprintf(path,sizeof path,"photos/%s",s);
            struct stat st;
            FILE *f=(!lstat(path,&st)&&S_ISREG(st.st_mode))?fopen(path,"rb"):NULL;
            if(f){
                if(!load(f,total)){strcpy(names[total],s);total++;}
                else fprintf(stderr,"跳过无效图片 %s\n",s);
                fclose(f);
            }
        }
        free(files[i]);
    }
    free(files);
    printf("已加载 %d 张照片\n",total);
}
static int rebuild(void){
    count=0;int pos=-1;
    for(int i=0;i<total;i++)if(!onlyFav||marked[i]){
        if(i==page)pos=count;
        list[count++]=i;
    }
    return pos;
}
// 先同步临时文件再原子替换，掉电时避免把旧配置截断。以文件名关联收藏与旋转角度。
static void save(void){
    if(testing==2)return;
    FILE *f=fopen(".sg.tmp","w");
    saveError=1;
    if(!f){perror("写配置");return;}
    fprintf(f,"SG2 %d %d %d\n",fx,speed,randomMode);
    for(int i=0;i<total;i++)
        fprintf(f,"%d %d %d %s\n",marked[i],turn[i],page==i,names[i]);
    int bad=ferror(f)||fflush(f)||fsync(fileno(f));
    if(fclose(f)||bad||rename(".sg.tmp",".sg.state")){perror("保存设置");return;}
    int d=open(".",O_DIRECTORY|O_RDONLY);
    if(d>=0){fsync(d);close(d);}
    saveError=0;
}
static void restore(void){
    FILE *f=fopen(".sg.state","r");
    if(!f)return;
    char s[320],name[256];int a,b,c;
    if(fgets(s,sizeof s,f)&&sscanf(s,"SG2 %d %d %d",&a,&b,&c)==3){
        fx=limit(a,0,7);speed=limit(b,0,3);randomMode=!!c;
        while(fgets(s,sizeof s,f))if(sscanf(s,"%d %d %d %255[^\n]",&a,&b,&c,name)==4){
            for(int i=0;i<total;i++)if(!strcmp(name,names[i])){
                marked[i]=!!a;turn[i]=limit(b,0,3);if(c)page=i;
            }
        }
    }
    fclose(f);
}
// 九宫格、照片页和首页共用点阵与圆角按钮，不依赖板端字体库。
static void button(int x,int y,int w,int h,const unsigned char *text,int on){
    box(x,y,w,h,12,on?MINT:0x1e3947);
    label(x+w/2,y+h/2,text,on?NAVY:WHITE);
}
static void num(int cx,int y,const char *s,unsigned color){
    int x=cx-7*(int)strlen(s)+7;
    for(;*s;s++,x+=14){
        int i=*s=='/'?10:*s=='<'?11:*s=='>'?12:*s=='.'?13:*s-'0';
        if(i>=0&&i<14)label(x,y,digits[i],color);
    }
}
static void counter(int x,int y,int i,int n){
    char t[24];snprintf(t,sizeof t,"%02d/%02d",i,n);num(x,y,t,WHITE);
}
static void header(const unsigned char *title){
    button(18,12,98,44,t_backBtn,0);
    label(400,34,title,WHITE);
    label(738,34,t_group,MINT);
}
static void home(void){
    // 以最后一张浏览的照片作为封面，左侧渐暗便于阅读。
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        unsigned t=limit(248-x/3,28,248);
        if(y>292)t+=((256-t)*(y-292))/188;
        buf[y][x]=blend(photo[page][y][x],NAVY,t);
    }
    box(36,34,6,21,2,MINT);label(94,44,t_version,MINT);num(166,44,"2.0",WHITE);
    button(646,22,136,47,t_quit,0);
    label(94,152,t_hero,WHITE);label(136,213,t_intro,WHITE);
    button(36,265,154,56,total?t_continueBtn:t_empty,1);
    button(204,265,148,56,t_autoBtn,0);
    const unsigned char *menu[]={t_galleryBtn,t_favBtn,t_settingsBtn,t_aboutBtn};
    for(int i=0;i<4;i++){
        int x=24+i*190;
        box(x,361,181,95,16,0x142f3e);
        char id[16];snprintf(id,sizeof id,"0%d",i+1);num(x+31,386,id,MINT);
        label(x+60,426,menu[i],WHITE);num(x+155,425,">",MINT);
    }
}
static void tiles(void){
    header(onlyFav?t_favBtn:t_galleryBtn);
    if(!count){label(400,195,onlyFav?t_nothing:t_empty,WHITE);label(400,245,t_hint,MINT);return;}
    for(int i=0;i<9&&9*grid+i<count;i++){
        int k=list[9*grid+i],left=24+254*(i%3),top=65+118*(i/3);
        // 居中裁剪缩略图，原始照片不受影响。
        for(int y=0;y<110;y++)for(int x=0;x<244;x++)
            buf[top+y][left+x]=photo[k][60+y*360/110][x*W/244];
        if(marked[k]){box(left+181,top+6,58,30,9,NAVY);label(left+210,top+21,t_star,MINT);}
    }
    button(25,421,120,49,t_prev,0);button(655,421,120,49,t_next,0);
    counter(400,446,grid+1,(count+8)/9);
}
// 逆向采样：竖屏方向先等比缩小，双击时以触点为缩放中心并限制拖动范围。
static void picture(void){
    int r=turn[page],w=(r%2?288:800)*(zoomed?2:1),h=480*(zoomed?2:1);
    int rx=w>W?(w-W)/2:0,ry=(h-H)/2;
    panX=limit(panX,-rx,rx);panY=limit(panY,-ry,ry);
    int l=(W-w)/2+panX,t=(H-h)/2+panY;
    if(!r&&!zoomed)memcpy(buf,photo[page],sizeof buf);
    else for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        if(x<l||x>=l+w)continue;
        int u=(x-l)*(r%2?H:W)/w,v=(y-t)*(r%2?W:H)/h;
        buf[y][x]=r==0?photo[page][v][u]:r==1?photo[page][H-1-u][v]:
                  r==2?photo[page][H-1-v][W-1-u]:photo[page][u][W-1-v];
    }
    if(fullview)return;
    button(12,10,90,44,t_backBtn,0);
    box(337,10,126,44,14,NAVY);int pos=rebuild();counter(400,32,pos+1,count);
    button(680,10,108,44,marked[page]?t_unstar:t_star,marked[page]);
    box(0,410,800,70,0,NAVY);
    const unsigned char *items[]={t_gridBtn,playing?t_pauseBtn:t_play,t_rotate,zoomed?t_restore:t_zoom,t_full,t_settingsBtn,t_music,t_quit};
    for(int i=0;i<8;i++)
        button(4+100*i,420,92,50,items[i],i==1||(i==6&&child));
}
static void render(void){
    box(0,0,W,H,0,NAVY);
    if(mode==HOME)home();
    else if(mode==GRID)tiles();
    else if(mode==VIEW)picture();
    else if(mode==OPTIONS){
        header(t_settingsBtn);
        const unsigned char *left[]={t_effects,t_speed,t_order};
        const unsigned char *right[]={effects[fx],times[speed],randomMode?t_shuffle:t_seq};
        for(int i=0;i<3;i++){
            int y=82+i*87;
            box(54,y,692,72,16,0x173442);label(160,y+36,left[i],WHITE);
            num(373,y+36,"<",MINT);label(532,y+36,right[i],MINT);num(694,y+36,">",MINT);
        }
        label(400,365,t_help,WHITE);
        button(242,394,152,57,t_autoBtn,1);button(408,394,150,57,t_music,child!=0);
    }else{
        header(t_aboutBtn);
        label(400,114,t_subtitle,MINT);num(400,160,"2.0",WHITE);
        label(232,219,t_name1,WHITE);label(400,219,t_name2,WHITE);label(568,219,t_name3,WHITE);
        box(130,265,540,2,0,0x305361);
        label(400,304,t_tech1,WHITE);label(400,354,t_tech2,WHITE);label(400,404,t_tech3,WHITE);
    }
    if(saveError)label(400,87,t_saveErr,0xff8050);
}
