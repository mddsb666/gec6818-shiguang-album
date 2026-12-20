"""在 Windows 生成少量中文点阵，板端只需编译 font.h。"""
from PIL import ImageFont
from pathlib import Path

# 首列为程序中的符号，第二列是界面文案。第一个字节和第二个字节分别记录宽高。
words = """
hero 拾光 54
version TRAVEL 18
intro 山海之间，留住片刻 21
continueBtn 继续浏览
galleryBtn 全部照片
favBtn 收藏夹
settingsBtn 播放设置
aboutBtn 关于我们
quit 长按3秒退出 15
group 第28组
logo 拾光  24
homeBtn 首页
backBtn 返回
prev 上页
next 下页
star 收藏
unstar 已收藏
play 播放
pauseBtn 暂停
rotate 旋转
full 全屏
zoom 放大
restore 还原
music 音乐
gridBtn 图库
nothing 暂无收藏 26
hint 浏览照片时点收藏 18
empty 请添加BMP图片
effects 切换特效
speed 停留时间
order 播放顺序
seq 顺序循环
shuffle 随机不重复
effect0 百叶窗
effect1 水平推移
effect2 淡入淡出
effect3 圆形扩散
effect4 棋盘格
effect5 左右开幕
effect6 螺旋展开
effect7 马赛克渐显
time0 1秒
time1 3秒
time2 5秒
time3 10秒
help 点击选项即时保存 16
subtitle 旅途手记 32
name1 熊松鹤 23
name2 祃昱辰 23
name3 屈湘华 23
tech1 显存映射与双缓冲绘制
tech2 触摸手势与图像变换
tech3 目录扫描与断电记忆
help2 双击缩放·下滑返回 16
autoBtn 自动放映
saveErr 保存失败
"""
with Path('font.h').open('w',encoding='utf8',newline='\n') as out:
    out.write('// 自动生成的灰度点阵，修改文案请编辑 font.py。\n')
    def emit(key,text,size):
        font=ImageFont.truetype('C:/Windows/Fonts/msyhbd.ttc',size)
        mask=font.getmask(text,mode='L')
        w,h=mask.size
        assert 0<w<256 and 0<h<256, text
        out.write('static const unsigned char t_'+key+'[]={'+','.join(map(str,[w,h,*mask]))+'};\n')
    for line in words.strip().splitlines():
        key,text,*size=line.split()
        emit(key,text,int(size[0]) if size else 19)
    for i,ch in enumerate('0123456789/<>.'):
        emit('n'+str(i),ch,18)
    out.write('static const unsigned char *const digits[]={'+','.join('t_n'+str(i) for i in range(14))+'};\n')
