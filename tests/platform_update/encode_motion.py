"""按窗口原始时间戳将独立测试画面写入视频，不推算中间图像。"""
import csv
import subprocess
import sys
from pathlib import Path
import imageio_ffmpeg

root, output = map(Path,sys.argv[1:])
with (root/'timing.csv').open() as timing:
    rows = list(csv.DictReader(timing))
w, h = map(int, (rows[0]['width'],rows[0]['height']))
if len(rows)<60 or not all(int(row['width'])==w and int(row['height'])==h for row in rows):
    raise RuntimeError('unstable window size')
n = w*h*4
if (root/'window.raw').stat().st_size != len(rows)*n:
    raise RuntimeError('truncated recording')
timestamps = [int(row['us']) for row in rows]
if timestamps != sorted(timestamps) or timestamps[-1]<25000000:
    raise RuntimeError('bad frame times')
cmd = [imageio_ffmpeg.get_ffmpeg_exe(),'-v','error','-f','rawvideo','-pix_fmt','bgra','-s',f'{w}x{h}',
       '-r','60','-i','pipe:0','-an','-vf','pad=ceil(iw/2)*2:ceil(ih/2)*2','-pix_fmt','yuv420p',
       '-c:v','libx264','-preset','fast','-crf','13','-movflags','+faststart',str(output/'Windows.mp4')]
with (root/'window.raw').open('rb') as raw, subprocess.Popen(cmd,stdin=subprocess.PIPE) as encoder:
    current = 0
    image = raw.read(n)
    for tick in range(1620):
        while current+1<len(rows) and timestamps[current+1]*60 <= tick*1000000:
            current+=1
            image = raw.read(n)
        encoder.stdin.write(image)
    encoder.stdin.close()
    if encoder.wait()!=0:
        raise RuntimeError('ffmpeg failed')
print('WINDOWS MOTION',w,h,len(rows),timestamps[-1])
