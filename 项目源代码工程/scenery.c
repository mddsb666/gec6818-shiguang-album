// 用数学曲线构造四张不同色调的山景，作为九宫格后四张配图。仅在电脑端运行一次。
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#define W 480
#define H 288
static unsigned char pixels[H][W][3];
static void put(int x,int y,unsigned c){
    if(x<0||x>=W||y<0||y>=H)return;
    unsigned char *p=pixels[H-1-y][x];
    p[0]=c;p[1]=c>>8;p[2]=c>>16;
}
int main(void){
    unsigned colors[][8]={
        {0x773966,0xffac7d,0xffefa7,0xe97d67,0xb84a54,0x742e54,0x351f42,0x19162e},
        {0x10204a,0x578ad0,0xffedc2,0x4066aa,0x264483,0x1d3564,0x132446,0x08152d},
        {0x52bbba,0xffecbe,0xfffbdd,0x98c7a8,0x64a997,0x36807e,0x135467,0x062c42},
        {0x403873,0xff9eaa,0xffdaac,0xb0799d,0x845e95,0x584b82,0x323364,0x191d42}};
    for(int k=0;k<4;k++){
        unsigned *c=colors[k];
        int sx=335-65*k,sy=99-12*(k%2);
        for(int y=0;y<H;y++)for(int x=0;x<W;x++){
            unsigned col=0;
            for(int b=0;b<=16;b+=8)
                col|=((((c[0]>>b)&255)*(H-y)+((c[1]>>b)&255)*y)/H)<<b;
            if((x-sx)*(x-sx)+(y-sy)*(y-sy)<(46-k*4)*(46-k*4))col=c[2];
            put(x,y,col);
        }
        if(k%2)for(int j=0;j<160;j++)put(rand()%W,rand()%110,0xfff4cd);
        for(int i=0;i<5;i++)for(int x=0;x<W;x++){
            double p=x*.016+2.2*i+k*5;
            int y=133+i*29+sin(p)*21+sin(2.6*p)*9+sin(6*p)*3;
            for(int j=y;j<H;j++)put(x,j,c[3+i]);
            if(i>=3 && rand()%5==0){
                int h=6+rand()%(i==4?42:15);
                for(int j=0;j<h;j++)
                    for(int a=-j/6;a<=j/6;a++)put(x+a,y-h+j+2,c[3+i]);
            }
        }
        char name[32];sprintf(name,"photos/%d.bmp",k+6);
        FILE *f=fopen(name,"wb");if(!f)return 1;
        unsigned char head[54]={'B','M',[10]=54,[14]=40,[26]=1,[28]=24};
        for(int j=0;j<4;j++){
            head[2+j]=(sizeof pixels+54)>>(8*j);
            head[18+j]=W>>(8*j);head[22+j]=H>>(8*j);
        }
        fwrite(head,1,54,f);fwrite(pixels,1,sizeof pixels,f);fclose(f);
    }
}
