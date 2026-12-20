// 模拟真实的输入事件序列。自测只使用内存显存，配置读写隔离在临时目录中。
static void finger(int x,int y,int down){
    process((struct event){0,0,3,0,x});
    process((struct event){0,0,3,1,y});
    process((struct event){0,0,1,330,down});
    process((struct event){0});
}
static void click(int x,int y){finger(x,y,1);finger(x,y,0);}
#define CHECK(v) do{if(!(v)){fprintf(stderr,"自测失败，行 %d\n",__LINE__);return 2;}}while(0)
static int selftest(int demo){
    static Screen mock;
    lcd=mock;xmax=W;ymax=H;testing=2;
    CHECK(total>=2);
    if(demo){video=fopen("demo.raw","wb");CHECK(video);}
    welcome();snapshot("home.raw");record(36);
    click(80,404);CHECK(mode==GRID);snapshot("grid.raw");record(32);
    click(124,114);CHECK(mode==VIEW);snapshot("view.raw");record(32);
    click(723,30);CHECK(marked[0]);record(16);
    click(450,190);click(450,190);CHECK(zoomed);record(14);
    finger(420,210,1);
    for(int i=0;i<12;i++){finger(420-14*i,210+7*i,1);record(1);}
    finger(266,287,0);CHECK(panX<0&&panY>0);snapshot("zoom.raw");record(18);
    click(320,180);click(320,180);CHECK(!zoomed);
    for(int i=1;i<=4;i++){click(250,442);CHECK(turn[0]==i%4);record(12);}
    click(550,446);CHECK(mode==OPTIONS);snapshot("settings.raw");record(32);
    click(670,115);click(650,202);click(630,295);
    CHECK(fx==1&&speed==2&&randomMode);
    click(60,30);CHECK(mode==VIEW);
    for(int i=0;i<8;i++){
        fx=i;change(1,0);CHECK(!memcmp(lcd,buf,sizeof buf));record(22);
    }
    click(150,445);CHECK(playing);
    int before=page;timers(deadline+1);CHECK(page!=before);
    click(150,445);CHECK(!playing);
    click(80,31);click(75,34);click(283,400);
    CHECK(mode==GRID&&onlyFav&&count==1);snapshot("fav.raw");record(26);
    click(110,122);click(720,26);CHECK(mode==GRID&&!count);
    click(60,32);click(687,396);CHECK(mode==ABOUT);snapshot("about.raw");record(30);
    click(45,34);click(96,292);CHECK(mode==VIEW);
    finger(650,200,1);finger(170,220,0);CHECK(page==1);
    click(160,180);timers(tapTime+301);CHECK(page==0);
    finger(400,300,1);finger(400,120,0);CHECK(fullview);
    finger(400,120,1);finger(400,300,0);CHECK(!fullview);
    click(750,444);CHECK(!done);
    finger(750,444,1);finger(600,440,1);finger(750,441,1);
    tick(started+3100);CHECK(!done);finger(750,440,0);
    finger(750,440,1);for(int t=0;t<3000;t+=40){tick(started+t);record(1);}
    tick(started+1500);snapshot("hold.raw");
    tick(started+2999);CHECK(!done);tick(started+3000);CHECK(done);
    if(video){fclose(video);video=NULL;}
    char dir[]="/tmp/sgtestXXXXXX";
    CHECK(mkdtemp(dir)&&!chdir(dir));testing=1;
    marked[1]=1;turn[1]=3;page=1;save();CHECK(!saveError);
    marked[1]=turn[1]=speed=page=fx=randomMode=0;
    restore();CHECK(marked[1]&&turn[1]==3&&speed==2&&page==1&&fx==7&&randomMode);
    unlink(".sg.state");CHECK(!chdir("/"));rmdir(dir);
    puts("自测通过：导航、手势、缩放、旋转、八种特效、随机播放、收藏、退出与配置恢复");
    return 0;
}
