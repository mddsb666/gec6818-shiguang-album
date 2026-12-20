# 把界面用到的少量文字预先栅格化，板端无需安装字库。
from PIL import ImageFont
from pathlib import Path

# 每一项包含 C 数组名、显示文字和字号。标题顺序对应 photos 中的文件编号。
labels = [('brand','拾光  /  旅途手记',20),('group','28 组',17)]
labels += [('title'+str(i),t,30) for i,t in enumerate(['海岸来信','林间晴日','冰川之上','日落时分','雪原微光'])]
labels += [('prev','上一张',18),('next','下一张',18),('play','自动播放',18),('pauseLabel','暂停播放',18),('music','音乐',18),('full','全屏',18),('quit','长按3秒退出',17)]
for i in range(5): labels.append(('num'+str(i),'0%d  /  05'%(i+1),18))
# 使用 UTF-8 写入文件，保持生成的注释与主程序编码一致。
with Path('font.h').open('w',encoding='utf8',newline='\n') as out:
 out.write('// 由 font.py 生成。每组数据依次为宽、高和按行排列的灰度点阵。\n')
 for name,t,size in labels:
    font=ImageFont.truetype('C:/Windows/Fonts/msyhbd.ttc',size)
    # L 模式保留抗锯齿边缘，板端用覆盖率与照片背景混色。
    mask=font.getmask(t,mode='L')
    w,h=mask.size
    out.write('static const unsigned char '+name+'[]={'+','.join(map(str,[w,h,*mask]))+'};\n')

