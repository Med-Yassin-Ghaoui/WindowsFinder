"""Create local, synthetic inputs for the Windows viewer checks."""
from pathlib import Path
from PIL import Image, ImageDraw
import subprocess
import wave

root = Path('build/fixtures')
root.mkdir(exist_ok=True, parents=True)
photo = Image.new('RGB',(800,500),'#184963')
draw = ImageDraw.Draw(photo)
draw.ellipse((230,80,570,420), fill='#ffc756')
draw.polygon([(0,380),(140,258),(340,387),(622,220),(800,375),(800,500),(0,500)],fill='#137d76')
for ext in ['jpg','png','bmp','tiff','gif','webp']:
    try:
        photo.save(root/f'01 landscape.{ext}')
    except (KeyError,OSError):
        if ext!='webp': raise
photo.save(root/'02 portrait.jpg',exif=b'Exif\0\0II*\0\x08\0\0\0\x01\0\x12\x01\x03\0\x01\0\0\0\x06\0\0\0\0\0\0\0')
alpha = Image.new('RGBA',(900,500),(255,0,0,0))
ImageDraw.Draw(alpha).ellipse((200,50,700,400),fill=(255,255,255,184))
alpha.save(root/'03 alpha.png')
pages = []
for index, color in enumerate(('#194f78', '#bc503d'),1):
    page = Image.new('RGB',(600,800),'white')
    pen = ImageDraw.Draw(page)
    pen.rectangle((32,32,568,768),fill=color)
    pen.text((90,120),f'Page {index} of 2', fill='white')
    pages.append(page)
pages[0].save(root/'04 pages.pdf',save_all=True,append_images=pages[1:],resolution=96)
(root/'05 hello.txt').write_text('Café · Привет · こんにちは\n' +
    ''.join(f'Line {i}  •  Windows Preview\n' for i in range(500)),encoding='utf-8')
(root/'06 source.html').write_text('<!doctype html>\n<html>\n  <body>\n    <h1>Preview</h1>\n'
    '    <script>throw Error("This is plain text")</script>\n  </body>\n</html>',encoding='utf-8')
(root/'07 notes.md').write_text('Été — UTF-16', encoding='utf-16')
(root/'08 unknown.bin').write_bytes(bytes(range(255)))
(root/'09 large.txt').write_bytes(b'Example\n'*34000)
(root/'10 corrupt.pdf').write_bytes(b'%PDF-1.7\n')
(root/'11 corrupt.png').write_bytes(b'not a PNG')
with wave.open(str(root/'12 silence.wav'),'wb') as wav:
    wav.setparams((1,2,44100,0,'NONE',''))
    wav.writeframes(bytes(44100*2*6))
(root/'13 folder').mkdir(exist_ok=True)
(root/'14 corrupt.mp4').write_bytes(b'not an MP4')
exe=next(Path('build/test-tools').rglob('ffmpeg*.exe'),None)
if exe:
    def ff(*cmd):
        subprocess.run([str(exe.resolve()),'-loglevel','error','-y',*cmd],cwd=root,check=True)
    ff('-f','lavfi','-i','testsrc2=size=640x360:rate=24','-i','12 silence.wav','-t','6',
       '-c:v','libx264','-pix_fmt','yuv420p','-c:a','aac','15 synthetic.mp4')
    ff('-i','15 synthetic.mp4','-c','copy','16 synthetic.mov')
    ff('-i','12 silence.wav','17 silence.mp3')
